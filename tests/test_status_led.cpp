#include <cassert>
#include <cstdio>

#include "StatusLed.h"

namespace {
void expect(State state, bool driving, uint32_t nowMs, RgbColor expected) {
  assert(StatusLed::color(state, driving, nowMs, 16) == expected);
}
}

int main() {
  expect(State::WaitZero, false, 0, {16, 8, 0});
  expect(State::WaitZero, false, 499, {16, 8, 0});
  expect(State::WaitZero, false, 500, {0, 0, 0});
  expect(State::WaitZero, false, 1000, {16, 8, 0});
  expect(State::Ready, false, 0, {0, 16, 0});
  expect(State::Ready, false, 999, {0, 16, 0});
  expect(State::Ready, true, 0, {0, 16, 16});
  expect(State::NoFeedback, true, 124, {16, 0, 0});
  expect(State::NoFeedback, true, 125, {0, 0, 0});
  expect(State::NoFeedback, true, 250, {16, 0, 0});
  expect(State::TuneArmed, false, 499, {0, 0, 16});
  expect(State::TuneArmed, false, 500, {0, 0, 0});
  expect(State::Autotune, true, 249, {16, 0, 16});
  expect(State::Autotune, true, 250, {0, 0, 0});
  expect(State::Autotune, true, 500, {16, 0, 16});
  expect(static_cast<State>(255), false, 0, {16, 0, 0});
  const RgbColor off{0, 0, 0};
  assert(StatusLed::color(State::Autotune, true, 0, 0) == off);
  const RgbColor full{0, 255, 0};
  assert(StatusLed::color(State::Ready, false, UINT32_MAX, 255) == full);

  StatusLed led;
  unsigned writes = 0;
  RgbColor shown{0, 0, 0};
  const auto write = [&](RgbColor color) { ++writes; shown = color; };
  led.update(State::WaitZero, false, 0, 16, write);
  assert(writes == 1);
  led.update(State::WaitZero, false, 20, 16, write);
  assert(writes == 1);
  led.update(State::WaitZero, false, 500, 16, write);
  assert(writes == 2 && shown == off);
  led.update(State::TuneArmed, false, 500, 16, write);
  assert(writes == 2);  // Both patterns are off at this phase.
  led.update(State::TuneArmed, false, 1000, 16, write);
  assert(writes == 3);
  led.update(State::Ready, false, 1000, 16, write);
  assert(writes == 4);
  led.update(State::Ready, false, 1001, 8, write);
  assert(writes == 5 && shown.green == 8);
  std::puts("RGB status LED tests passed");
}
