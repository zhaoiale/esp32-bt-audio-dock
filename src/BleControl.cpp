#include "BleControl.h"
#include <stdio.h>
#include "AppState.h"
#include "CommandRouter.h"

namespace {

class CmdCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* ch) override {
    std::string raw = ch->getValue();
    if (raw.empty()) return;
    String cmd(raw.c_str());
    String reply;
    handleCommand(cmd, &reply);
    Serial.printf("[BLE] 收到命令: %s -> %s\n", cmd.c_str(), reply.c_str());
  }
};

class ServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer* server) override {
    Serial.println("[BLE] 客户端已连接");
  }
  void onDisconnect(BLEServer* server) override {
    Serial.println("[BLE] 客户端断开，重新开始广播");
    BLEDevice::startAdvertising();
  }
};

}  // namespace

void BleControl::begin(const char* deviceName) {
  BLEDevice::init(deviceName);
  server_ = BLEDevice::createServer();
  server_->setCallbacks(new ServerCallbacks());

  BLEService* service = server_->createService(BLE_SERVICE_UUID);

  statusChar_ = service->createCharacteristic(
      BLE_STATUS_CHAR_UUID,
      BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
  statusChar_->addDescriptor(new BLE2902());

  BLECharacteristic* cmdChar = service->createCharacteristic(
      BLE_CMD_CHAR_UUID,
      BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  cmdChar->setCallbacks(new CmdCallbacks());

  spectrumChar_ = service->createCharacteristic(
      BLE_SPEC_CHAR_UUID,
      BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
  spectrumChar_->addDescriptor(new BLE2902());

  uint8_t zeros[SPECTRUM_BANDS] = {0};
  spectrumChar_->setValue(zeros, SPECTRUM_BANDS);

  service->start();

  BLEAdvertising* adv = BLEDevice::getAdvertising();
  adv->addServiceUUID(BLE_SERVICE_UUID);
  adv->setScanResponse(true);
  adv->setMinPreferred(0x06);
  adv->setMinPreferred(0x12);
  BLEDevice::startAdvertising();

  Serial.println("[BLE] 控制服务已启动");
}

void BleControl::loop() {
  const uint32_t now = millis();

  if (now - lastStatusMs_ >= BLE_NOTIFY_INTERVAL_MS) {
    lastStatusMs_ = now;
    publishStatus();
  }
  if (now - lastSpectrumMs_ >= BLE_SPECTRUM_INTERVAL_MS) {
    lastSpectrumMs_ = now;
    publishSpectrum();
  }
}

void BleControl::publishStatus() {
  if (statusChar_ == nullptr) return;

  char buf[220];
  stateLock();
  snprintf(buf, sizeof(buf),
           "{\"conn\":%d,\"play\":%d,\"vol\":%u,\"eq\":%d,\"low\":%d,\"mid\":%d,\"high\":%d,\"led\":%u,\"sr\":%u}",
           g_state.btConnected ? 1 : 0, g_state.audioPlaying ? 1 : 0,
           g_state.volume, g_state.eqEnabled ? 1 : 0, g_state.eqLowDb,
           g_state.eqMidDb, g_state.eqHighDb, g_state.ledMode,
           (unsigned)g_state.sampleRate);
  stateUnlock();

  statusChar_->setValue((uint8_t*)buf, strlen(buf));
  statusChar_->notify();
}

void BleControl::publishSpectrum() {
  if (spectrumChar_ == nullptr) return;
  uint8_t bands[SPECTRUM_BANDS];
  spectrumCopy(bands);
  spectrumChar_->setValue(bands, SPECTRUM_BANDS);
  spectrumChar_->notify();
}
