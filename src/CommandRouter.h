#pragma once
#include <Arduino.h>

// 统一命令入口：串口、BLE、Web 都走这里
// 支持：
//   VOL=60           音量 0-100
//   EQ=3,0,-2        低/中/高增益，单位 dB，范围 -12~12
//   EQON=1           均衡器开关
//   LED=1            灯效模式 0关 1频谱 2VU
//   PLAY|PAUSE|STOP|NEXT|PREV
//   STATUS           返回当前状态
void handleCommand(const String& line, String* reply = nullptr);
