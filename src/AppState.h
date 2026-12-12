#pragma once
#include <Arduino.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "Config.h"

// 全局共享状态。
// 蓝牙回调、音频任务、BLE、Web 四个上下文都要读写它，统一用一把互斥锁保护。
// 只有频谱数组是每帧整体覆盖的，用 portMUX 单独保护，避免拖慢音频任务。

struct DockState {
  bool     btConnected   = false;
  bool     audioPlaying  = false;
  char     peerName[48]  = "未连接";
  char     title[96]     = "-";
  char     artist[96]    = "-";
  uint8_t  volume        = VOLUME_DEFAULT;   // 0-100
  bool     eqEnabled     = true;
  int8_t   eqLowDb       = EQ_DEFAULT_LOW_DB;
  int8_t   eqMidDb       = EQ_DEFAULT_MID_DB;
  int8_t   eqHighDb      = EQ_DEFAULT_HIGH_DB;
  uint8_t  ledMode       = 1;                // 0=关 1=频谱 2=VU
  uint32_t sampleRate    = AUDIO_SAMPLE_RATE;
  uint32_t uptimeSec     = 0;
  uint32_t btPackets     = 0;
  uint32_t dropBytes     = 0;
};

extern DockState g_state;
extern SemaphoreHandle_t g_stateMutex;

inline void stateLock() {
  if (g_stateMutex) xSemaphoreTake(g_stateMutex, portMAX_DELAY);
}
inline void stateUnlock() {
  if (g_stateMutex) xSemaphoreGive(g_stateMutex);
}

// 频谱数据（16 个频段，0-255）
extern uint8_t g_spectrum[SPECTRUM_BANDS];
extern portMUX_TYPE g_spectrumMux;

inline void spectrumCopy(uint8_t* out) {
  portENTER_CRITICAL(&g_spectrumMux);
  memcpy(out, g_spectrum, SPECTRUM_BANDS);
  portEXIT_CRITICAL(&g_spectrumMux);
}

inline void spectrumPublish(const uint8_t* in) {
  portENTER_CRITICAL(&g_spectrumMux);
  memcpy(g_spectrum, in, SPECTRUM_BANDS);
  portEXIT_CRITICAL(&g_spectrumMux);
}
