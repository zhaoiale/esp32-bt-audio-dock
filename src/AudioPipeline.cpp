#include "AudioPipeline.h"

#include <math.h>
#include <string.h>
#include <driver/i2s.h>
#include "AppState.h"

bool AudioPipeline::begin(uint32_t sampleRate) {
  ring_ = xRingbufferCreate(AUDIO_RING_BUFFER_SIZE, RINGBUF_TYPE_BYTEBUF);
  if (ring_ == nullptr) {
    Serial.println("[音频] 环形缓冲区创建失败");
    return false;
  }

  currentRate_ = sampleRate;
  eq_.begin((float)sampleRate);
  spectrum_.begin(sampleRate);

  i2sReady_ = i2sInit(sampleRate);
  if (!i2sReady_) {
    Serial.println("[音频] I2S 初始化失败，先继续跑，后面会重试");
  }
  return true;
}

bool AudioPipeline::i2sInit(uint32_t sampleRate) {
  i2s_config_t cfg = {};
  cfg.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX);
  cfg.sample_rate = sampleRate;
  cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  cfg.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
  cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  cfg.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
  cfg.dma_buf_count = 8;       // 8 个 DMA 缓冲
  cfg.dma_buf_len = 512;       // 每个 512 帧，约 93 ms 余量，够扛 WiFi 抢占
  cfg.use_apll = false;
  cfg.tx_desc_auto_clear = true;
  cfg.fixed_mclk = 0;

  esp_err_t err = i2s_driver_install(I2S_NUM_0, &cfg, 0, nullptr);
  if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
    Serial.printf("[音频] i2s_driver_install 失败: %d\n", err);
    return false;
  }

  i2s_pin_config_t pins = {};
  pins.bck_io_num = PIN_I2S_BCLK;
  pins.ws_io_num = PIN_I2S_LRCK;
  pins.data_out_num = PIN_I2S_DOUT;
  pins.data_in_num = I2S_PIN_NO_CHANGE;

  err = i2s_set_pin(I2S_NUM_0, &pins);
  if (err != ESP_OK) {
    Serial.printf("[音频] i2s_set_pin 失败: %d\n", err);
    return false;
  }

  i2s_zero_dma_buffer(I2S_NUM_0);
  Serial.printf("[音频] I2S 就绪 %u Hz / 16bit / 立体声\n", (unsigned)sampleRate);
  return true;
}

bool AudioPipeline::startTask() {
  BaseType_t ok = xTaskCreatePinnedToCore(taskEntry, "audio_pipeline", 8192, this,
                                          AUDIO_TASK_PRIORITY, &task_, AUDIO_TASK_CORE);
  if (ok != pdPASS) {
    Serial.println("[音频] 任务创建失败");
    return false;
  }
  return true;
}

void AudioPipeline::taskEntry(void* arg) {
  static_cast<AudioPipeline*>(arg)->taskLoop();
}

void AudioPipeline::pushFromBluetooth(const uint8_t* data, uint32_t len) {
  if (ring_ == nullptr || data == nullptr || len == 0) return;
  // 0 超时：宁可丢一帧，也不阻塞蓝牙协议栈任务
  if (xRingbufferSend(ring_, data, len, 0) != pdTRUE) {
    droppedBytes_ += len;
  }
}

void AudioPipeline::requestSampleRate(uint32_t rate) {
  if (rate >= 8000 && rate <= 192000) pendingRate_ = rate;
}

void AudioPipeline::setVolume(uint8_t volume) {
  if (volume > VOLUME_MAX) volume = VOLUME_MAX;
  volume_ = volume;
}

void AudioPipeline::setEqEnabled(bool enabled) { eq_.setEnabled(enabled); }

void AudioPipeline::setEqGains(int8_t lowDb, int8_t midDb, int8_t highDb) {
  eq_.setGains(lowDb, midDb, highDb);
}

void AudioPipeline::applyPendingSampleRate() {
  uint32_t rate = pendingRate_;
  if (rate == 0 || rate == currentRate_) return;

  if (i2sReady_) {
    esp_err_t err = i2s_set_clk(I2S_NUM_0, rate, I2S_BITS_PER_SAMPLE_16BIT, I2S_CHANNEL_STEREO);
    if (err != ESP_OK) {
      Serial.printf("[音频] 切换采样率 %u 失败: %d\n", (unsigned)rate, err);
      return;
    }
  }

  currentRate_ = rate;
  eq_.setSampleRate((float)rate);
  spectrum_.setSampleRate(rate);

  stateLock();
  g_state.sampleRate = rate;
  stateUnlock();

  Serial.printf("[音频] 采样率切到 %u Hz\n", (unsigned)rate);
}

void AudioPipeline::taskLoop() {
  for (;;) {
    size_t len = 0;
    void* item = xRingbufferReceiveUpTo(ring_, &len, pdMS_TO_TICKS(20), sizeof(work_));
    if (item == nullptr) continue;

    len &= ~3u;  // 对齐到 4 字节（一帧立体声）
    if (len == 0) {
      vRingbufferReturnItem(ring_, item);
      continue;
    }

    memcpy(work_, item, len);
    vRingbufferReturnItem(ring_, item);

    applyPendingSampleRate();
    processAndOutput(len / 4);
  }
}

void AudioPipeline::processAndOutput(size_t frames) {
  // 1) 均衡
  eq_.process(work_, frames);

  // 2) 频谱（取 EQ 之后、音量之前的信号，这样音量大小不影响灯的效果）
  spectrum_.pushInterleaved(work_, frames);
  uint8_t bands[SPECTRUM_BANDS];
  spectrum_.readBands(bands);
  spectrumPublish(bands);

  // 3) 音量渐变：每次只走一小步，避免切歌/调音量时的“啪”声
  const float target = powf((float)volume_ / (float)VOLUME_MAX, 1.5f);
  const float step = (target - gain_) / (float)(frames > 0 ? frames : 1);

  for (size_t i = 0; i < frames; ++i) {
    gain_ += step;
    int32_t l = (int32_t)((float)work_[i * 2] * gain_);
    int32_t r = (int32_t)((float)work_[i * 2 + 1] * gain_);
    if (l > 32767) l = 32767; else if (l < -32768) l = -32768;
    if (r > 32767) r = 32767; else if (r < -32768) r = -32768;
    work_[i * 2] = (int16_t)l;
    work_[i * 2 + 1] = (int16_t)r;
  }
  gain_ = target;

  // 4) 出 I2S
  if (!i2sReady_) return;
  size_t written = 0;
  i2s_write(I2S_NUM_0, work_, frames * 4, &written, pdMS_TO_TICKS(100));
}
