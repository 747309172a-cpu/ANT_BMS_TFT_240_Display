#include "src/tft_display.h"

namespace {

TftDisplay display;

struct Sample {
  float percent;
  uint16_t deltaMillivolts;
  int16_t mosTemperatureC;
  int32_t powerWatts;
};

// The sequence deliberately hits the requested color boundaries so each
// display color can be checked without a connected BMS.
constexpr Sample kSamples[] = {
    {72.0f, 15, 32, 1250},
    {72.0f, 15, 32, -1250},
    {60.0f, 20, 10, 400},
    {55.0f, 21, 11, 401},
    {45.0f, 30, 30, 1500},
    {35.0f, 31, 31, 1501},
    {45.0f, 30, 32, -2300},
    {25.0f, 50, 50, 2000},
    {15.0f, 51, 51, 2001},
    {4.0f, 18, -15, 350},
    {2.0f, 51, 52, 2201},
    {0.0f, 0, -20, 0},
};

constexpr uint32_t kSampleDurationMs = 5000;
uint8_t sampleIndex = 0;
uint32_t sampleStartedAt = 0;

}  // namespace

void setup() {
  if (!display.begin()) {
    while (true) delay(1000);
  }
  sampleStartedAt = millis();
}

void loop() {
  const uint32_t now = millis();
  if (static_cast<uint32_t>(now - sampleStartedAt) >= kSampleDurationMs) {
    sampleIndex = static_cast<uint8_t>(
        (sampleIndex + 1U) % (sizeof(kSamples) / sizeof(kSamples[0])));
    sampleStartedAt = now;
  }

  const Sample &sample = kSamples[sampleIndex];
  display.readings(sample.percent, sample.deltaMillivolts,
                   sample.mosTemperatureC, sample.powerWatts, now);
  delay(5);
}
