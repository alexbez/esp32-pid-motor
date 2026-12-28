#include <cassert>
#include <cmath>
#include <cstdio>

#include "EEPROM.h"
#include "PidStore.h"

int main() {
  using Store = PidStore<EEPROMClass>;
  using Result = Store::Result;
  EEPROMClass backend;
  Store store(backend);
  const Pid::Tunings expected{2.5f, 1.25f, 0.05f};
  Pid::Tunings actual{9, 8, 7};
  assert(store.load(actual) == Result::Unavailable);
  assert(store.save(expected) == Result::Unavailable);
  assert(store.begin());
  assert(store.load(actual) == Result::Invalid);  // Erased EEPROM.
  assert(actual.kp == 9 && actual.ki == 8 && actual.kd == 7);
  assert(store.save(expected) == Result::Ok);
  assert(backend.commits == 1);
  assert(store.save(expected) == Result::Unchanged);
  assert(backend.commits == 1);
  assert(store.load(actual) == Result::Ok);
  assert(actual.kp == expected.kp && actual.ki == expected.ki && actual.kd == expected.kd);

  Store afterReset(backend);
  assert(afterReset.begin());
  assert(afterReset.load(actual) == Result::Ok);
  assert(actual.kp == expected.kp);
  assert(afterReset.save({NAN, 0, 0}) == Result::Invalid);
  assert(afterReset.save({1, INFINITY, 0}) == Result::Invalid);
  assert(afterReset.save({1, 0, -1}) == Result::Invalid);
  assert(backend.commits == 1);

  Store::Record record{};
  backend.get(0, record);
  const auto validRecord = record;
  record.gains.kp += 1;  // Changed data with old CRC.
  backend.put(0, record);
  assert(afterReset.load(actual) == Result::Invalid);
  record = validRecord;
  record.version = 2;
  record.crc = Store::checksum(record);
  backend.put(0, record);
  assert(afterReset.load(actual) == Result::Invalid);
  record = validRecord;
  record.magic = 0;
  record.crc = Store::checksum(record);
  backend.put(0, record);
  assert(afterReset.load(actual) == Result::Invalid);
  record = validRecord;
  record.gains.ki = NAN;
  record.crc = Store::checksum(record);  // Valid CRC does not authorize invalid gains.
  backend.put(0, record);
  assert(afterReset.load(actual) == Result::Invalid);
  record.gains.ki = -1;
  record.crc = Store::checksum(record);
  backend.put(0, record);
  assert(afterReset.load(actual) == Result::Invalid);
  backend.put(0, validRecord);

  backend.commitOk = false;
  assert(afterReset.save({4, 5, 6}) == Result::WriteFailed);
  assert(afterReset.load(actual) == Result::Unavailable);
  assert(afterReset.save(expected) == Result::Unavailable);
  backend.commitOk = true;
  Store afterFailure(backend);
  assert(afterFailure.begin());  // Simulated reboot reads old durable data.
  assert(afterFailure.load(actual) == Result::Ok);
  assert(actual.kp == expected.kp);

  backend.beginOk = false;
  Store unavailable(backend);
  assert(!unavailable.begin());
  assert(unavailable.load(actual) == Result::Unavailable);
  std::puts("PID storage tests passed");
}
