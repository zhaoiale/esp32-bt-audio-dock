#pragma once
#include <Arduino.h>
#include "Config.h"

// 单通道双二阶（biquad）滤波器，DF2T 结构，系数按 RBJ Audio EQ Cookbook 算。
// 左右声道各存一份状态（z1/z2），系数共用。
class Biquad {
 public:
  void configureLowShelf(float fs, float f0, float gainDb, float slope = 1.0f);
  void configurePeaking(float fs, float f0, float gainDb, float q = 0.9f);
  void configureHighShelf(float fs, float f0, float gainDb, float slope = 1.0f);
  void reset();

  inline float process(float x, uint8_t ch) {
    float y = b0_ * x + z1_[ch];
    z1_[ch] = b1_ * x - a1_ * y + z2_[ch];
    z2_[ch] = b2_ * x - a2_ * y;
    return y;
  }

  bool active() const { return active_; }

 private:
  float b0_ = 1.0f, b1_ = 0.0f, b2_ = 0.0f;
  float a1_ = 0.0f, a2_ = 0.0f;
  float z1_[2] = {0.0f, 0.0f};
  float z2_[2] = {0.0f, 0.0f};
  bool active_ = false;

  void normalize(float b0, float b1, float b2, float a0, float a1, float a2);
};

// 三段均衡：低频搁架 + 中频峰值 + 高频搁架
// 全部参数为 0 或者关掉开关时直接旁路，不浪费 CPU
class ThreeBandEq {
 public:
  void begin(float sampleRate);
  void setSampleRate(float sampleRate);
  void setGains(int8_t lowDb, int8_t midDb, int8_t highDb);
  void setEnabled(bool enabled) { enabled_ = enabled; }
  bool enabled() const { return enabled_; }

  // 原地处理交错排列的 16bit 立体声 PCM
  void process(int16_t* interleaved, size_t frames);

 private:
  void rebuild();

  Biquad low_;
  Biquad mid_;
  Biquad high_;
  float fs_ = (float)AUDIO_SAMPLE_RATE;
  int8_t lowDb_ = EQ_DEFAULT_LOW_DB;
  int8_t midDb_ = EQ_DEFAULT_MID_DB;
  int8_t highDb_ = EQ_DEFAULT_HIGH_DB;
  bool enabled_ = true;
};
