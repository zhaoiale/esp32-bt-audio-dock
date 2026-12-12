#pragma once
#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>

// BLE 控制服务（和经典蓝牙 A2DP 同时跑，ESP32 双模）
// 手机装个 nRF Connect 就能读状态、调音量、切歌、改灯效
class BleControl {
 public:
  void begin(const char* deviceName);
  void loop();

 private:
  void publishStatus();
  void publishSpectrum();

  BLEServer* server_ = nullptr;
  BLECharacteristic* statusChar_ = nullptr;
  BLECharacteristic* spectrumChar_ = nullptr;
  uint32_t lastStatusMs_ = 0;
  uint32_t lastSpectrumMs_ = 0;
  bool clientConnected_ = false;
};
