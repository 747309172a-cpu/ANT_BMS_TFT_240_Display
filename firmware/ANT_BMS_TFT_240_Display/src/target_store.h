#pragma once

#include <stdint.h>

namespace TargetStore {

struct Target {
  char address[18] = {};
  char name[48] = {};
  uint8_t addressType = 0;
};

bool load(Target &target);
bool save(const Target &target);

}  // namespace TargetStore
