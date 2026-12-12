#pragma once
#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "Config.h"

// 512 点实数 FFT 频谱分析（自己写的 radix-2，没用现成库）
// 输入：交错 16bit 立体声 PCM
// 输出：16 个对数频段，0-255，带快起慢落平滑，方便直接喂给灯阵 / 网页
class SpectrumAnalyzer {
 public:
  void begin(uint32_t sampleRate);
  void setSampleRate(uint32_t sampleRate);
  void pushInterleaved(const int16_t* data, size_t frames);
  void readBands(uint8_t* out) const;

 private:
  void computeFrame();
  void updateBandBins();

  static const int kN = FFT_SIZE;

  float window_[kN];
  float re_[kN];
  float im_[kN];
  float cosTable_[kN / 2];
  float sinTable_[kN / 2];
  uint16_t bitrev_[kN];
  int16_t mono_[kN];
  size_t fill_ = 0;
  uint32_t fs_ = AUDIO_SAMPLE_RATE;

  uint16_t binLow_[SPECTRUM_BANDS] = {0};
  uint16_t binHigh_[SPECTRUM_BANDS] = {0};
  float smooth_[SPECTRUM_BANDS] = {0};

  mutable uint8_t bands_[SPECTRUM_BANDS] = {0};
  mutable portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;
};
