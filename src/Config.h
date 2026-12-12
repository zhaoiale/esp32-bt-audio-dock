#pragma once
#include <Arduino.h>

// ============================================================
//  硬件与功能配置
//  这块全是我自己板子上的接法，换硬件只改这里就行
// ============================================================

// ---------- 蓝牙 ----------
#define BT_DEVICE_NAME          "AudioDock"   // 手机蓝牙列表里显示的名字

// ---------- I2S 输出 ----------
// 接 PCM5102 / ES9023 / MAX98357A 这类 DAC 或数字功放都行
#define PIN_I2S_BCLK            26
#define PIN_I2S_LRCK            25
#define PIN_I2S_DOUT            22

// ---------- WS2812 频谱点阵 ----------
// 8 行 x 32 列 = 256 颗灯，16 个频段每个占 2 列
#define LED_ENABLED             1
#define PIN_LED_DATA            13
#define LED_MATRIX_WIDTH        32
#define LED_MATRIX_HEIGHT       8
#define LED_MATRIX_SERPENTINE   1             // 1 = 逐行蛇形走线，0 = 每行都是左到右
#define LED_BRIGHTNESS          48

// ---------- 音频流水线 ----------
#define AUDIO_SAMPLE_RATE       44100
#define AUDIO_RING_BUFFER_SIZE  (32 * 1024)   // 蓝牙收到的 PCM 先丢这里，约 180 ms 余量
#define AUDIO_TASK_CORE         1
#define AUDIO_TASK_PRIORITY     19
#define AUDIO_BLOCK_SAMPLES     512           // 每次最多处理 512 帧（约 11.6 ms）

// ---------- 频谱 ----------
#define FFT_SIZE                512
#define SPECTRUM_BANDS          16
#define SPECTRUM_MIN_HZ         60
#define SPECTRUM_MAX_HZ         16000
#define SPECTRUM_FPS            25

// ---------- 均衡器 ----------
#define EQ_LOW_HZ               120.0f
#define EQ_MID_HZ               1000.0f
#define EQ_HIGH_HZ              6000.0f
#define EQ_MAX_DB               12
#define EQ_DEFAULT_LOW_DB       0
#define EQ_DEFAULT_MID_DB       0
#define EQ_DEFAULT_HIGH_DB      0

// ---------- 网络 ----------
#define WIFI_AP_PREFIX          "AudioDock"   // 实际 SSID 是 AudioDock-XXXX（芯片 ID 后四位）
#define WIFI_AP_PASSWORD        "audiodock"   // 至少 8 位
#define MDNS_HOST               "audiodock"   // 浏览器访问 http://audiodock.local
#define WEB_PORT                80

// ---------- 音量 ----------
#define VOLUME_DEFAULT          60
#define VOLUME_MAX              100

// ---------- BLE 自定义服务 ----------
// 用 nRF Connect 之类的 App 可以直接读状态、发控制指令
#define BLE_SERVICE_UUID        "8f1a0001-7c3b-4d2e-9a55-6b1c2d3e4f50"
#define BLE_STATUS_CHAR_UUID    "8f1a0002-7c3b-4d2e-9a55-6b1c2d3e4f50"
#define BLE_CMD_CHAR_UUID       "8f1a0003-7c3b-4d2e-9a55-6b1c2d3e4f50"
#define BLE_SPEC_CHAR_UUID      "8f1a0004-7c3b-4d2e-9a55-6b1c2d3e4f50"
#define BLE_NOTIFY_INTERVAL_MS  1000
#define BLE_SPECTRUM_INTERVAL_MS 200
