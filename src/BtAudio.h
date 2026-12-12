#pragma once
#include <Arduino.h>
#include "BluetoothA2DPSink.h"

// 蓝牙 A2DP 接收封装：只负责和协议栈打交道，音频数据全部转给 AudioPipeline
class BtAudio {
 public:
  void begin(const char* deviceName);
  void playerCommand(const char* cmd);   // play / pause / stop / next / prev

 private:
  static void onConnectionState(esp_a2d_connection_state_t state, void* obj);
  static void onAudioState(esp_a2d_audio_state_t state, void* obj);
  static void onMetadata(uint8_t id, const uint8_t* text);
  static void onPlayStatus(esp_avrc_playback_stat_t status);
  static void onPeerName(char* name);
  static void onRemoteVolume(int volume);
  static void onSampleRate(uint16_t rate);
};

extern BluetoothA2DPSink a2dpSink;
extern BtAudio g_bt;
