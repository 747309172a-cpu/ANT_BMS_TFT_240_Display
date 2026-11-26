#pragma once

#include <stdint.h>

namespace Config {

// Long-press the board's BOOT key (GPIO9, active low) to open the live BLE scan portal.
constexpr int BootButtonPin = 9;
constexpr uint32_t ConfigPortalHoldMs = 10000;
constexpr char ConfigPortalSsid[] = "ant-oled";
constexpr char ConfigPortalPassword[] = "antoled123";
constexpr char ConfigPortalAdminPassword[] = "123456";
constexpr uint32_t ScanResultsStaleMs = 15000;
constexpr uint8_t MaxVisibleBleDevices = 20;

// ESP32-C3FH4 + 1.3-inch 240x240 ST7789 SPI TFT.
namespace Pins {
constexpr int TftSck = 20;
constexpr int TftMosi = 21;
// The referenced module has no CS pin. Set to GPIO10 if your module exposes CS.
constexpr int TftCs = -1;
constexpr int TftDc = 1;
constexpr int TftReset = 2;
constexpr int TftBacklight = 0;  // BLK: high enables the backlight.
}

namespace Display {
constexpr uint16_t Width = 240;
constexpr uint16_t Height = 240;
// Hardware SPI clock for animation; keep Mode 3 in all display transactions.
constexpr uint32_t SpiFrequencyHz = 40000000;
constexpr uint32_t FrameIntervalMs = 20;  // Up to 50 animation frames per second.
constexpr bool InvertColors = true;
constexpr uint16_t Background = 0x0000;
constexpr uint16_t Panel = 0x0000;
constexpr uint16_t PanelEdge = 0x02DF;  // Electric blue module outlines.
constexpr uint16_t Text = 0xFFFF;
constexpr uint16_t Muted = 0x94B2;
constexpr uint16_t DarkCell = 0xC618;  // Light gray unfilled battery interior.
constexpr uint16_t ThermometerCyan = 0x07FF;
constexpr uint16_t Green = 0x07E0;
constexpr uint16_t Yellow = 0xFFE0;
constexpr uint16_t Orange = 0xFD20;
constexpr uint16_t Red = 0xF800;
constexpr uint16_t Blue = 0x3DFF;
constexpr uint16_t Error = 0xF986;
constexpr uint16_t DeltaColor = 0xFFFF;
}

constexpr uint16_t EmptyCentivolts = 6900;  // 69.00 V = 0%
constexpr uint16_t FullCentivolts = 8400;   // 84.00 V = 100%
static_assert(FullCentivolts > EmptyCentivolts, "Invalid voltage thresholds");

// Empty uses the original ANT@/ANT-prefix name rule; a saved MAC pins one device.
constexpr char TargetMac[] = "";  // Example: "AA:BB:CC:DD:EE:FF"
constexpr uint32_t StatusPollMs = 200;  // Request BMS status five times per second.
constexpr uint32_t DataStaleMs = 8000;
constexpr uint32_t NoDataReconnectMs = 20000;
constexpr uint32_t RetryMs = 2000;

}  // namespace Config
