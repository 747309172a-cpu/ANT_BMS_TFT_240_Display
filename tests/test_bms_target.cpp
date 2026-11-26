#include <assert.h>
#include <stdio.h>

#include "bms_target.h"
#include "config.h"

int main() {
  using BmsTarget::matches;
  using BmsTarget::isMacAddress;
  const char *mac = "AA:BB:CC:DD:7C:2C";
  assert(matches("ANT@BLE24CBUB-7C2C", "11:22:33:44:55:66", ""));
  assert(matches("ant@BLE24CBUB-7C2C", "11:22:33:44:55:66", ""));
  assert(matches("some-ANT@device", "11:22:33:44:55:66", ""));
  assert(matches("ANT-BMS-01", "11:22:33:44:55:66", ""));
  assert(matches("ant-display", "11:22:33:44:55:66", ""));
  assert(!matches("", "11:22:33:44:55:66", ""));
  assert(!matches("JK-BMS", "11:22:33:44:55:66", ""));
  assert(!matches("dukang", "11:22:33:44:55:66", ""));
  assert(!matches("ANT@BLE24CBUB-7C2C", "AA:BB:CC:DD:7C:2D", mac));
  assert(matches("dukang", "aa:bb:cc:dd:7c:2c", mac));
  assert(!matches("ANT-BMS", "GG:BB:CC:DD:7C:2C", "GG:BB:CC:DD:7C:2C"));
  assert(isMacAddress("AA:BB:CC:DD:7C:2C"));
  assert(!isMacAddress("GG:BB:CC:DD:7C:2C"));
  puts("BMS target: original ANT@/ANT-prefix search, optional MAC pinning: PASS");
}
