#include "LedVisualizer.h"
#include "Config.h"
#include "AppState.h"

#if LED_ENABLED
#include <FastLED.h>

namespace {

CRGB leds[LED_MATRIX_WIDTH * LED_MATRIX_HEIGHT];
uint8_t peak[SPECTRUM_BANDS] = {0};

inline uint16_t xy(uint16_t x, uint16_t y) {
#if LED_MATRIX_SERPENTINE
  if (y & 1) return y * LED_MATRIX_WIDTH + (LED_MATRIX_WIDTH - 1 - x);
#endif
  return y * LED_MATRIX_WIDTH + x;
}

void drawSpectrum(const uint8_t* bands) {
  const uint8_t colsPerBand = LED_MATRIX_WIDTH / SPECTRUM_BANDS;  // 32/16 = 2

  for (int b = 0; b < SPECTRUM_BANDS; ++b) {
    uint8_t h = (uint8_t)((uint16_t)bands[b] * LED_MATRIX_HEIGHT / 255);
    if (h > LED_MATRIX_HEIGHT) h = LED_MATRIX_HEIGHT;

    // 峰值下落
    if (bands[b] > peak[b]) peak[b] = bands[b];
    else if (peak[b] > 6) peak[b] -= 6;
    else peak[b] = 0;
    uint8_t peakRow = (uint8_t)((uint16_t)peak[b] * LED_MATRIX_HEIGHT / 255);

    for (int c = 0; c < colsPerBand; ++c) {
      int x = b * colsPerBand + c;
      for (int y = 0; y < LED_MATRIX_HEIGHT; ++y) {
        CRGB color = CRGB::Black;
        if (y < h) {
          uint8_t hue = 150 - y * 14;  // 底部青绿，越往上越偏黄
          color = CHSV(hue, 220, 255);
        } else if (y == peakRow && peakRow > 0) {
          color = CRGB(120, 140, 160);  // 峰值标记
        }
        leds[xy(x, y)] = color;
      }
    }
  }
}

void drawVu(const uint8_t* bands) {
  uint16_t sum = 0;
  for (int i = 0; i < SPECTRUM_BANDS; ++i) sum += bands[i];
  uint8_t level = (uint8_t)(sum / SPECTRUM_BANDS);
  uint8_t rows = (uint8_t)((uint16_t)level * LED_MATRIX_HEIGHT / 255);

  for (int y = 0; y < LED_MATRIX_HEIGHT; ++y) {
    CRGB color = CRGB::Black;
    if (y < rows) color = CHSV(150 - y * 14, 220, 255);
    for (int x = 0; x < LED_MATRIX_WIDTH; ++x) leds[xy(x, y)] = color;
  }
}

}  // namespace
#endif

void LedVisualizer::begin() {
#if LED_ENABLED
  FastLED.addLeds<WS2812B, PIN_LED_DATA, GRB>(leds, LED_MATRIX_WIDTH * LED_MATRIX_HEIGHT);
  FastLED.setBrightness(LED_BRIGHTNESS);
  FastLED.clear(true);
  Serial.println("[灯效] WS2812 点阵初始化完成");
#endif
}

void LedVisualizer::startTask() {
#if LED_ENABLED
  xTaskCreatePinnedToCore(taskEntry, "led_visual", 4096, this, 2, nullptr, 1);
#endif
}

void LedVisualizer::taskEntry(void* arg) {
  static_cast<LedVisualizer*>(arg)->run();
}

void LedVisualizer::run() {
#if LED_ENABLED
  TickType_t last = xTaskGetTickCount();
  const TickType_t period = pdMS_TO_TICKS(1000 / SPECTRUM_FPS);
  uint8_t lastMode = 255;

  for (;;) {
    uint8_t bands[SPECTRUM_BANDS];
    spectrumCopy(bands);

    uint8_t mode;
    stateLock();
    mode = g_state.ledMode;
    stateUnlock();

    if (mode == 0) {
      if (lastMode != 0) FastLED.clear(true);  // 只在切到关闭时清一次屏
    } else if (mode == 1) {
      drawSpectrum(bands);
    } else {
      drawVu(bands);
    }

    if (mode != 0) FastLED.show();
    lastMode = mode;

    vTaskDelayUntil(&last, period);
  }
#else
  vTaskDelete(nullptr);
#endif
}
