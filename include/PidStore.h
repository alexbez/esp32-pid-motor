#pragma once

#include <stddef.h>
#include <stdint.h>
#include <cstring>

#include "Pid.h"

// Backend supplies the Arduino EEPROM begin/get/put/commit interface.
template <typename Backend>
class PidStore {
 public:
  struct Record {
    uint32_t magic;
    uint32_t version;
    Pid::Tunings gains;
    uint32_t crc;
  };
  static_assert(sizeof(float) == 4 && sizeof(Record) == 24 &&
                    offsetof(Record, crc) == 20,
                "EEPROM format requires 32-bit floats and a packed 24-byte layout");

  enum class Result { Ok, Unchanged, Unavailable, Invalid, WriteFailed };

  explicit PidStore(Backend& backend) : backend_(backend) {}

  bool begin() {
    available_ = backend_.begin(sizeof(Record));
    return available_;
  }

  Result load(Pid::Tunings& gains) {
    if (!available_) return Result::Unavailable;
    Record record{};
    backend_.get(0, record);
    if (!valid(record)) return Result::Invalid;
    gains = record.gains;  // Leave the caller's gains unchanged on failure.
    return Result::Ok;
  }

  Result save(const Pid::Tunings& gains) {
    if (!available_) return Result::Unavailable;
    if (!validGains(gains)) return Result::Invalid;
    Record next{};
    next.magic = 0x50494431u;  // "PID1"
    next.version = 1;
    next.gains = gains;
    next.crc = checksum(next);
    Record previous{};
    backend_.get(0, previous);
    if (std::memcmp(&previous, &next, sizeof(Record)) == 0) return Result::Unchanged;
    backend_.put(0, next);
    if (!backend_.commit()) {
      // A failed commit must not make a subsequent read return an unsaved RAM copy.
      backend_.put(0, previous);
      available_ = false;  // Reboot/reinitialize before trusting storage again.
      return Result::WriteFailed;
    }
    return Result::Ok;
  }

  static uint32_t checksum(const Record& record) {
    // Standard CRC-32/ISO-HDLC for accidental corruption detection, not security.
    uint32_t crc = 0xffffffffu;
    const auto* bytes = reinterpret_cast<const uint8_t*>(&record);
    for (size_t i = 0; i < offsetof(Record, crc); ++i) {
      crc ^= bytes[i];
      for (int bit = 0; bit < 8; ++bit) {
        crc = (crc >> 1) ^ ((crc & 1u) ? 0xedb88320u : 0u);
      }
    }
    return ~crc;
  }

 private:
  static bool validGains(const Pid::Tunings& gains) {
    return std::isfinite(gains.kp) && std::isfinite(gains.ki) &&
           std::isfinite(gains.kd) && gains.kp >= 0 && gains.ki >= 0 && gains.kd >= 0;
  }
  static bool valid(const Record& record) {
    return record.magic == 0x50494431u && record.version == 1 &&
           record.crc == checksum(record) && validGains(record.gains);
  }
  Backend& backend_;
  bool available_ = false;
};
