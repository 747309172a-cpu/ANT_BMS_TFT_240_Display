#include "ant_protocol.h"

#include <string.h>

namespace Ant {
namespace {

uint16_t u16(const uint8_t *data) {
  return static_cast<uint16_t>(data[0]) |
         static_cast<uint16_t>(static_cast<uint16_t>(data[1]) << 8U);
}

int16_t i16(const uint8_t *data) {
  return static_cast<int16_t>(u16(data));
}

uint16_t crc16(const uint8_t *data, size_t length) {
  uint16_t crc = 0xFFFFU;
  for (size_t i = 0; i < length; ++i) {
    crc ^= data[i];
    for (unsigned bit = 0; bit < 8; ++bit) {
      crc = (crc & 1U) ? static_cast<uint16_t>((crc >> 1U) ^ 0xA001U)
                       : static_cast<uint16_t>(crc >> 1U);
    }
  }
  return crc;
}

}  // namespace

void Decoder::reset() {
  size_ = 0;
  lastByteAt_ = 0;
}

void Decoder::discard(size_t count) {
  memmove(buffer_, buffer_ + count, size_ - count);
  size_ -= count;
}

bool Decoder::push(uint8_t byte, uint32_t nowMs, Reading &reading) {
  if (size_ > 0 && static_cast<uint32_t>(nowMs - lastByteAt_) > 1000U) reset();
  lastByteAt_ = nowMs;
  if (size_ == sizeof(buffer_)) discard(1);
  buffer_[size_++] = byte;

  while (size_ > 0) {
    if (buffer_[0] != 0x7E || (size_ > 1 && buffer_[1] != 0xA1)) {
      discard(1);
      continue;
    }
    if (size_ < 6) return false;
    const size_t length = static_cast<size_t>(buffer_[5]) + 10U;
    if (size_ < length) return false;
    if (buffer_[length - 2] != 0xAA || buffer_[length - 1] != 0x55 ||
        crc16(buffer_ + 1, length - 5) != u16(buffer_ + length - 4)) {
      discard(1);
      continue;
    }
    const bool valid = buffer_[2] == 0x11 && parseStatus(length, reading);
    discard(length);
    if (valid) return true;
  }
  return false;
}

bool Decoder::parseStatus(size_t length, Reading &reading) const {
  if (length < 14) return false;
  const uint8_t temperatures = buffer_[8];
  const uint8_t cells = buffer_[9];
  if (temperatures > 6 || cells == 0 || cells > 32) return false;
  const size_t offset = 2U * (static_cast<size_t>(cells) + temperatures);
  // Keep the original parser's complete status-layout boundary check.
  if (112U + offset > length - 4U) return false;

  const uint16_t pack = u16(buffer_ + 38U + offset);
  if (pack == 0) return false;
  uint16_t minimum = 65535U;
  uint16_t maximum = 0;
  for (uint8_t i = 0; i < cells; ++i) {
    const uint16_t mv = u16(buffer_ + 34U + 2U * i);
    // Reject incomplete cell readings instead of displaying a false small delta.
    if (mv < 100U || mv > 6500U) return false;
    if (mv < minimum) minimum = mv;
    if (mv > maximum) maximum = mv;
  }
  reading.packCentivolts = pack;
  // ANT status fields after the variable cell/temperature arrays use this offset.
  reading.mosTemperatureC = i16(buffer_ + 34U + offset);
  if (reading.mosTemperatureC < -80 || reading.mosTemperatureC > 200) return false;
  const int16_t currentDeciamp = i16(buffer_ + 40U + offset);
  const int32_t currentDeciampSigned = -static_cast<int32_t>(currentDeciamp);
  const int64_t powerProduct = static_cast<int64_t>(pack) * currentDeciampSigned;
  reading.powerWatts = static_cast<int32_t>(
      powerProduct >= 0 ? (powerProduct + 500) / 1000 : (powerProduct - 500) / 1000);
  // The original ANT decoder also derives delta from max/min cell readings.
  reading.deltaMillivolts = static_cast<uint16_t>(maximum - minimum);
  return true;
}

}  // namespace Ant
