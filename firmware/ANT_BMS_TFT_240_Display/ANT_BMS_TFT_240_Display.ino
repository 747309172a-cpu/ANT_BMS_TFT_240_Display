#include <Arduino.h>
#include <NimBLEDevice.h>
#include <sdkconfig.h>
#include <string.h>
#include <stdio.h>

#include "src/ant_protocol.h"
#include "src/config.h"
#include "src/config_portal.h"
#include "src/bms_target.h"
#include "src/display_logic.h"
#include "src/tft_display.h"
#include "src/usb_log.h"
#include "src/target_store.h"

namespace {

TftDisplay display;
Ant::Decoder decoder;
Ant::Reading reading;
NimBLEClient *client = nullptr;
NimBLERemoteCharacteristic *dataCharacteristic = nullptr;

enum class State { Backoff, Scanning, Connecting, Online, Disconnecting };
State state = State::Backoff;
uint32_t stateAt = 0;
uint32_t connectedAt = 0;
uint32_t lastPollAt = 0;
uint32_t lastDataAt = 0;
uint32_t lastDisplayAt = 0;
bool validReading = false;
uint8_t writeFailures = 0;
volatile bool configMode = false;
bool bootButtonTiming = false;
bool configLongPressHandled = false;
uint32_t bootButtonPressedAt = 0;
uint32_t nextPortalScanAttemptAt = 0;
char targetMac[18] = {};
char targetName[48] = {};
uint8_t targetAddressType = 0;

// NimBLE callbacks only enqueue events/bytes. Parsing and SPI run in loop().
portMUX_TYPE callbackMux = portMUX_INITIALIZER_UNLOCKED;
bool acceptingTargets = false;
bool targetPending = false;
bool connectPending = false;
bool disconnectPending = false;
NimBLEAddress targetAddress;
uint8_t rxBytes[1024] = {};
size_t rxHead = 0;
size_t rxTail = 0;
size_t rxCount = 0;
bool rxOverflow = false;

class ScanCallbacks : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice *device) override {
    if (device == nullptr) return;
    const std::string address = device->getAddress().toString();
    const std::string name = device->haveName() ? device->getName() : std::string();
    if (configMode && !name.empty()) {
      ConfigPortal::publishAntDevice(name, address,
                                     device->getAddress().getType(),
                                     device->getRSSI());
    }
    if (configMode) {
      if (!BmsTarget::isAntName(name)) return;
      return;
    }
    if (!BmsTarget::matches(name, address, targetMac)) return;
    portENTER_CRITICAL(&callbackMux);
    if (acceptingTargets && !targetPending) {
      targetAddress = device->getAddress();  // Preserve public/random address type.
      targetPending = true;
      acceptingTargets = false;
    }
    portEXIT_CRITICAL(&callbackMux);
  }
} scanCallbacks;

class ClientCallbacks : public NimBLEClientCallbacks {
  void onConnect(NimBLEClient *) override {
    portENTER_CRITICAL(&callbackMux);
    connectPending = true;
    portEXIT_CRITICAL(&callbackMux);
  }
  void onDisconnect(NimBLEClient *, int) override {
    portENTER_CRITICAL(&callbackMux);
    disconnectPending = true;
    portEXIT_CRITICAL(&callbackMux);
  }
  void onConnectFail(NimBLEClient *, int) override {
    portENTER_CRITICAL(&callbackMux);
    disconnectPending = true;
    portEXIT_CRITICAL(&callbackMux);
  }
} clientCallbacks;

void notification(NimBLERemoteCharacteristic *, uint8_t *bytes, size_t length, bool) {
  portENTER_CRITICAL(&callbackMux);
  if (rxOverflow || length > sizeof(rxBytes) - rxCount) {
    rxOverflow = true;
  } else {
    for (size_t i = 0; i < length; ++i) {
      rxBytes[rxHead] = bytes[i];
      rxHead = (rxHead + 1U) % sizeof(rxBytes);
    }
    rxCount += length;
  }
  portEXIT_CRITICAL(&callbackMux);
}

void clearReading() {
  validReading = false;
  decoder.reset();
  portENTER_CRITICAL(&callbackMux);
  rxHead = rxTail = rxCount = 0;
  rxOverflow = false;
  portEXIT_CRITICAL(&callbackMux);
  display.dashes();
}

void backoff() {
  portENTER_CRITICAL(&callbackMux);
  acceptingTargets = false;
  targetPending = false;
  portEXIT_CRITICAL(&callbackMux);
  state = State::Backoff;
  stateAt = millis();
  dataCharacteristic = nullptr;
  clearReading();
}

void disconnect() {
  clearReading();
  dataCharacteristic = nullptr;
  if (client->isConnected()) {
    state = State::Disconnecting;
    stateAt = millis();
    client->disconnect();
  } else {
    backoff();
  }
}

void pollStatus() {
  const bool response = !dataCharacteristic->canWriteNoResponse();
  if (dataCharacteristic->writeValue(Ant::StatusRequest, sizeof(Ant::StatusRequest), response)) {
    writeFailures = 0;
  } else if (++writeFailures >= 3) {
    disconnect();
  }
  lastPollAt = millis();
}

void finishConnection() {
  auto *service = client->getService(Ant::ServiceUuid);
  dataCharacteristic = service == nullptr ? nullptr : service->getCharacteristic(Ant::DataUuid);
  if (dataCharacteristic == nullptr ||
      !(dataCharacteristic->canWrite() || dataCharacteristic->canWriteNoResponse()) ||
      !(dataCharacteristic->canNotify() || dataCharacteristic->canIndicate())) {
    UsbLog::println("ANT FFE0/FFE1 endpoint unavailable");
    disconnect();
    return;
  }
  if (!dataCharacteristic->subscribe(dataCharacteristic->canNotify(), notification, true)) {
    UsbLog::println("ANT subscription failed");
    disconnect();
    return;
  }
  clearReading();
  connectedAt = millis();
  lastDataAt = connectedAt;
  state = State::Online;
  writeFailures = 0;
  UsbLog::println("ANT connected; requesting status");
  pollStatus();
}

void serviceBle() {
  bool disconnected;
  bool connected;
  bool target;
  NimBLEAddress address;
  portENTER_CRITICAL(&callbackMux);
  disconnected = disconnectPending;
  connected = connectPending;
  target = targetPending;
  if (target) address = targetAddress;
  disconnectPending = connectPending = targetPending = false;
  portEXIT_CRITICAL(&callbackMux);

  if (disconnected) {
    UsbLog::println(configMode ? "BMS link closed for live configuration scan."
                              : "ANT disconnected / connect failed; retrying");
    backoff();
    if (!configMode) return;
  }

  if (configMode) {
    if (target) target = false;
    if (connected && state == State::Connecting) {
      UsbLog::println("BLE connected during portal entry; disconnecting before scan.");
      state = State::Disconnecting;
      stateAt = millis();
      client->disconnect();
      return;
    }
    if (state == State::Connecting) {
      client->cancelConnect();
      state = State::Disconnecting;
      stateAt = millis();
      return;
    }
    if (state == State::Disconnecting) {
      if (static_cast<uint32_t>(millis() - stateAt) >= 3000U) {
        if (client->isConnected()) client->disconnect();
        else state = State::Backoff;
        stateAt = millis();
      }
      return;
    }
    if (client->isConnected()) {
      state = State::Disconnecting;
      stateAt = millis();
      client->disconnect();
      return;
    }
    NimBLEScan *scan = NimBLEDevice::getScan();
    if (!scan->isScanning() &&
        (nextPortalScanAttemptAt == 0U ||
         static_cast<int32_t>(millis() - nextPortalScanAttemptAt) >= 0)) {
      scan->clearResults();
      state = State::Scanning;
      UsbLog::println("Starting continuous BLE scan alongside ant-oled Wi-Fi AP.");
      if (!scan->start(0)) {
        UsbLog::println("Continuous BLE scan restart failed; retrying.");
        nextPortalScanAttemptAt = millis() + 1000U;
      } else {
        nextPortalScanAttemptAt = 0U;
      }
    }
    return;
  }

  if (connected && state == State::Connecting) finishConnection();

  if (target && state == State::Scanning) {
    NimBLEDevice::getScan()->stop();
    UsbLog::printf("Connecting to ANT candidate %s\n", address.toString().c_str());
    state = State::Connecting;
    stateAt = millis();
    // Default ATT MTU is sufficient: the decoder assembles fragmented replies.
    if (!client->connect(address, true, true, false)) backoff();
  }

  const uint32_t now = millis();
  if (state == State::Backoff && static_cast<uint32_t>(now - stateAt) >= Config::RetryMs) {
    portENTER_CRITICAL(&callbackMux);
    acceptingTargets = true;
    portEXIT_CRITICAL(&callbackMux);
    UsbLog::printf("Scanning for ANT BMS using %s.\n",
                  targetMac[0] != '\0' ? targetMac
                                                : "original ANT name rules");
    state = State::Scanning;
    stateAt = now;
    if (!NimBLEDevice::getScan()->start(6000)) backoff();
  } else if (state == State::Scanning && !NimBLEDevice::getScan()->isScanning()) {
    portENTER_CRITICAL(&callbackMux);
    const bool pending = targetPending;
    acceptingTargets = false;
    portEXIT_CRITICAL(&callbackMux);
    if (!pending) backoff();
  } else if (state == State::Connecting && static_cast<uint32_t>(now - stateAt) > 10000U) {
    // Do not start another connection until NimBLE reports cancellation/failure.
    client->cancelConnect();
    state = State::Disconnecting;
    stateAt = now;
  } else if (state == State::Disconnecting && static_cast<uint32_t>(now - stateAt) >= 3000U) {
    if (client->isConnected()) client->disconnect();
    else backoff();
    stateAt = now;
  } else if (state == State::Online) {
    if (!client->isConnected()) {
      backoff();
    } else if (static_cast<uint32_t>(now - lastDataAt) >= Config::NoDataReconnectMs) {
      UsbLog::println("No valid ANT status for 20s; reconnecting");
      disconnect();
    } else if (static_cast<uint32_t>(now - lastPollAt) >= Config::StatusPollMs) {
      pollStatus();
    }
  }
}

void enterConfigurationMode() {
  if (configMode) return;
  configMode = true;
  portENTER_CRITICAL(&callbackMux);
  acceptingTargets = false;
  targetPending = false;
  portEXIT_CRITICAL(&callbackMux);

  NimBLEScan *scan = NimBLEDevice::getScan();
  if (scan->isScanning()) scan->stop();
  scan->setMaxResults(0);
  scan->setScanCallbacks(&scanCallbacks, true);
  scan->setInterval(180);
  scan->setWindow(80);

  UsbLog::println("BOOT held for 10 seconds; opening ant-oled configuration portal.");
  if (!ConfigPortal::begin()) {
    configMode = false;
    UsbLog::println("Configuration Wi-Fi AP failed; returning to automatic BMS scanning.");
    state = State::Backoff;
    stateAt = millis();
    return;
  }

  if (state == State::Online && client->isConnected()) {
    clearReading();
    state = State::Disconnecting;
    stateAt = millis();
    client->disconnect();
  } else if (state == State::Connecting) {
    client->cancelConnect();
    state = State::Disconnecting;
    stateAt = millis();
  }
}

void serviceBootButton() {
  const bool pressed = digitalRead(Config::BootButtonPin) == LOW;
  const uint32_t now = millis();
  if (!pressed) {
    bootButtonTiming = false;
    configLongPressHandled = false;
    return;
  }
  if (!bootButtonTiming) {
    bootButtonTiming = true;
    bootButtonPressedAt = now;
    return;
  }
  if (!configLongPressHandled &&
      static_cast<uint32_t>(now - bootButtonPressedAt) >= Config::ConfigPortalHoldMs) {
    configLongPressHandled = true;
    enterConfigurationMode();
  }
}

void serviceReadings() {
  uint8_t chunk[128];
  size_t count = 0;
  bool overflow;
  portENTER_CRITICAL(&callbackMux);
  overflow = rxOverflow;
  if (overflow) {
    rxHead = rxTail = rxCount = 0;
    rxOverflow = false;
  } else {
    while (count < sizeof(chunk) && rxCount > 0) {
      chunk[count++] = rxBytes[rxTail];
      rxTail = (rxTail + 1U) % sizeof(rxBytes);
      --rxCount;
    }
  }
  portEXIT_CRITICAL(&callbackMux);
  if (overflow) {
    UsbLog::println("BLE receive overflow; discarding partial frame");
    clearReading();
    return;
  }
  if (state != State::Online) return;
  const uint32_t now = millis();
  for (size_t i = 0; i < count; ++i) {
    Ant::Reading next;
    if (decoder.push(chunk[i], now, next)) {
      reading = next;
      validReading = true;
      lastDataAt = now;
      UsbLog::printf("Pack=%u.%02uV percent=%u delta=%umV mos=%dC power=%ldW\n",
                    reading.packCentivolts / 100, reading.packCentivolts % 100,
                    DisplayLogic::percentage(reading.packCentivolts,
                                             Config::EmptyCentivolts, Config::FullCentivolts),
                    reading.deltaMillivolts,
                    static_cast<int>(reading.mosTemperatureC),
                    static_cast<long>(reading.powerWatts));
    }
  }
}

void serviceDisplay() {
  const uint32_t now = millis();
  const bool fresh = state == State::Online && client->isConnected() && validReading &&
                     static_cast<uint32_t>(now - lastDataAt) < Config::DataStaleMs;
  if (static_cast<uint32_t>(now - lastDisplayAt) < Config::Display::FrameIntervalMs) return;
  lastDisplayAt = now;
  if (!fresh) display.dashes();
  else display.readings(DisplayLogic::percentageFloat(reading.packCentivolts,
                                                     Config::EmptyCentivolts, Config::FullCentivolts),
                        reading.deltaMillivolts,
                        reading.mosTemperatureC,
                        reading.powerWatts,
                        now);
}

}  // namespace

void setup() {
  Serial.begin(115200);
  Serial.setTxTimeoutMs(0);
  pinMode(Config::BootButtonPin, INPUT_PULLUP);
#if defined(CONFIG_ESP_COEX_SW_COEXIST_ENABLE) && CONFIG_ESP_COEX_SW_COEXIST_ENABLE
  UsbLog::println("ESP-IDF Wi-Fi/BLE coexistence is enabled for the live-scan configuration portal.");
#else
  UsbLog::println("WARNING: ESP-IDF Wi-Fi/BLE software coexistence is not enabled.");
#endif
  if (!display.begin()) UsbLog::println("ST7789 TFT init failed; check 3.3V, SPI wiring and controller variant.");
  UsbLog::println("ESP32-C3 ANT BMS TFT: ST7789 240x240, SCK=20 MOSI=21 DC=1 RST=2, 69V=0%, 84V=100%");

  TargetStore::Target savedTarget;
  if (TargetStore::load(savedTarget) && savedTarget.address[0] != '\0') {
    snprintf(targetMac, sizeof(targetMac), "%s", savedTarget.address);
    snprintf(targetName, sizeof(targetName), "%s", savedTarget.name);
    targetAddressType = savedTarget.addressType;
    UsbLog::printf("Saved ANT target loaded: %s (%s), address type %u.\n",
                  targetName, targetMac, static_cast<unsigned>(targetAddressType));
  } else {
    snprintf(targetMac, sizeof(targetMac), "%s", Config::TargetMac);
  }

  NimBLEDevice::init("ANT-OLED");
  auto *scan = NimBLEDevice::getScan();
  scan->setScanCallbacks(&scanCallbacks, false);
  scan->setActiveScan(true);
  scan->setInterval(100);
  scan->setWindow(60);
  // The callback copies the candidate address; completed advertisements can
  // be freed immediately instead of retaining up to 64 device objects.
  scan->setMaxResults(0);
  client = NimBLEDevice::createClient();
  if (client == nullptr) {
    UsbLog::println("Unable to create BLE client");
    while (true) delay(1000);
  }
  client->setClientCallbacks(&clientCallbacks, false);
  client->setConnectTimeout(6500);
  client->setConnectionParams(24, 48, 0, 600);
  stateAt = millis() - Config::RetryMs;
}

void loop() {
  serviceBootButton();
  ConfigPortal::loop();
  if (ConfigPortal::takeRestartRequest()) {
    UsbLog::println("Restarting after configuration portal request.");
    ESP.restart();
  }
  serviceReadings();
  serviceBle();
  ConfigPortal::setBleScanning(configMode && NimBLEDevice::getScan()->isScanning());
  serviceDisplay();
  delay(2);
}
