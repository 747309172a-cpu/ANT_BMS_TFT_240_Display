#include <assert.h>
#include <stdio.h>

#include "display_logic.h"

int main() {
  using namespace DisplayLogic;

  assert(percentageFloat(6900, 6900, 8400) == 0.0f);
  assert(percentageFloat(7650, 6900, 8400) > 49.9f);
  assert(percentage(8400, 6900, 8400) == 100);
  assert(percentage(6800, 6900, 8400) == 0);
  assert(clampPercent(-1.0f) == 0.0f);
  assert(clampPercent(101.0f) == 100.0f);
  assert(smoothStep(0.0f, 100.0f, 0.0f) == 0.0f);
  assert(smoothStep(0.0f, 100.0f, 1.0f) == 100.0f);
  assert(smoothStep(0.0f, 100.0f, 0.5f) == 50.0f);
  assert(batteryColor(100.0f) != batteryColor(10.0f));
  assert(batteryColor(10.0f) != batteryColor(0.0f));
  assert(lowBatteryBlink(0.0f));
  assert(lowBatteryBlink(4.0f));
  assert(!lowBatteryBlink(5.0f));
  assert(blinkVisible(0));
  assert(blinkVisible(599));
  assert(!blinkVisible(600));
  assert(blinkVisible(1200));

  puts("TFT smooth percentage, gradient color and low-battery animation: PASS");
}
