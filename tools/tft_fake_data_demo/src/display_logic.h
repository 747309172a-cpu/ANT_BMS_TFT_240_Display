#pragma once

#include <stdint.h>

namespace DisplayLogic {

inline float clampPercent(float percent) {
  if (percent < 0.0f) return 0.0f;
  if (percent > 100.0f) return 100.0f;
  return percent;
}

inline float percentageFloat(uint16_t packCentivolts,
                             uint16_t emptyCentivolts,
                             uint16_t fullCentivolts) {
  if (fullCentivolts <= emptyCentivolts || packCentivolts <= emptyCentivolts) return 0.0f;
  if (packCentivolts >= fullCentivolts) return 100.0f;
  return static_cast<float>(packCentivolts - emptyCentivolts) * 100.0f /
         static_cast<float>(fullCentivolts - emptyCentivolts);
}

inline uint8_t percentage(uint16_t packCentivolts,
                          uint16_t emptyCentivolts,
                          uint16_t fullCentivolts) {
  return static_cast<uint8_t>(percentageFloat(packCentivolts, emptyCentivolts, fullCentivolts) + 0.5f);
}

constexpr uint16_t rgb565(uint8_t red, uint8_t green, uint8_t blue) {
  return static_cast<uint16_t>(((red >> 3U) << 11U) | ((green >> 2U) << 5U) | (blue >> 3U));
}

inline uint16_t blendRgb565(uint16_t first, uint16_t second, float amount) {
  if (amount < 0.0f) amount = 0.0f;
  if (amount > 1.0f) amount = 1.0f;
  const int r1 = (first >> 11U) & 0x1fU;
  const int g1 = (first >> 5U) & 0x3fU;
  const int b1 = first & 0x1fU;
  const int r2 = (second >> 11U) & 0x1fU;
  const int g2 = (second >> 5U) & 0x3fU;
  const int b2 = second & 0x1fU;
  const int red = static_cast<int>(r1 + (r2 - r1) * amount + 0.5f);
  const int green = static_cast<int>(g1 + (g2 - g1) * amount + 0.5f);
  const int blue = static_cast<int>(b1 + (b2 - b1) * amount + 0.5f);
  return static_cast<uint16_t>((red << 11U) | (green << 5U) | blue);
}

inline uint16_t batteryColor(float percent) {
  struct Stop {
    float percent;
    uint16_t color;
  };
  constexpr Stop stops[] = {
      {0.0f, rgb565(224, 42, 58)},
      {10.0f, rgb565(246, 91, 44)},
      {25.0f, rgb565(255, 166, 42)},
      {45.0f, rgb565(255, 220, 61)},
      {70.0f, rgb565(153, 218, 58)},
      {100.0f, rgb565(41, 199, 98)},
  };
  percent = clampPercent(percent);
  for (uint8_t i = 1; i < sizeof(stops) / sizeof(stops[0]); ++i) {
    if (percent <= stops[i].percent) {
      const float span = stops[i].percent - stops[i - 1U].percent;
      const float amount = (percent - stops[i - 1U].percent) / span;
      return blendRgb565(stops[i - 1U].color, stops[i].color, amount);
    }
  }
  return stops[sizeof(stops) / sizeof(stops[0]) - 1U].color;
}

inline float smoothStep(float from, float to, float progress) {
  if (progress < 0.0f) progress = 0.0f;
  if (progress > 1.0f) progress = 1.0f;
  const float eased = progress * progress * (3.0f - 2.0f * progress);
  return from + (to - from) * eased;
}

inline bool lowBatteryBlink(float percent) {
  return percent >= 0.0f && percent < 5.0f;
}

inline bool blinkVisible(uint32_t nowMs) {
  return (nowMs % 1200U) < 600U;
}

}  // namespace DisplayLogic
