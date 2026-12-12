#include "BtAudio.h"
#include <string.h>
#include "AudioPipeline.h"
#include "AppState.h"

BluetoothA2DPSink a2dpSink;
extern AudioPipeline g_audio;

// 空输出：库在收到音频配置时会无条件调用 out->set_sample_rate()，
// 如果还用默认输出，会去配置 I2S，和我们的输出通道打架。
// 这里塞一个什么都不做的输出进去，I2S 完全由 AudioPipeline 管。
namespace {
class NullOutput : public BluetoothA2DPOutput {
 public:
  bool begin() override { return true; }
  size_t write(const uint8_t* data, size_t len) override { return len; }
  void end() override {}
  void set_sample_rate(int rate) override {}
  void set_output_active(bool active) override {}
};
NullOutput nullOutput;
}  // namespace

static const char* playStateText(esp_avrc_playback_stat_t st) {
  switch (st) {
    case ESP_AVRC_PLAYBACK_PLAYING: return "playing";
    case ESP_AVRC_PLAYBACK_PAUSED:  return "paused";
    case ESP_AVRC_PLAYBACK_STOPPED: return "stopped";
    case ESP_AVRC_PLAYBACK_FWD_SEEK: return "forward";
    case ESP_AVRC_PLAYBACK_REV_SEEK: return "rewind";
    default: return "unknown";
  }
}

// 蓝牙协议栈收到解码后的 PCM，直接丢进环形缓冲区
static void audioDataCallback(const uint8_t* data, uint32_t len) {
  g_audio.pushFromBluetooth(data, len);
}

void BtAudio::begin(const char* deviceName) {
  // 双模：经典蓝牙跑 A2DP，BLE 跑控制服务，两个要同时开
  a2dpSink.set_default_bt_mode(ESP_BT_MODE_BTDM);
  a2dpSink.set_output(nullOutput);

  // 第二个参数 false = 关掉库自带的 I2S 输出，数据改走我们自己的回调
  a2dpSink.set_stream_reader(audioDataCallback, false);

  a2dpSink.set_avrc_metadata_attribute_mask(ESP_AVRC_MD_ATTR_TITLE |
                                            ESP_AVRC_MD_ATTR_ARTIST |
                                            ESP_AVRC_MD_ATTR_ALBUM |
                                            ESP_AVRC_MD_ATTR_PLAYING_TIME);
  a2dpSink.set_avrc_metadata_callback(onMetadata);
  a2dpSink.set_avrc_rn_playstatus_callback(onPlayStatus);
  a2dpSink.set_avrc_rn_volumechange(onRemoteVolume);
  a2dpSink.set_on_connection_state_changed(onConnectionState);
  a2dpSink.set_on_audio_state_changed(onAudioState);
  a2dpSink.set_peer_name_callback(onPeerName);
  a2dpSink.set_sample_rate_callback(onSampleRate);
  a2dpSink.set_auto_reconnect(true, 30);

  Serial.printf("[蓝牙] 启动 A2DP，设备名 %s\n", deviceName);
  a2dpSink.start(deviceName, true);
}

void BtAudio::playerCommand(const char* cmd) {
  if (cmd == nullptr) return;
  if (strcmp(cmd, "play") == 0)        a2dpSink.play();
  else if (strcmp(cmd, "pause") == 0)  a2dpSink.pause();
  else if (strcmp(cmd, "stop") == 0)   a2dpSink.stop();
  else if (strcmp(cmd, "next") == 0)   a2dpSink.next();
  else if (strcmp(cmd, "prev") == 0)   a2dpSink.previous();
}

void BtAudio::onConnectionState(esp_a2d_connection_state_t state, void* obj) {
  stateLock();
  g_state.btConnected = (state == ESP_A2D_CONNECTION_STATE_CONNECTED);
  if (!g_state.btConnected) {
    g_state.audioPlaying = false;
    strncpy(g_state.title, "-", sizeof(g_state.title) - 1);
    strncpy(g_state.artist, "-", sizeof(g_state.artist) - 1);
  }
  stateUnlock();

  Serial.printf("[蓝牙] 连接状态: %d\n", (int)state);
}

void BtAudio::onAudioState(esp_a2d_audio_state_t state, void* obj) {
  stateLock();
  g_state.audioPlaying = (state == ESP_A2D_AUDIO_STATE_STARTED);
  stateUnlock();
}

void BtAudio::onMetadata(uint8_t id, const uint8_t* text) {
  if (text == nullptr) return;
  const char* value = (const char*)text;

  stateLock();
  switch (id) {
    case ESP_AVRC_MD_ATTR_TITLE:
      strncpy(g_state.title, value, sizeof(g_state.title) - 1);
      break;
    case ESP_AVRC_MD_ATTR_ARTIST:
      strncpy(g_state.artist, value, sizeof(g_state.artist) - 1);
      break;
    default:
      break;
  }
  stateUnlock();

  Serial.printf("[蓝牙] 元数据 id=0x%02X: %s\n", id, value);
}

void BtAudio::onPlayStatus(esp_avrc_playback_stat_t status) {
  stateLock();
  g_state.audioPlaying = (status == ESP_AVRC_PLAYBACK_PLAYING);
  stateUnlock();
  Serial.printf("[蓝牙] 播放状态: %s\n", playStateText(status));
}

void BtAudio::onPeerName(char* name) {
  if (name == nullptr) return;
  stateLock();
  strncpy(g_state.peerName, name, sizeof(g_state.peerName) - 1);
  stateUnlock();
  Serial.printf("[蓝牙] 已连接设备: %s\n", name);
}

// 手机侧按音量键，AVRCP 会把 0-127 的绝对音量发过来，同步到我们自己的音量
void BtAudio::onRemoteVolume(int volume) {
  if (volume < 0) volume = 0;
  if (volume > 127) volume = 127;
  uint8_t mapped = (uint8_t)((volume * VOLUME_MAX + 63) / 127);

  stateLock();
  g_state.volume = mapped;
  stateUnlock();
  g_audio.setVolume(mapped);
}

void BtAudio::onSampleRate(uint16_t rate) {
  g_audio.requestSampleRate(rate);
}
