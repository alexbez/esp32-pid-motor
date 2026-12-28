#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "RelayTuner.h"

namespace {
const RelayTuner::Settings settings{20, 100, 30, 1, 40, 60};
using Status = RelayTuner::Status;
}

int main() {
  RelayTuner tuner;
  assert(tuner.output() == 0);
  assert(tuner.start(settings));
  // Deterministic first-order synthetic motor, with filtered feedback.
  float rpm = 0, filtered = 0;
  for (int i = 0; i < 3000 && tuner.status() == Status::Running; ++i) {
    const float pwm = tuner.output();
    assert(pwm == 70 || pwm == 130);
    rpm += (0.2f * pwm - rpm) * (0.02f / 0.3f);
    filtered += (rpm - filtered) * (0.02f / 0.12f);
    tuner.update(filtered, 0.02f);
  }
  assert(tuner.status() == Status::Success);
  const auto gains = tuner.gains();
  assert(std::isfinite(gains.kp) && gains.kp > 0);
  assert(std::isfinite(gains.ki) && gains.ki > 0);
  assert(std::isfinite(gains.kd) && gains.kd > 0);
  assert(std::fabs(gains.kp - gains.ku / 2.2f) < 0.001f);
  assert(std::fabs(gains.ki - gains.kp / (2.2f * gains.periodS)) < 0.001f);
  assert(std::fabs(gains.kd - gains.kp * gains.periodS / 6.3f) < 0.001f);
  assert(tuner.output() == 0);
  assert(tuner.update(20, 0.02f) == 0);

  assert(tuner.start(settings));
  for (int i = 0; i < 3100 && tuner.status() == Status::Running; ++i) {
    tuner.update(0, 0.02f);
  }
  assert(tuner.status() == Status::Failed);
  assert(std::strcmp(tuner.reason(), "timeout") == 0);
  assert(tuner.output() == 0);

  assert(tuner.start(settings));
  assert(tuner.update(41, 0.02f) == 0);
  assert(std::strcmp(tuner.reason(), "speed_limit") == 0);
  assert(tuner.start(settings));
  assert(tuner.update(-2, 0.02f) == 0);
  assert(tuner.status() == Status::Failed);

  assert(tuner.start(settings));
  assert(tuner.update(NAN, 0.02f) == 0);
  assert(tuner.status() == Status::Failed);
  assert(tuner.start(settings));
  assert(tuner.update(0, 0) == 0);
  assert(tuner.status() == Status::Failed);
  assert(tuner.start(settings));
  assert(tuner.update(0, 0.3f) == 0);
  assert(std::strcmp(tuner.reason(), "invalid_sample") == 0);
  assert(tuner.start(settings));
  tuner.abort();
  assert(tuner.status() == Status::Aborted);
  assert(tuner.update(0, 0.02f) == 0);

  auto invalid = settings;
  invalid.biasPwm = 10;  // Negative low PWM is not allowed.
  assert(!tuner.start(invalid));
  assert(tuner.output() == 0);
  invalid = settings;
  invalid.maxRpm = 20;
  assert(!tuner.start(invalid));
  invalid = settings;
  invalid.hysteresisRpm = NAN;
  assert(!tuner.start(invalid));

  // Alternating long/short full cycles must fail the repeatability check.
  assert(tuner.start(settings));
  for (int cycle = 0; cycle < 12 && tuner.status() == Status::Running; ++cycle) {
    const int hold = (cycle / 2) % 2 == 0 ? 10 : 30;
    for (int i = 0; i < hold; ++i) tuner.update(22, 0.02f);
    for (int i = 0; i < hold; ++i) tuner.update(18, 0.02f);
  }
  assert(tuner.status() == Status::Failed);
  assert(std::strcmp(tuner.reason(), "inconsistent_cycles") == 0);
  std::puts("Autotune tests passed");
}
