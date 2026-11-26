#include <assert.h>
#include <stdio.h>
#include <string>
#include "usb_log.h"
TestSerial Serial;
int main() {
  Serial.capacity = 256;
  UsbLog::println("unopened");
  assert(Serial.writes == 0);
  Serial.connected = true;
  Serial.capacity = 2;
  UsbLog::println("full console");
  assert(Serial.writes == 0);
  Serial.capacity = 256;
  UsbLog::printf("power=%d\n", -1250);
  assert(Serial.output == "power=-1250\n" && Serial.writes == 1);
  UsbLog::printf("%s", std::string(400, 'x').c_str());
  assert(Serial.writes == 1);  // Oversized messages are dropped, never allocated.
  puts("USB logging: unopened/full console and oversized messages do not write or wait: PASS");
}
