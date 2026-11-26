#pragma once

#include <stddef.h>
#include <stdint.h>

namespace Ant {

// Copied byte for byte from the original project's ANT read-status request.
constexpr uint8_t StatusRequest[] = {
    0x7E, 0xA1, 0x01, 0x00, 0x00, 0xBE, 0x18, 0x55, 0xAA, 0x55};
constexpr const char *ServiceUuid = "ffe0";
constexpr const char *DataUuid = "ffe1";

struct Reading {
  uint16_t packCentivolts = 0;
  uint16_t deltaMillivolts = 0;
  int16_t mosTemperatureC = 0;
  int32_t powerWatts = 0;
};

class Decoder {
 public:
  void reset();
  bool push(uint8_t byte, uint32_t nowMs, Reading &reading);

 private:
  bool parseStatus(size_t length, Reading &reading) const;
  void discard(size_t count);

  // ANT's one-byte payload length permits at most 255 + 10 bytes.
  uint8_t buffer_[265] = {};
  size_t size_ = 0;
  uint32_t lastByteAt_ = 0;
};

}  // namespace Ant
