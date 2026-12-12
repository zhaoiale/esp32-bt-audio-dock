#include "Spectrum.h"
#include <math.h>

void SpectrumAnalyzer::begin(uint32_t sampleRate) {
  // Hann 窗，减少频谱泄漏
  for (int i = 0; i < kN; ++i) {
    window_[i] = 0.5f * (1.0f - cosf(2.0f * PI * i / (kN - 1)));
  }

  // 旋转因子表
  for (int i = 0; i < kN / 2; ++i) {
    cosTable_[i] = cosf(2.0f * PI * i / kN);
    sinTable_[i] = sinf(2.0f * PI * i / kN);
  }

  // 位反转表
  int bits = 0;
  while ((1 << bits) < kN) ++bits;
  for (int i = 0; i < kN; ++i) {
    uint16_t r = 0;
    for (int b = 0; b < bits; ++b) {
      if (i & (1 << b)) r |= (uint16_t)(1 << (bits - 1 - b));
    }
    bitrev_[i] = r;
  }

  fs_ = sampleRate;
  updateBandBins();
  fill_ = 0;
}

void SpectrumAnalyzer::setSampleRate(uint32_t sampleRate) {
  if (sampleRate == fs_) return;
  fs_ = sampleRate;
  updateBandBins();
  fill_ = 0;
  for (int i = 0; i < SPECTRUM_BANDS; ++i) smooth_[i] = 0.0f;
}

void SpectrumAnalyzer::updateBandBins() {
  const float ratio = (float)SPECTRUM_MAX_HZ / (float)SPECTRUM_MIN_HZ;
  const float binWidth = (float)fs_ / (float)kN;
  const int maxBin = kN / 2 - 1;

  for (int b = 0; b < SPECTRUM_BANDS; ++b) {
    float fLow = (float)SPECTRUM_MIN_HZ * powf(ratio, (float)b / SPECTRUM_BANDS);
    float fHigh = (float)SPECTRUM_MIN_HZ * powf(ratio, (float)(b + 1) / SPECTRUM_BANDS);
    int lo = (int)floorf(fLow / binWidth);
    int hi = (int)ceilf(fHigh / binWidth);
    if (lo < 1) lo = 1;
    if (hi <= lo) hi = lo + 1;
    if (hi > maxBin) hi = maxBin;
    binLow_[b] = (uint16_t)lo;
    binHigh_[b] = (uint16_t)hi;
  }
}

void SpectrumAnalyzer::pushInterleaved(const int16_t* data, size_t frames) {
  for (size_t i = 0; i < frames; ++i) {
    // 左右声道平均成单声道，只用来做频谱显示，不影响播放
    int32_t mono = ((int32_t)data[i * 2] + (int32_t)data[i * 2 + 1]) / 2;
    mono_[fill_++] = (int16_t)mono;
    if (fill_ >= (size_t)kN) {
      computeFrame();
      fill_ = 0;
    }
  }
}

void SpectrumAnalyzer::computeFrame() {
  // 加窗 + 位反转重排
  for (int i = 0; i < kN; ++i) {
    int j = bitrev_[i];
    re_[j] = (float)mono_[i] * window_[i];
    im_[j] = 0.0f;
  }

  // 迭代 FFT
  for (int len = 2; len <= kN; len <<= 1) {
    const int half = len >> 1;
    const int step = kN / len;
    for (int base = 0; base < kN; base += len) {
      for (int k = 0; k < half; ++k) {
        const float wr = cosTable_[k * step];
        const float wi = -sinTable_[k * step];
        const int a = base + k;
        const int b = a + half;
        const float tr = wr * re_[b] - wi * im_[b];
        const float ti = wr * im_[b] + wi * re_[b];
        re_[b] = re_[a] - tr;
        im_[b] = im_[a] - ti;
        re_[a] += tr;
        im_[a] += ti;
      }
    }
  }

  // 频段聚合 + dB 归一化
  uint8_t bands[SPECTRUM_BANDS];
  const float fullScale = (float)kN / 4.0f;  // Hann 窗下单频点满幅大约是这个量级

  for (int b = 0; b < SPECTRUM_BANDS; ++b) {
    float peak = 0.0f;
    for (int k = binLow_[b]; k <= binHigh_[b]; ++k) {
      float mag = sqrtf(re_[k] * re_[k] + im_[k] * im_[k]);
      if (mag > peak) peak = mag;
    }
    float db = 20.0f * log10f(peak / fullScale + 1e-9f);
    float norm = (db + 60.0f) / 60.0f;  // -60 dB ~ 0 dB 映射到 0 ~ 1
    if (norm < 0.0f) norm = 0.0f;
    if (norm > 1.0f) norm = 1.0f;

    // 快起慢落：鼓点打上去立刻亮，落下来慢慢收
    float& s = smooth_[b];
    s += (norm > s ? 0.65f : 0.18f) * (norm - s);
    bands[b] = (uint8_t)(s * 255.0f);
  }

  portENTER_CRITICAL(&mux_);
  memcpy(bands_, bands, SPECTRUM_BANDS);
  portEXIT_CRITICAL(&mux_);
}

void SpectrumAnalyzer::readBands(uint8_t* out) const {
  portENTER_CRITICAL(&mux_);
  memcpy(out, bands_, SPECTRUM_BANDS);
  portEXIT_CRITICAL(&mux_);
}
