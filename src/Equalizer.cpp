#include "Equalizer.h"
#include <math.h>

static inline float dbToA(float db) { return powf(10.0f, db / 40.0f); }

void Biquad::normalize(float b0, float b1, float b2, float a0, float a1, float a2) {
  if (fabsf(a0) < 1e-9f) {
    active_ = false;
    return;
  }
  b0_ = b0 / a0;
  b1_ = b1 / a0;
  b2_ = b2 / a0;
  a1_ = a1 / a0;
  a2_ = a2 / a0;
  active_ = true;
  reset();
}

void Biquad::reset() {
  z1_[0] = z1_[1] = 0.0f;
  z2_[0] = z2_[1] = 0.0f;
}

void Biquad::configureLowShelf(float fs, float f0, float gainDb, float slope) {
  if (fabsf(gainDb) < 0.05f) { active_ = false; return; }
  if (f0 > fs * 0.45f) f0 = fs * 0.45f;

  const float A = dbToA(gainDb);
  const float w0 = 2.0f * PI * f0 / fs;
  const float cosw = cosf(w0);
  const float sinw = sinf(w0);
  const float alpha = sinw * 0.5f * sqrtf((A + 1.0f / A) * (1.0f / slope - 1.0f) + 2.0f);
  const float twoSqrtAAlpha = 2.0f * sqrtf(A) * alpha;

  const float b0 = A * ((A + 1.0f) - (A - 1.0f) * cosw + twoSqrtAAlpha);
  const float b1 = 2.0f * A * ((A - 1.0f) - (A + 1.0f) * cosw);
  const float b2 = A * ((A + 1.0f) - (A - 1.0f) * cosw - twoSqrtAAlpha);
  const float a0 = (A + 1.0f) + (A - 1.0f) * cosw + twoSqrtAAlpha;
  const float a1 = -2.0f * ((A - 1.0f) + (A + 1.0f) * cosw);
  const float a2 = (A + 1.0f) + (A - 1.0f) * cosw - twoSqrtAAlpha;
  normalize(b0, b1, b2, a0, a1, a2);
}

void Biquad::configurePeaking(float fs, float f0, float gainDb, float q) {
  if (fabsf(gainDb) < 0.05f) { active_ = false; return; }
  if (f0 > fs * 0.45f) f0 = fs * 0.45f;

  const float A = dbToA(gainDb);
  const float w0 = 2.0f * PI * f0 / fs;
  const float cosw = cosf(w0);
  const float sinw = sinf(w0);
  const float alpha = sinw / (2.0f * q);

  const float b0 = 1.0f + alpha * A;
  const float b1 = -2.0f * cosw;
  const float b2 = 1.0f - alpha * A;
  const float a0 = 1.0f + alpha / A;
  const float a1 = -2.0f * cosw;
  const float a2 = 1.0f - alpha / A;
  normalize(b0, b1, b2, a0, a1, a2);
}

void Biquad::configureHighShelf(float fs, float f0, float gainDb, float slope) {
  if (fabsf(gainDb) < 0.05f) { active_ = false; return; }
  if (f0 > fs * 0.45f) f0 = fs * 0.45f;

  const float A = dbToA(gainDb);
  const float w0 = 2.0f * PI * f0 / fs;
  const float cosw = cosf(w0);
  const float sinw = sinf(w0);
  const float alpha = sinw * 0.5f * sqrtf((A + 1.0f / A) * (1.0f / slope - 1.0f) + 2.0f);
  const float twoSqrtAAlpha = 2.0f * sqrtf(A) * alpha;

  const float b0 = A * ((A + 1.0f) + (A - 1.0f) * cosw + twoSqrtAAlpha);
  const float b1 = -2.0f * A * ((A - 1.0f) + (A + 1.0f) * cosw);
  const float b2 = A * ((A + 1.0f) + (A - 1.0f) * cosw - twoSqrtAAlpha);
  const float a0 = (A + 1.0f) - (A - 1.0f) * cosw + twoSqrtAAlpha;
  const float a1 = 2.0f * ((A - 1.0f) - (A + 1.0f) * cosw);
  const float a2 = (A + 1.0f) - (A - 1.0f) * cosw - twoSqrtAAlpha;
  normalize(b0, b1, b2, a0, a1, a2);
}

void ThreeBandEq::begin(float sampleRate) {
  fs_ = sampleRate;
  rebuild();
}

void ThreeBandEq::setSampleRate(float sampleRate) {
  if (fabsf(sampleRate - fs_) < 0.5f) return;
  fs_ = sampleRate;
  rebuild();
}

void ThreeBandEq::setGains(int8_t lowDb, int8_t midDb, int8_t highDb) {
  if (lowDb > EQ_MAX_DB) lowDb = EQ_MAX_DB;
  if (lowDb < -EQ_MAX_DB) lowDb = -EQ_MAX_DB;
  if (midDb > EQ_MAX_DB) midDb = EQ_MAX_DB;
  if (midDb < -EQ_MAX_DB) midDb = -EQ_MAX_DB;
  if (highDb > EQ_MAX_DB) highDb = EQ_MAX_DB;
  if (highDb < -EQ_MAX_DB) highDb = -EQ_MAX_DB;

  if (lowDb_ == lowDb && midDb_ == midDb && highDb_ == highDb) return;
  lowDb_ = lowDb;
  midDb_ = midDb;
  highDb_ = highDb;
  rebuild();
}

void ThreeBandEq::rebuild() {
  low_.configureLowShelf(fs_, EQ_LOW_HZ, (float)lowDb_, 1.0f);
  mid_.configurePeaking(fs_, EQ_MID_HZ, (float)midDb_, 0.9f);
  high_.configureHighShelf(fs_, EQ_HIGH_HZ, (float)highDb_, 1.0f);
}

void ThreeBandEq::process(int16_t* interleaved, size_t frames) {
  if (!enabled_) return;
  if (!low_.active() && !mid_.active() && !high_.active()) return;

  for (size_t i = 0; i < frames; ++i) {
    for (uint8_t ch = 0; ch < 2; ++ch) {
      float x = (float)interleaved[i * 2 + ch];
      float y = x;
      if (low_.active())  y = low_.process(y, ch);
      if (mid_.active())  y = mid_.process(y, ch);
      if (high_.active()) y = high_.process(y, ch);

      if (y > 32767.0f) y = 32767.0f;
      else if (y < -32768.0f) y = -32768.0f;
      interleaved[i * 2 + ch] = (int16_t)y;
    }
  }
}
