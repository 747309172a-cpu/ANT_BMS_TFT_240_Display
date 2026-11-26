#pragma once

#include <stdint.h>
#include <string>

namespace ConfigPortal {

bool begin();
void loop();
bool isActive();
bool takeRestartRequest();
void setBleScanning(bool scanning);

void publishAntDevice(const std::string &name,
                     const std::string &address,
                     uint8_t addressType,
                     int rssi);

}  // namespace ConfigPortal
