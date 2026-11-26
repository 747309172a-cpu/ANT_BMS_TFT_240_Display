#pragma once

#include <stddef.h>
#include <stdint.h>

class TftDisplay {
 public:
  bool begin();
  bool readings(float percent, uint16_t deltaMillivolts, int16_t mosTemperatureC,
                int32_t powerWatts, uint32_t nowMs = 0);
  bool dashes();

 private:
  void command(uint8_t value);
  void data(const uint8_t *bytes, size_t length);
  void chipSelect(bool selected);
  void setWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1);
  void beginRegion(int x, int y, int width, int height);
  void endRegion();
  void clearGutters();
  void fillRect(int x, int y, int width, int height, uint16_t color);
  void drawRect(int x, int y, int width, int height, uint16_t color);
  void fillRoundRect(int x, int y, int width, int height, int radius, uint16_t color);
  void drawRoundRect(int x, int y, int width, int height, int radius, int thickness,
                     uint16_t color);
  void drawSegmentNumber(const char *text, int x, int y, int digitWidth, int height,
                         int thickness, int gap, uint16_t color);
  void drawGlyph(char character, int x, int y, uint8_t scale, uint16_t color);
  void drawText(const char *text, int x, int y, uint8_t scale, uint16_t color);
  void drawGfxText(const char *text, int x, int baseline, const void *font,
                   uint16_t color, uint16_t background, uint8_t scalePercent = 100U);
  void drawFittedText(const char *text, int left, int top, int width, int height,
                       const void *font, uint16_t color, uint8_t maximumScale);
  void drawLargeDelta(const char *text, uint16_t color);
  void drawStaticUi(const char *percentText, const char *deltaText);
  void drawBattery(float percent, bool blinkVisible);
  void drawPercent(float percent, bool blinkVisible);
  void drawDelta(uint16_t deltaMillivolts);
  void drawTemperature(int16_t temperatureC);
  void drawPower(int32_t powerWatts);
  uint16_t deltaColor(uint16_t deltaMillivolts) const;
  uint16_t temperatureColor(int16_t temperatureC) const;
  uint16_t powerColor(uint32_t powerMagnitudeWatts) const;

  bool initialized_ = false;
  bool lowBlinkActive_ = false;
  bool lowBlinkVisible_ = true;
  uint32_t lowBlinkToggledAt_ = 0;
  uint32_t lastFrameAt_ = 0;
  uint32_t transitionStartedAt_ = 0;
  bool hasFrame_ = false;
  bool lastWasDash_ = false;
  bool hasTarget_ = false;
  float targetPercent_ = 0.0f;
  float transitionFrom_ = 0.0f;
  float displayPercent_ = 0.0f;
  float lastDrawnBatteryPercent_ = -1.0f;
  int lastPercentLabel_ = -1;
  uint16_t lastPercentColor_ = 0;
  bool lastPercentBlinkVisible_ = true;
  bool percentDrawn_ = false;
  uint16_t lastDelta_ = 0xffffU;
  bool deltaDrawn_ = false;
  int16_t lastTemperature_ = 0x7fff;
  int32_t lastPower_ = INT32_MIN;
  bool temperatureDrawn_ = false;
  bool powerDrawn_ = false;
  int lastLiquidWidth_ = -1;
  uint16_t lastLiquidColor_ = 0;
  bool lastLiquidVisible_ = true;
  bool lastBlinkVisible_ = true;
};
