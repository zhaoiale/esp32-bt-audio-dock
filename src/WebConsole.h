#pragma once
#include <Arduino.h>

// WiFi 热点 + 网页控制台
// 连上 AudioDock-XXXX 热点后浏览器打开 http://audiodock.local 就能控制和看频谱
class WebConsole {
 public:
  void begin();
  void loop();
};
