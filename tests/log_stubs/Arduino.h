#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string>
struct TestSerial {
  bool connected = false;
  int capacity = 0;
  unsigned writes = 0;
  std::string output;
  explicit operator bool() const { return connected; }
  int availableForWrite() const { return capacity; }
  size_t write(const uint8_t *bytes, size_t length) {
    ++writes;
    output.append(reinterpret_cast<const char *>(bytes), length);
    return length;
  }
};
extern TestSerial Serial;
