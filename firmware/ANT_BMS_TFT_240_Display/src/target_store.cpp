#include "target_store.h"

#include <Preferences.h>
#include <stdio.h>
#include <string.h>

#include "bms_target.h"

namespace TargetStore {
namespace {

constexpr char kNamespace[] = "ant-oled";
constexpr char kAddressKey[] = "bms-mac";
constexpr char kNameKey[] = "bms-name";
constexpr char kAddressTypeKey[] = "bms-at";

}  // namespace

bool load(Target &target) {
  target = Target{};
  Preferences preferences;
  if (!preferences.begin(kNamespace, true)) return false;
  preferences.getString(kAddressKey, target.address, sizeof(target.address));
  preferences.getString(kNameKey, target.name, sizeof(target.name));
  target.addressType = preferences.getUChar(kAddressTypeKey, 0);
  preferences.end();
  if (target.address[0] != '\0' &&
      !BmsTarget::isMacAddress(target.address)) {
    target = Target{};
    return false;
  }
  return true;
}

bool save(const Target &target) {
  if (!BmsTarget::isMacAddress(target.address)) return false;
  Preferences preferences;
  if (!preferences.begin(kNamespace, false)) return false;
  const bool saved = preferences.putString(kAddressKey, target.address) > 0U &&
                     preferences.putString(kNameKey, target.name) > 0U &&
                     preferences.putUChar(kAddressTypeKey, target.addressType) > 0U;
  preferences.end();
  return saved;
}

}  // namespace TargetStore
