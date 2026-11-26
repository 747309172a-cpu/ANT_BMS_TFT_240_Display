#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <vector>

#include "ant_protocol.h"
#include "display_logic.h"

#ifdef ANT_REFERENCE
#include "protocol/ant_protocol.h"
uint32_t millis() { return 1000U; }
namespace DiagnosticLog {
bool begin() { return true; }
void write(const char *) {}
void printf(const char *, ...) {}
}
static BmsData referenceReading;
static unsigned referenceCount = 0;
static void referenceStatus(const BmsData &data) { referenceReading = data; ++referenceCount; }
#endif

static void put16(std::vector<uint8_t> &frame, size_t index, uint16_t value) {
  frame[index] = static_cast<uint8_t>(value);
  frame[index + 1] = static_cast<uint8_t>(value >> 8U);
}

static void seal(std::vector<uint8_t> &frame) {
  uint16_t crc = 0xFFFF;
  for (size_t i = 1; i < frame.size() - 4; ++i) {
    crc ^= frame[i];
    for (unsigned b = 0; b < 8; ++b) {
      crc = (crc & 1U) ? static_cast<uint16_t>((crc >> 1U) ^ 0xA001U)
                       : static_cast<uint16_t>(crc >> 1U);
    }
  }
  put16(frame, frame.size() - 4, crc);
  frame[frame.size() - 2] = 0xAA;
  frame[frame.size() - 1] = 0x55;
}

// Layout follows the original ANT parser, including variable cell/temp arrays.
static std::vector<uint8_t> status(uint8_t cells, uint8_t temperatures,
                                    uint16_t pack, uint16_t delta) {
  const size_t offset = 2U * (cells + temperatures);
  std::vector<uint8_t> frame(116U + offset, 0);
  frame[0] = 0x7E;
  frame[1] = 0xA1;
  frame[2] = 0x11;
  frame[5] = static_cast<uint8_t>(frame.size() - 10);
  frame[8] = temperatures;
  frame[9] = cells;
  for (unsigned i = 0; i < cells; ++i) put16(frame, 34 + 2 * i, 3700);
  if (cells > 1) put16(frame, 36, static_cast<uint16_t>(3700 + delta));
  for (unsigned i = 0; i < temperatures; ++i) put16(frame, 34 + 2 * cells + 2 * i, 25);
  put16(frame, 38 + offset, pack);
  put16(frame, 34 + offset, 25); // MOS temperature in degrees C.
  put16(frame, 40 + offset, 100); // ANT sign convention: -10.0 A.
  put16(frame, 42 + offset, 12);  // BMS SOC deliberately differs from voltage SOC.
  put16(frame, 82 + offset, 999); // Delta must come from cell max-min, as in original.
  seal(frame);
  return frame;
}

static unsigned feed(Ant::Decoder &decoder, const std::vector<uint8_t> &bytes,
                     uint32_t now, Ant::Reading &reading) {
  unsigned count = 0;
  for (const uint8_t byte : bytes) if (decoder.push(byte, now, reading)) ++count;
  return count;
}

int main() {
  using DisplayLogic::percentage;
  assert(percentage(6000, 6900, 8400) == 0);
  assert(percentage(6900, 6900, 8400) == 0);
  assert(percentage(7650, 6900, 8400) == 50);
  assert(percentage(7961, 6900, 8400) == 71);
  assert(percentage(8400, 6900, 8400) == 100);
  assert(percentage(9000, 6900, 8400) == 100);
  assert(percentage(6907, 6900, 8400) == 0);
  assert(percentage(6908, 6900, 8400) == 1);
  assert(percentage(7650, 8400, 6900) == 0);

  Ant::Decoder decoder;
  Ant::Reading reading;
  for (uint8_t cells : {uint8_t(1), uint8_t(20), uint8_t(32)}) {
    for (uint8_t temperatures : {uint8_t(0), uint8_t(2), uint8_t(6)}) {
      auto frame = status(cells, temperatures, 7650, 15);
      decoder.reset();
      unsigned count = 0;
      // Simulate BLE fragments arriving at separate loop iterations.
      for (size_t i = 0; i < frame.size(); ++i) {
        count += decoder.push(frame[i], 1000U + static_cast<uint32_t>(i / 20), reading);
      }
      assert(count == 1);
      assert(reading.packCentivolts == 7650);
      assert(reading.deltaMillivolts == (cells == 1 ? 0 : 15));
      assert(reading.mosTemperatureC == 25);
      assert(reading.powerWatts == -765);
      assert(percentage(reading.packCentivolts, 6900, 8400) == 50);
#ifdef ANT_REFERENCE
      AntProtocolDecoder reference(referenceStatus, nullptr);
      referenceCount = 0;
      reference.feed(frame.data(), frame.size());
      assert(referenceCount == 1);
      assert(lroundf(referenceReading.totalVoltage * 100) == reading.packCentivolts);
      assert(lroundf(referenceReading.deltaCellVoltage * 1000) == reading.deltaMillivolts);
      assert(referenceReading.mosTemperature == reading.mosTemperatureC);
      assert(referenceReading.power == reading.powerWatts);
#endif
    }
  }

  // ANT current is signed: keep the sign through voltage*current conversion.
  for (int16_t rawCurrent : {int16_t(-100), int16_t(0), int16_t(100)}) {
    auto signedFrame = status(20, 2, 8400, 15);
    put16(signedFrame, 40 + 44, static_cast<uint16_t>(rawCurrent));
    seal(signedFrame);
    decoder.reset();
    assert(feed(decoder, signedFrame, 1000, reading) == 1);
    assert(reading.powerWatts == -static_cast<int32_t>(rawCurrent) * 84 / 10);
#ifdef ANT_REFERENCE
    AntProtocolDecoder reference(referenceStatus, nullptr);
    referenceCount = 0;
    reference.feed(signedFrame.data(), signedFrame.size());
    assert(referenceCount == 1);
    assert(referenceReading.power == reading.powerWatts);
#endif
  }

  auto good = status(20, 2, 8400, 1234);
  decoder.reset();
  assert(feed(decoder, good, 1000, reading) == 1);
  assert(reading.deltaMillivolts == 1234); // Never truncate 1234 mV into 234 mV.
  assert(feed(decoder, good, 1000, reading) == 1); // Adjacent complete frames.
  auto bad = good;
  bad[38 + 44] ^= 0x01; // CRC-corrupt pack value.
  assert(feed(decoder, bad, 1000, reading) == 0);
  assert(feed(decoder, good, 1000, reading) == 1);
  bad = good;
  bad[bad.size() - 1] = 0;
  assert(feed(decoder, bad, 1000, reading) == 0);
  assert(feed(decoder, good, 1000, reading) == 1);
  bad = good;
  put16(bad, 34, 0); // Invalid cell must not look like zero delta.
  seal(bad);
  assert(feed(decoder, bad, 1000, reading) == 0);
  bad = good;
  bad[9] = 33;
  seal(bad);
  assert(feed(decoder, bad, 1000, reading) == 0);
  bad = good;
  bad[8] = 7;
  seal(bad);
  assert(feed(decoder, bad, 1000, reading) == 0);
  bad = good;
  bad[2] = 0x12;
  seal(bad);
  assert(feed(decoder, bad, 1000, reading) == 0);
  bad = good;
  put16(bad, 38 + 44, 0);
  seal(bad);
  assert(feed(decoder, bad, 1000, reading) == 0);

  decoder.reset();
  for (size_t i = 0; i < 60; ++i) assert(!decoder.push(good[i], 1000, reading));
  assert(feed(decoder, good, 2001, reading) == 1); // Discard timed-out partial frame.
  decoder.reset();
  for (size_t i = 0; i < 60; ++i) assert(!decoder.push(good[i], UINT32_MAX - 500U, reading));
  assert(feed(decoder, good, 501, reading) == 1); // Timeout across millis rollover.
  decoder.reset();
  for (unsigned i = 0; i < 2000; ++i) assert(!decoder.push(0x33, 1000, reading));
  assert(feed(decoder, good, 1000, reading) == 1);

  // A plausible header with corrupt length must eventually resynchronize.
  decoder.reset();
  const std::vector<uint8_t> bogus{0x7E, 0xA1, 0x11, 0, 0, 255};
  assert(feed(decoder, bogus, 1000, reading) == 0);
  unsigned recovered = 0;
  for (unsigned i = 0; i < 5; ++i) recovered += feed(decoder, good, 1000, reading);
  assert(recovered >= 3);

#ifdef ANT_REFERENCE
  puts("Original ANT decoder parity: PASS (9 cell/temperature layouts)");
#endif
  puts("ANT framing, CRC, voltage mapping: PASS");
}
