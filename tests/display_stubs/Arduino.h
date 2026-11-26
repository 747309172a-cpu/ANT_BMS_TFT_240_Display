#pragma once
#include <stddef.h>
#include <stdint.h>
#include "config.h"
#define PROGMEM
#define OUTPUT 1
#define LOW 0
#define HIGH 1
#define pgm_read_byte(p) (*reinterpret_cast<const uint8_t *>(p))
#define pgm_read_word(p) (*reinterpret_cast<const uint16_t *>(p))
#define pgm_read_ptr(p) (*(p))
extern uint32_t simulatedMillis;
extern int simulatedDc;
inline uint32_t millis() { return simulatedMillis; }
inline void delay(uint32_t duration) { simulatedMillis += duration; }
inline void pinMode(int, int) {}
inline void digitalWrite(int pin, int value) {
  if (pin == Config::Pins::TftDc) simulatedDc = value;
}
