#pragma once
#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/ringbuf.h"
#include "Config.h"
#include "Equalizer.h"
#include "Spectrum.h"

// 音频流水线
//
// 蓝牙回调（BTC 任务）
//    └─ pushFromBluetooth() → RingBuffer（32KB）
//                                  ↓
// 音频任务（core 1，优先级 19）
//    ├─ 取出 PCM → 三段 EQ → 频谱分析
//    ├─ 音量渐变（防爆音）
//    └─ i2s_write() → DAC / 功放
//
// 这样蓝牙回调里只做一次内存拷贝，不碰 I2S、不跑 FFT，不会被慢操作拖住。
class AudioPipeline {
 public:
  bool begin(uint32_t sampleRate);
  bool startTask();

  void pushFromBluetooth(const uint8_t* data, uint32_t len);
  void requestSampleRate(uint32_t rate);

  void setVolume(uint8_t volume);
  uint8_t volume() const { return volume_; }

  void setEqEnabled(bool enabled);
  void setEqGains(int8_t lowDb, int8_t midDb, int8_t highDb);

  uint32_t droppedBytes() const { return droppedBytes_; }

 private:
  static void taskEntry(void* arg);
  void taskLoop();
  bool i2sInit(uint32_t sampleRate);
  void applyPendingSampleRate();
  void processAndOutput(size_t frames);

  RingbufHandle_t ring_ = nullptr;
  TaskHandle_t task_ = nullptr;
  int16_t work_[AUDIO_BLOCK_SAMPLES * 2];

  ThreeBandEq eq_;
  SpectrumAnalyzer spectrum_;

  volatile uint8_t volume_ = VOLUME_DEFAULT;
  float gain_ = 0.36f;
  volatile uint32_t pendingRate_ = 0;
  uint32_t currentRate_ = AUDIO_SAMPLE_RATE;
  volatile uint32_t droppedBytes_ = 0;
  volatile bool i2sReady_ = false;
};
