#pragma once

#include <Arduino.h>
#include <stdarg.h>
#include <stdio.h>

// Only called from loop/setup. A full or unopened USB console must never
// hold up BLE parsing or display animation. setup sets the TX timeout to zero.
namespace UsbLog {
inline void printf(const char *format, ...) {
  if (!Serial) return;
  char text[256];
  va_list args;
  va_start(args, format);
  const int count = vsnprintf(text, sizeof(text), format, args);
  va_end(args);
  if (count <= 0 || static_cast<size_t>(count) >= sizeof(text) ||
      Serial.availableForWrite() < count) return;
  Serial.write(reinterpret_cast<const uint8_t *>(text), static_cast<size_t>(count));
}
inline void println(const char *text) { printf("%s\n", text); }
}  // namespace UsbLog
