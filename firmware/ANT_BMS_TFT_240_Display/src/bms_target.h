#pragma once

#include <string>

namespace BmsTarget {

inline char asciiLower(char value) {
  return value >= 'A' && value <= 'Z' ? static_cast<char>(value - 'A' + 'a') : value;
}

inline bool isMacAddress(const std::string &address) {
  if (address.size() != 17) return false;
  for (size_t i = 0; i < 17; ++i) {
    if (i % 3 == 2) {
      if (address[i] != ':') return false;
    } else {
      const char value = asciiLower(address[i]);
      if (!((value >= '0' && value <= '9') ||
            (value >= 'a' && value <= 'f'))) return false;
    }
  }
  return true;
}

inline bool macEqual(const std::string &left, const std::string &right) {
  if (!isMacAddress(left) || !isMacAddress(right)) return false;
  for (size_t i = 0; i < 17; ++i) {
    if (asciiLower(left[i]) != asciiLower(right[i])) return false;
  }
  return true;
}

inline bool isAntName(const std::string &name) {
  if (name.empty()) return false;
  const std::string keyword = "ant@";
  for (size_t start = 0; start + keyword.size() <= name.size(); ++start) {
    bool equal = true;
    for (size_t i = 0; i < keyword.size(); ++i) {
      if (asciiLower(name[start + i]) != keyword[i]) { equal = false; break; }
    }
    if (equal) return true;
  }
  return name.size() >= 3 && asciiLower(name[0]) == 'a' &&
         asciiLower(name[1]) == 'n' && asciiLower(name[2]) == 't';
}

inline bool matches(const std::string &advertisedName, const std::string &address,
                    const std::string &targetMac) {
  // A configured MAC pins one device. Otherwise follow the original ANT name
  // classifier: ANT@ anywhere, or ANT as the first three characters.
  if (!targetMac.empty()) return macEqual(address, targetMac);
  return isAntName(advertisedName);
}

}  // namespace BmsTarget
