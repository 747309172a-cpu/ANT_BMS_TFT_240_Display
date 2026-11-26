#include "tft_display.h"

#include <Arduino.h>
#include <SPI.h>
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "config.h"
#include "display_logic.h"
#include "Fonts/gfxfont.h"
#include "Fonts/FreeSansBold9pt7b.h"
#include "Fonts/FreeSansBold12pt7b.h"
#include "Fonts/FreeSansBold18pt7b.h"
#include "Fonts/FreeSansBold24pt7b.h"

namespace {

// ESP32-C3 hardware SPI; begin() routes SCK/MOSI through the GPIO matrix.
SPIClass &spi = SPI;
// One reusable card buffer, sized for the largest (126 x 138) card.
// Compose background, outline and all digits before sending any of them.
// Fixed storage avoids allocations during animation and leaves BLE/Wi-Fi heap free.
uint8_t regionPixels[126U * 138U * 2U] = {};
struct Region {
  int x = 0, y = 0, width = 0, height = 0;
  bool active = false;
} region;

// Concentric capsules: five-pixel shell, then a two-pixel black gap on all sides.
namespace BatteryGeometry {
constexpr int X = 5;
constexpr int Y = 8;
constexpr int Width = 146;
constexpr int Height = 76;
constexpr int Radius = Height / 2;
constexpr int Border = 5;
constexpr int Gap = 2;
constexpr int Inset = Border + Gap;
constexpr int CavityX = X + Inset;
constexpr int CavityY = Y + Inset;
constexpr int CavityWidth = Width - 2 * Inset;
constexpr int CavityHeight = Height - 2 * Inset;
constexpr int CavityRadius = Radius - Inset;
static_assert(CavityRadius == CavityHeight / 2, "Capsules must share one center");
}  // namespace BatteryGeometry


void selectTft(bool selected) {
  if (Config::Pins::TftCs >= 0) {
    digitalWrite(Config::Pins::TftCs, selected ? LOW : HIGH);
  }
}

struct Glyph {
  char character;
  uint8_t rows[7];
};

constexpr Glyph kFont[] = {
    {' ', {0, 0, 0, 0, 0, 0, 0}},
    {'-', {0, 0, 0, 31, 0, 0, 0}},
    {'%', {17, 2, 4, 8, 16, 17, 0}},
    {'0', {14, 17, 19, 21, 25, 17, 14}},
    {'1', {4, 12, 4, 4, 4, 4, 14}},
    {'2', {14, 17, 1, 2, 4, 8, 31}},
    {'3', {30, 1, 1, 14, 1, 1, 30}},
    {'4', {2, 6, 10, 18, 31, 2, 2}},
    {'5', {31, 16, 16, 30, 1, 1, 30}},
    {'6', {14, 16, 16, 30, 17, 17, 14}},
    {'7', {31, 1, 2, 4, 8, 8, 8}},
    {'8', {14, 17, 17, 14, 17, 17, 14}},
    {'9', {14, 17, 17, 15, 1, 1, 14}},
    {'E', {31, 16, 16, 30, 16, 16, 31}},
    {'r', {0, 0, 22, 25, 16, 16, 16}},
    {'m', {0, 0, 26, 21, 21, 17, 17}},
    {'V', {17, 17, 17, 17, 10, 10, 4}},
};

const uint8_t *glyphRows(char character) {
  for (const Glyph &glyph : kFont) {
    if (glyph.character == character) return glyph.rows;
  }
  return kFont[0].rows;
}

struct TextBounds {
  int left = 0;
  int top = 0;
  int right = 0;
  int bottom = 0;
  bool empty = true;
};

TextBounds gfxTextBounds(const char *text, const GFXfont *font, uint8_t scale) {
  TextBounds bounds;
  int cursor = 0;
  for (const char *p = text; *p != '\0'; ++p) {
    const uint8_t ch = static_cast<uint8_t>(*p);
    if (ch < font->first || ch > font->last) continue;
    const GFXglyph &g = font->glyph[ch - font->first];
    if (g.width > 0 && g.height > 0) {
      const int x0 = cursor + g.xOffset * scale / 100;
      const int y0 = g.yOffset * scale / 100;
      const int x1 = x0 + (g.width * scale + 99) / 100;
      const int y1 = y0 + (g.height * scale + 99) / 100;
      if (bounds.empty || x0 < bounds.left) bounds.left = x0;
      if (bounds.empty || y0 < bounds.top) bounds.top = y0;
      if (bounds.empty || x1 > bounds.right) bounds.right = x1;
      if (bounds.empty || y1 > bounds.bottom) bounds.bottom = y1;
      bounds.empty = false;
    }
    cursor += (g.xAdvance * scale + 50) / 100 + 1;
  }
  return bounds;
}

int gfxTextWidth(const char *text, const GFXfont *font) {
  int width = 0;
  for (const char *p = text; *p != '\0'; ++p) {
    const uint8_t ch = static_cast<uint8_t>(*p);
    if (ch >= font->first && ch <= font->last) width += font->glyph[ch - font->first].xAdvance + 1;
  }
  return width;
}

// Pixels outside the rounded contour retain the enclosing panel color.
int roundedInset(int row, int width, int height, int radius) {
  if (radius > width / 2) radius = width / 2;
  if (radius > height / 2) radius = height / 2;
  if (radius <= 0) return 0;
  const int edge = row < height / 2 ? row : height - 1 - row;
  if (edge >= radius) return 0;
  const float dy = static_cast<float>(radius - edge) - 0.5f;
  return radius - static_cast<int>(sqrtf(static_cast<float>(radius * radius) - dy * dy));
}

}  // namespace

void TftDisplay::command(uint8_t value) {
  chipSelect(true);
  digitalWrite(Config::Pins::TftDc, LOW);
  spi.transfer(value);
  chipSelect(false);
}

void TftDisplay::data(const uint8_t *bytes, size_t length) {
  chipSelect(true);
  digitalWrite(Config::Pins::TftDc, HIGH);
  for (size_t i = 0; i < length; ++i) spi.transfer(bytes[i]);
  chipSelect(false);
}

void TftDisplay::chipSelect(bool selected) {
  selectTft(selected);
}

void TftDisplay::setWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1) {
  const uint8_t columns[] = {static_cast<uint8_t>(x0 >> 8), static_cast<uint8_t>(x0),
                             static_cast<uint8_t>(x1 >> 8), static_cast<uint8_t>(x1)};
  const uint8_t rows[] = {static_cast<uint8_t>(y0 >> 8), static_cast<uint8_t>(y0),
                          static_cast<uint8_t>(y1 >> 8), static_cast<uint8_t>(y1)};
  command(0x2A);
  data(columns, sizeof(columns));
  command(0x2B);
  data(rows, sizeof(rows));
  command(0x2C);
}

void TftDisplay::fillRect(int x, int y, int width, int height, uint16_t color) {
  if (width <= 0 || height <= 0) return;
  const int x1 = x + width - 1;
  const int y1 = y + height - 1;
  if (x < 0 || y < 0 || x1 >= Config::Display::Width || y1 >= Config::Display::Height) return;
  if (region.active) {
    const int left = x > region.x ? x : region.x;
    const int top = y > region.y ? y : region.y;
    const int right = x1 < region.x + region.width - 1 ? x1 : region.x + region.width - 1;
    const int bottom = y1 < region.y + region.height - 1 ? y1 : region.y + region.height - 1;
    for (int row = top; row <= bottom; ++row) {
      for (int col = left; col <= right; ++col) {
        const size_t offset = (static_cast<size_t>(row - region.y) * region.width +
                              col - region.x) * 2U;
        regionPixels[offset] = static_cast<uint8_t>(color >> 8);
        regionPixels[offset + 1U] = static_cast<uint8_t>(color);
      }
    }
    return;
  }
  setWindow(static_cast<uint16_t>(x), static_cast<uint16_t>(y),
            static_cast<uint16_t>(x1), static_cast<uint16_t>(y1));
  chipSelect(true);
  digitalWrite(Config::Pins::TftDc, HIGH);
  const uint8_t pixelBytes[] = {static_cast<uint8_t>(color >> 8),
                                static_cast<uint8_t>(color)};
  spi.writePattern(pixelBytes, sizeof(pixelBytes), static_cast<uint32_t>(width * height));
  chipSelect(false);
}

void TftDisplay::beginRegion(int x, int y, int width, int height) {
  assert(!region.active && width > 0 && height > 0);
  assert(static_cast<size_t>(width) * height * 2U <= sizeof(regionPixels));
  region = {x, y, width, height, true};
  fillRect(x, y, width, height, Config::Display::Background);
}

void TftDisplay::endRegion() {
  assert(region.active);
  region.active = false;
  setWindow(region.x, region.y, region.x + region.width - 1, region.y + region.height - 1);
  chipSelect(true);
  digitalWrite(Config::Pins::TftDc, HIGH);
  spi.writeBytes(regionPixels, static_cast<uint32_t>(region.width * region.height * 2));
  chipSelect(false);
}

void TftDisplay::clearGutters() {
  // Startup only: clear areas outside the five cards.
  // Live card contents are never erased as an intermediate frame.
  fillRect(0, 0, 240, 8, Config::Display::Background);
  fillRect(0, 8, 5, 222, Config::Display::Background);
  fillRect(235, 8, 5, 222, Config::Display::Background);
  fillRect(5, 84, 230, 8, Config::Display::Background);
  fillRect(0, 230, 240, 10, Config::Display::Background);
  fillRect(155, 8, 2, 76, Config::Display::Background);
  fillRect(131, 92, 8, 138, Config::Display::Background);
  fillRect(139, 157, 96, 8, Config::Display::Background);
}

void TftDisplay::drawRect(int x, int y, int width, int height, uint16_t color) {
  fillRect(x, y, width, 2, color);
  fillRect(x, y + height - 2, width, 2, color);
  fillRect(x, y, 2, height, color);
  fillRect(x + width - 2, y, 2, height, color);
}

void TftDisplay::fillRoundRect(int x, int y, int width, int height, int radius,
                               uint16_t color) {
  if (width <= 0 || height <= 0) return;
  if (radius < 0) radius = 0;
  if (radius > width / 2) radius = width / 2;
  if (radius > height / 2) radius = height / 2;
  if (radius == 0) {
    fillRect(x, y, width, height, color);
    return;
  }
  // Full-width middle band, then the rounded top and bottom rows.
  fillRect(x, y + radius, width, height - 2 * radius, color);
  for (int row = 0; row < radius; ++row) {
    const int inset = roundedInset(row, width, height, radius);
    fillRect(x + inset, y + row, width - 2 * inset, 1, color);
    fillRect(x + inset, y + height - 1 - row, width - 2 * inset, 1, color);
  }
}

void TftDisplay::drawGfxText(const char *text, int x, int baseline,
                             const void *fontPointer, uint16_t color,
                             uint16_t background, uint8_t scalePercent) {
  if (text == nullptr || fontPointer == nullptr) return;
  const GFXfont *font = static_cast<const GFXfont *>(fontPointer);
  const uint8_t first = pgm_read_byte(&font->first);
  const uint8_t last = pgm_read_byte(&font->last);
  const GFXglyph *glyphs = reinterpret_cast<const GFXglyph *>(pgm_read_ptr(&font->glyph));
  const uint8_t *bitmap = reinterpret_cast<const uint8_t *>(pgm_read_ptr(&font->bitmap));

  for (const char *p = text; *p != '\0'; ++p) {
    const uint8_t character = static_cast<uint8_t>(*p);
    if (character < first || character > last) continue;
    const GFXglyph *source = glyphs + character - first;
    const uint16_t bitmapOffset = pgm_read_word(&source->bitmapOffset);
    const uint8_t glyphWidth = pgm_read_byte(&source->width);
    const uint8_t glyphHeight = pgm_read_byte(&source->height);
    const uint8_t advance = pgm_read_byte(&source->xAdvance);
    const int8_t xOffset = static_cast<int8_t>(pgm_read_byte(&source->xOffset));
    const int8_t yOffset = static_cast<int8_t>(pgm_read_byte(&source->yOffset));
    const uint16_t scaledWidth = static_cast<uint16_t>(
        (static_cast<uint16_t>(glyphWidth) * scalePercent + 99U) / 100U);
    const uint16_t scaledHeight = static_cast<uint16_t>(
        (static_cast<uint16_t>(glyphHeight) * scalePercent + 99U) / 100U);
    const int glyphX = x + static_cast<int>(xOffset * scalePercent / 100);
    const int glyphY = baseline + static_cast<int>(yOffset * scalePercent / 100);
    if (glyphWidth != 0U && glyphHeight != 0U && scalePercent != 0U &&
        glyphX >= 0 && glyphY >= 0 && glyphX + scaledWidth <= Config::Display::Width &&
        glyphY + scaledHeight <= Config::Display::Height) {
      assert(region.active);  // Rasterize straight into the shared card buffer.
      fillRect(glyphX, glyphY, scaledWidth, scaledHeight, background);
      uint32_t bitIndex = static_cast<uint32_t>(bitmapOffset) * 8U;
      for (uint8_t row = 0; row < glyphHeight; ++row) {
        for (uint8_t column = 0; column < glyphWidth; ++column, ++bitIndex) {
          const uint8_t packed = pgm_read_byte(bitmap + bitIndex / 8U);
          if ((packed & (0x80U >> (bitIndex & 7U))) == 0U) continue;
          const int x0 = column * scalePercent / 100U;
          const int x1 = (static_cast<unsigned>(column + 1U) * scalePercent + 99U) / 100U;
          const int y0 = row * scalePercent / 100U;
          const int y1 = (static_cast<unsigned>(row + 1U) * scalePercent + 99U) / 100U;
          fillRect(glyphX + x0, glyphY + y0, x1 - x0, y1 - y0, color);
        }
      }
    }
    x += static_cast<int>((static_cast<uint16_t>(advance) * scalePercent + 50U) / 100U) + 1;
  }
}

void TftDisplay::drawRoundRect(int x, int y, int width, int height, int radius,
                               int thickness, uint16_t color) {
  fillRoundRect(x, y, width, height, radius, color);
  const int innerWidth = width - 2 * thickness;
  const int innerHeight = height - 2 * thickness;
  if (innerWidth <= 0 || innerHeight <= 0) return;
  const int innerRadius = radius > thickness ? radius - thickness : 0;
  fillRoundRect(x + thickness, y + thickness, innerWidth, innerHeight, innerRadius,
                Config::Display::Panel);
}

void TftDisplay::drawGlyph(char character, int x, int y, uint8_t scale, uint16_t color) {
  const uint8_t *rows = glyphRows(character);
  for (int row = 0; row < 7; ++row) {
    int column = 0;
    while (column < 5) {
      while (column < 5 && (rows[row] & (1U << (4 - column))) == 0U) ++column;
      const int start = column;
      while (column < 5 && (rows[row] & (1U << (4 - column))) != 0U) ++column;
      if (column > start) {
        fillRect(x + start * scale, y + row * scale,
                 (column - start) * scale, scale, color);
      }
    }
  }
}

void TftDisplay::drawText(const char *text, int x, int y, uint8_t scale, uint16_t color) {
  for (const char *p = text; p != nullptr && *p != '\0'; ++p) {
    drawGlyph(*p, x, y, scale, color);
    x += 6 * scale;
  }
}

void TftDisplay::drawFittedText(const char *text, int left, int top, int width,
                                 int height, const void *fontPointer, uint16_t color,
                                 uint8_t maximumScale) {
  const GFXfont *font = static_cast<const GFXfont *>(fontPointer);
  TextBounds bounds;
  uint8_t scale = maximumScale;
  for (; scale > 0U; --scale) {
    bounds = gfxTextBounds(text, font, scale);
    if (!bounds.empty && bounds.right - bounds.left <= width &&
        bounds.bottom - bounds.top <= height) break;
  }
  if (scale == 0U) return;
  drawGfxText(text, left + (width - (bounds.right - bounds.left)) / 2 - bounds.left,
              top + (height - (bounds.bottom - bounds.top)) / 2 - bounds.top,
              font, color, Config::Display::Panel, scale);
}

void TftDisplay::drawLargeDelta(const char *text, uint16_t color) {
  drawFittedText(text, 13, 105, 110, 112, &FreeSansBold24pt7b, color, 145U);
}

void TftDisplay::drawSegmentNumber(const char *text, int x, int y, int digitWidth,
                                   int height, int thickness, int gap,
                                   uint16_t color) {
  constexpr uint8_t kSegments[] = {
      0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
  for (const char *p = text; *p != '\0'; ++p, x += digitWidth + gap) {
    const char character = *p;
    if (character == '-') {
      fillRect(x + thickness, y + height / 2 - thickness / 2,
               digitWidth - 2 * thickness, thickness, color);
      continue;
    }
    if (character < '0' || character > '9') continue;
    const uint8_t mask = kSegments[character - '0'];
    const int mid = y + height / 2;
    const int halfVertical = height / 2 - thickness;
    if (mask & 0x01U) fillRect(x + thickness, y, digitWidth - 2 * thickness, thickness, color);
    if (mask & 0x02U) fillRect(x + digitWidth - thickness, y + thickness, thickness, halfVertical, color);
    if (mask & 0x04U) fillRect(x + digitWidth - thickness, mid, thickness, halfVertical, color);
    if (mask & 0x08U) fillRect(x + thickness, y + height - thickness,
                               digitWidth - 2 * thickness, thickness, color);
    if (mask & 0x10U) fillRect(x, mid, thickness, halfVertical, color);
    if (mask & 0x20U) fillRect(x, y + thickness, thickness, halfVertical, color);
    if (mask & 0x40U) fillRect(x + thickness, mid - thickness / 2,
                               digitWidth - 2 * thickness, thickness, color);
  }
}

bool TftDisplay::begin() {
  if (initialized_) return true;
  pinMode(Config::Pins::TftBacklight, OUTPUT);
  digitalWrite(Config::Pins::TftBacklight, HIGH);
  if (Config::Pins::TftCs >= 0) pinMode(Config::Pins::TftCs, OUTPUT);
  pinMode(Config::Pins::TftDc, OUTPUT);
  pinMode(Config::Pins::TftReset, OUTPUT);
  chipSelect(false);
  digitalWrite(Config::Pins::TftDc, HIGH);
  digitalWrite(Config::Pins::TftReset, HIGH);
  spi.begin(Config::Pins::TftSck, -1, Config::Pins::TftMosi, -1);
  spi.beginTransaction(SPISettings(Config::Display::SpiFrequencyHz, MSBFIRST, SPI_MODE3));
  // Use the reset and command delays from the successfully tested example.
  digitalWrite(Config::Pins::TftReset, HIGH);
  delay(50);
  digitalWrite(Config::Pins::TftReset, LOW);
  delay(50);
  digitalWrite(Config::Pins::TftReset, HIGH);
  delay(50);
  // The SPI peripheral owns SCK, including its Mode 3 idle-high level.
  command(0x01);
  delay(150);
  command(0x11);
  delay(500);
  const uint8_t colorMode = 0x55;
  command(0x3A); data(&colorMode, 1);
  delay(10);
  const uint8_t madctl = 0x00;
  command(0x36); data(&madctl, 1);
  const uint8_t range[] = {0x00, 0x00, 0x00, 0xEF};
  command(0x2A); data(range, sizeof(range));
  command(0x2B); data(range, sizeof(range));
  if (Config::Display::InvertColors) command(0x21);
  delay(10);
  command(0x13);
  delay(10);
  command(0x29);
  delay(500);
  command(0x36); data(&madctl, 1);  // Vendor init() ends with setRotation(2).
  initialized_ = true;
  clearGutters();
  drawStaticUi("--", "---");
  drawBattery(0.0f, true);
  spi.endTransaction();
  hasFrame_ = true;
  lastWasDash_ = true;
  lastFrameAt_ = millis();
  return true;
}

void TftDisplay::drawStaticUi(const char *percentText, const char *deltaText) {
  const uint16_t border = Config::Display::PanelEdge;
  drawBattery(0.0f, true);
  beginRegion(157, 8, 78, 76);
  drawRoundRect(157, 8, 78, 76, 15, 4, border);
  drawGfxText(percentText, 170, 57, &FreeSansBold18pt7b,
              Config::Display::Muted, Config::Display::Panel);
  drawGfxText("%", 207, 69, &FreeSansBold9pt7b,
              Config::Display::Muted, Config::Display::Panel);
  endRegion();

  beginRegion(5, 92, 126, 138);
  drawRoundRect(5, 92, 126, 138, 17, 4, border);
  drawLargeDelta(deltaText, strcmp(deltaText, "---") == 0 ? Config::Display::Muted
                                                            : deltaColor(0));
  endRegion();

  beginRegion(139, 92, 96, 65);
  drawRoundRect(139, 92, 96, 65, 14, 4, border);
  drawGfxText("----", 153, 138, &FreeSansBold12pt7b, Config::Display::Muted,
              Config::Display::Panel);
  endRegion();

  beginRegion(139, 165, 96, 65);
  drawRoundRect(139, 165, 96, 65, 14, 4, border);
  drawRoundRect(145, 181, 11, 29, 5, 2, Config::Display::ThermometerCyan);
  fillRoundRect(148, 184, 5, 17, 2, Config::Display::Panel);
  fillRoundRect(143, 198, 15, 15, 7, Config::Display::ThermometerCyan);
  fillRoundRect(147, 202, 7, 7, 3, Config::Display::Panel);
  fillRoundRect(149, 192, 3, 13, 1, Config::Display::ThermometerCyan);
  drawGfxText("--", 164, 210, &FreeSansBold18pt7b, Config::Display::Muted,
              Config::Display::Panel);
  drawGfxText("C", 207, 205, &FreeSansBold12pt7b, Config::Display::Muted,
              Config::Display::Panel);
  endRegion();
}

void TftDisplay::drawPercent(float percent, bool blinkVisible) {
  char digits[5] = {};
  const unsigned value = static_cast<unsigned>(percent + 0.5f);
  uint16_t color = DisplayLogic::batteryColor(percent);
  const bool blink = DisplayLogic::lowBatteryBlink(percent);
  if (blink && !blinkVisible) {
    color = DisplayLogic::blendRgb565(color, Config::Display::Background, 0.62f);
  }
  if (percentDrawn_ && lastPercentLabel_ == static_cast<int>(value) &&
      lastPercentColor_ == color && lastPercentBlinkVisible_ == blinkVisible) return;
  snprintf(digits, sizeof(digits), "%u", value);
  beginRegion(157, 8, 78, 76);
  drawRoundRect(157, 8, 78, 76, 15, 4, Config::Display::PanelEdge);
  const GFXfont *font = value >= 100U ? &FreeSansBold12pt7b : &FreeSansBold18pt7b;
  const int digitWidth = gfxTextWidth(digits, font);
  const int percentWidth = gfxTextWidth("%", &FreeSansBold9pt7b);
  const int totalWidth = digitWidth + percentWidth;
  const int start = 196 - totalWidth / 2;
  const int baseline = value >= 100U ? 54 : 59;
  drawGfxText(digits, start, baseline, font, color, Config::Display::Panel);
  drawGfxText("%", start + digitWidth, baseline + 11, &FreeSansBold9pt7b,
              color, Config::Display::Panel);
  endRegion();
  lastPercentLabel_ = static_cast<int>(value);
  lastPercentColor_ = color;
  lastPercentBlinkVisible_ = blinkVisible;
  percentDrawn_ = true;
}

void TftDisplay::drawDelta(uint16_t deltaMillivolts) {
  if (deltaDrawn_ && lastDelta_ == deltaMillivolts) return;
  char deltaText[5] = {};
  if (deltaMillivolts > 999U) snprintf(deltaText, sizeof(deltaText), "Err");
  else snprintf(deltaText, sizeof(deltaText), "%03u", static_cast<unsigned>(deltaMillivolts));
  beginRegion(5, 92, 126, 138);
  drawRoundRect(5, 92, 126, 138, 17, 4, Config::Display::PanelEdge);
  drawLargeDelta(deltaText, deltaMillivolts > 999U ? Config::Display::Red
                                                   : deltaColor(deltaMillivolts));
  endRegion();
  lastDelta_ = deltaMillivolts;
  deltaDrawn_ = true;
}

void TftDisplay::drawPower(int32_t powerWatts) {
  if (powerDrawn_ && lastPower_ == powerWatts) return;
  char text[12] = {};
  const uint32_t magnitude = powerWatts < 0
                                 ? static_cast<uint32_t>(-(static_cast<int64_t>(powerWatts)))
                                 : static_cast<uint32_t>(powerWatts);
  if (magnitude > 9999U) snprintf(text, sizeof(text), "Err");
  else snprintf(text, sizeof(text), "%ld", static_cast<long>(powerWatts));
  beginRegion(139, 92, 96, 65);
  drawRoundRect(139, 92, 96, 65, 14, 4, Config::Display::PanelEdge);
  // Fit the complete signed string, including the minus sign for regen/braking.
  // Four positive digits and negative four-digit values stay inside the card.
  drawFittedText(text, 147, 101, 80, 47, &FreeSansBold24pt7b,
                  magnitude > 9999U ? Config::Display::Red : powerColor(magnitude), 145U);
  endRegion();
  lastPower_ = powerWatts;
  powerDrawn_ = true;
}

uint16_t TftDisplay::deltaColor(uint16_t deltaMillivolts) const {
  if (deltaMillivolts <= 20U) return Config::Display::Green;
  if (deltaMillivolts <= 30U) return Config::Display::Yellow;
  if (deltaMillivolts <= 50U) return Config::Display::Orange;
  return Config::Display::Red;
}

uint16_t TftDisplay::temperatureColor(int16_t temperatureC) const {
  if (temperatureC <= 10) return Config::Display::Blue;
  if (temperatureC <= 30) return Config::Display::Green;
  if (temperatureC <= 50) return Config::Display::Orange;
  return Config::Display::Red;
}

uint16_t TftDisplay::powerColor(uint32_t powerMagnitudeWatts) const {
  if (powerMagnitudeWatts <= 400U) return Config::Display::Green;
  if (powerMagnitudeWatts <= 1500U) return Config::Display::Yellow;
  if (powerMagnitudeWatts <= 2000U) return Config::Display::Orange;
  return Config::Display::Red;
}

void TftDisplay::drawTemperature(int16_t temperatureC) {
  if (temperatureDrawn_ && lastTemperature_ == temperatureC) return;
  char text[8] = {};
  snprintf(text, sizeof(text), "%d", static_cast<int>(temperatureC));
  beginRegion(139, 165, 96, 65);
  drawRoundRect(139, 165, 96, 65, 14, 4, Config::Display::PanelEdge);
  const int digitsWidth = gfxTextWidth(text, &FreeSansBold18pt7b);
  const int cWidth = gfxTextWidth("C", &FreeSansBold12pt7b);
  const int totalWidth = digitsWidth + 8 + cWidth;
  const int start = 163 + (68 - totalWidth) / 2;
  const uint16_t color = temperatureColor(temperatureC);
  drawRoundRect(145, 181, 11, 29, 5, 2, Config::Display::ThermometerCyan);
  fillRoundRect(148, 184, 5, 17, 2, Config::Display::Panel);
  fillRoundRect(143, 198, 15, 15, 7, Config::Display::ThermometerCyan);
  fillRoundRect(147, 202, 7, 7, 3, Config::Display::Panel);
  fillRoundRect(149, 192, 3, 13, 1, Config::Display::ThermometerCyan);
  drawGfxText(text, start, 213, &FreeSansBold18pt7b, color, Config::Display::Panel);
  fillRoundRect(start + digitsWidth + 2, 190, 5, 5, 2, color);
  drawGfxText("C", start + digitsWidth + 9, 213, &FreeSansBold12pt7b,
              color, Config::Display::Panel);
  endRegion();
  lastTemperature_ = temperatureC;
  temperatureDrawn_ = true;
}

void TftDisplay::drawBattery(float percent, bool blinkVisible) {
  constexpr int x = BatteryGeometry::CavityX;
  constexpr int y = BatteryGeometry::CavityY;
  constexpr int width = BatteryGeometry::CavityWidth;
  constexpr int height = BatteryGeometry::CavityHeight;
  constexpr int radius = BatteryGeometry::CavityRadius;
  const int filledWidth = static_cast<int>(DisplayLogic::clampPercent(percent) * width / 100.0f + 0.5f);
  uint16_t color = DisplayLogic::batteryColor(percent);
  if (DisplayLogic::lowBatteryBlink(percent) && !blinkVisible) {
    color = DisplayLogic::blendRgb565(color, Config::Display::Background, 0.62f);
  }
  if (lastLiquidWidth_ == filledWidth && lastLiquidColor_ == color &&
      lastLiquidVisible_ == blinkVisible) return;

  beginRegion(5, 8, 150, 76);
  fillRoundRect(147, 31, 8, 30, 4, Config::Display::Green);
  drawRoundRect(BatteryGeometry::X, BatteryGeometry::Y,
                BatteryGeometry::Width, BatteryGeometry::Height,
                BatteryGeometry::Radius, BatteryGeometry::Border, Config::Display::Green);

  // Send only pixels inside the cavity's rounded contour. Its bounding box
  // overlaps the shell's corners, which must never be cleared or overwritten.
  const int fillRadius = filledWidth / 2 < radius ? filledWidth / 2 : radius;
  for (int row = 0; row < height; ++row) {
    const int inset = roundedInset(row, width, height, radius);
    const int liquidInset = roundedInset(row, filledWidth, height, fillRadius);
    const int rowWidth = width - 2 * inset;
    fillRect(x + inset, y + row, rowWidth, 1, Config::Display::DarkCell);
    const int left = liquidInset > inset ? liquidInset : inset;
    const int right = filledWidth - liquidInset < width - inset
                        ? filledWidth - liquidInset : width - inset;
    if (right > left) fillRect(x + left, y + row, right - left, 1, color);
  }
  endRegion();
  lastLiquidWidth_ = filledWidth;
  lastLiquidColor_ = color;
  lastLiquidVisible_ = blinkVisible;
}

bool TftDisplay::readings(float percent, uint16_t deltaMillivolts, int16_t mosTemperatureC,
                          int32_t powerWatts, uint32_t nowMs) {
  if (!initialized_) return false;
  percent = DisplayLogic::clampPercent(percent);
  if (!hasTarget_) {
    targetPercent_ = transitionFrom_ = displayPercent_ = percent;
    transitionStartedAt_ = nowMs;
    hasTarget_ = true;
  } else if (percent != targetPercent_) {
    transitionFrom_ = displayPercent_;
    targetPercent_ = percent;
    transitionStartedAt_ = nowMs;
  }

  constexpr uint32_t kTransitionDurationMs = 500U;
  const float progress = static_cast<float>(nowMs - transitionStartedAt_) /
                         static_cast<float>(kTransitionDurationMs);
  displayPercent_ = DisplayLogic::smoothStep(transitionFrom_, targetPercent_, progress);

  const bool blink = DisplayLogic::lowBatteryBlink(displayPercent_);
  if (blink) {
    if (!lowBlinkActive_) {
      lowBlinkActive_ = true;
      lowBlinkVisible_ = true;
      lowBlinkToggledAt_ = nowMs;
    } else {
      const uint32_t intervals = static_cast<uint32_t>(nowMs - lowBlinkToggledAt_) / 600U;
      if ((intervals & 1U) != 0U) lowBlinkVisible_ = !lowBlinkVisible_;
      lowBlinkToggledAt_ += intervals * 600U;
    }
  } else {
    lowBlinkActive_ = false;
    lowBlinkVisible_ = true;
  }
  if (static_cast<uint32_t>(nowMs - lastFrameAt_) < Config::Display::FrameIntervalMs) return true;
  const bool batteryChanged = !hasFrame_ || lastWasDash_ ||
      (displayPercent_ != lastDrawnBatteryPercent_) ||
      (blink && lowBlinkVisible_ != lastBlinkVisible_);
  const bool readingsChanged = !deltaDrawn_ || !temperatureDrawn_ || !powerDrawn_ ||
      lastDelta_ != deltaMillivolts || lastTemperature_ != mosTemperatureC ||
      lastPower_ != powerWatts;
  if (!batteryChanged && !readingsChanged) return true;
  spi.beginTransaction(SPISettings(Config::Display::SpiFrequencyHz, MSBFIRST, SPI_MODE3));
  drawPercent(displayPercent_, lowBlinkVisible_);
  if (batteryChanged) drawBattery(displayPercent_, lowBlinkVisible_);
  drawDelta(deltaMillivolts);
  drawTemperature(mosTemperatureC);
  drawPower(powerWatts);
  spi.endTransaction();
  lastDrawnBatteryPercent_ = displayPercent_;
  lastBlinkVisible_ = lowBlinkVisible_;
  lastFrameAt_ = nowMs;
  hasFrame_ = true;
  lastWasDash_ = false;
  return true;
}

bool TftDisplay::dashes() {
  if (!initialized_) return false;
  if (hasFrame_ && lastWasDash_) return true;
  lowBlinkActive_ = false;
  lowBlinkVisible_ = true;
  hasTarget_ = false;
  lastPercentLabel_ = -1;
  percentDrawn_ = false;
  lastLiquidWidth_ = -1;
  deltaDrawn_ = false;
  temperatureDrawn_ = false;
  powerDrawn_ = false;
  spi.beginTransaction(SPISettings(Config::Display::SpiFrequencyHz, MSBFIRST, SPI_MODE3));
  drawStaticUi("--", "---");
  drawBattery(0.0f, true);
  spi.endTransaction();
  lastDrawnBatteryPercent_ = 0.0f;
  lastDelta_ = 0xffffU;
  lastTemperature_ = 0x7fff;
  lastPower_ = INT32_MIN;
  deltaDrawn_ = false;
  hasFrame_ = true;
  lastWasDash_ = true;
  lastFrameAt_ = millis();
  return true;
}
