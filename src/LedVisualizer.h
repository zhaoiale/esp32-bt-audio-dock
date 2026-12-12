#pragma once
#include <Arduino.h>

// WS2812 点阵可视化，独立任务跑，避免拖慢音频
class LedVisualizer {
 public:
  void begin();
  void startTask();

 private:
  static void taskEntry(void* arg);
  void run();
};
