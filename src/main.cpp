#include <Arduino.h>

#include "Config.h"
#include "AppState.h"
#include "AudioPipeline.h"
#include "BtAudio.h"
#include "BleControl.h"
#include "WebConsole.h"
#include "LedVisualizer.h"
#include "CommandRouter.h"

// ---------- 全局对象与共享状态 ----------
DockState g_state;
SemaphoreHandle_t g_stateMutex = nullptr;

uint8_t g_spectrum[SPECTRUM_BANDS] = {0};
portMUX_TYPE g_spectrumMux = portMUX_INITIALIZER_UNLOCKED;

AudioPipeline g_audio;
BtAudio g_bt;
BleControl g_ble;
WebConsole g_web;
LedVisualizer g_led;

namespace {
String serialLine;
uint32_t lastTickMs = 0;
}

static void printBanner() {
  Serial.println();
  Serial.println("========================================");
  Serial.println("  ESP32 蓝牙音频坞 (BT Audio Dock)");
  Serial.println("  A2DP 接收 + 三段EQ + FFT频谱 + BLE/WiFi 控制");
  Serial.println("========================================");
  Serial.printf("芯片: %s  核心: %d  主频: %u MHz\n", ESP.getChipModel(),
                ESP.getChipCores(), (unsigned)getCpuFrequencyMhz());
  Serial.printf("固件: %s %s\n", __DATE__, __TIME__);
}

static void pollSerial() {
  while (Serial.available() > 0) {
    char c = (char)Serial.read();
    if (c == '\n' || c == '\r') {
      if (serialLine.length() > 0) {
        String reply;
        handleCommand(serialLine, &reply);
        if (reply.length()) Serial.println(reply);
        serialLine = "";
      }
    } else if (c >= 32 && c < 127) {
      if (serialLine.length() < 96) serialLine += c;
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(300);
  printBanner();

  g_stateMutex = xSemaphoreCreateMutex();
  if (g_stateMutex == nullptr) {
    Serial.println("[系统] 互斥锁创建失败，重启");
    ESP.restart();
  }

  stateLock();
  g_state.volume = VOLUME_DEFAULT;
  g_state.eqEnabled = true;
  g_state.eqLowDb = EQ_DEFAULT_LOW_DB;
  g_state.eqMidDb = EQ_DEFAULT_MID_DB;
  g_state.eqHighDb = EQ_DEFAULT_HIGH_DB;
  g_state.ledMode = 1;
  g_state.sampleRate = AUDIO_SAMPLE_RATE;
  stateUnlock();

  // 1) 音频流水线先把 I2S 和任务拉起来
  g_audio.setVolume(VOLUME_DEFAULT);
  g_audio.setEqGains(EQ_DEFAULT_LOW_DB, EQ_DEFAULT_MID_DB, EQ_DEFAULT_HIGH_DB);
  if (!g_audio.begin(AUDIO_SAMPLE_RATE)) {
    Serial.println("[系统] 音频初始化失败，请检查接线");
  }
  g_audio.startTask();

  // 2) 蓝牙 A2DP
  g_bt.begin(BT_DEVICE_NAME);

  // 3) BLE 控制服务（建立在同一个蓝牙控制器上）
  g_ble.begin(BT_DEVICE_NAME);

  // 4) WiFi 热点 + 网页
  g_web.begin();

  // 5) 灯效
  g_led.begin();
  g_led.startTask();

  Serial.println("[系统] 启动完成，串口输入 help 查看命令");
}

void loop() {
  g_web.loop();
  g_ble.loop();
  pollSerial();

  uint32_t now = millis();
  if (now - lastTickMs >= 1000) {
    lastTickMs = now;
    stateLock();
    g_state.uptimeSec += 1;
    g_state.dropBytes = g_audio.droppedBytes();
    stateUnlock();
  }

  delay(2);
}
