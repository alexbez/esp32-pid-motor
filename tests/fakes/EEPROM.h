#pragma once

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

class EEPROMClass {
 public:
  explicit EEPROMClass(const char* = "eeprom") {}
  bool beginOk = true;
  bool commitOk = true;
  unsigned commits = 0;
  std::vector<uint8_t> flash;
  std::vector<uint8_t> buffer;
  void (*onCommit)() = nullptr;

  bool begin(size_t size) {
    if (!beginOk) return false;
    flash.resize(size, 0xff);
    buffer = flash;
    return true;
  }
  template <typename T>
  T& get(int address, T& value) {
    assert(address >= 0 && static_cast<size_t>(address) + sizeof(T) <= buffer.size());
    std::memcpy(&value, buffer.data() + address, sizeof(T));
    return value;
  }
  template <typename T>
  const T& put(int address, const T& value) {
    assert(address >= 0 && static_cast<size_t>(address) + sizeof(T) <= buffer.size());
    std::memcpy(buffer.data() + address, &value, sizeof(T));
    return value;
  }
  bool commit() {
    if (onCommit) onCommit();
    ++commits;
    if (!commitOk) return false;
    flash = buffer;
    return true;
  }
  void erase() {
    flash.clear();
    buffer.clear();
    beginOk = commitOk = true;
    commits = 0;
    onCommit = nullptr;
  }
};
