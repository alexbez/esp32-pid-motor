#include <cassert>
#include <cmath>
#include <cstdio>

#include "Pid.h"

int main() {
  Pid proportional(2.0f, 0.0f, 0.0f, 0.0f, 255.0f);
  assert(proportional.update(20, 5, 0.02f) == 30);
  assert(proportional.update(200, 0, 0.02f) == 255);
  assert(proportional.update(0, 20, 0.02f) == 0);

  Pid integral(0, 10, 0, 0, 255);
  assert(std::fabs(integral.update(1, 0, 0.1f) - 1) < 0.001f);
  assert(std::fabs(integral.update(1, 0, 0.2f) - 3) < 0.001f);
  integral.reset();
  assert(integral.update(0, 0, 0.02f) == 0);

  Pid antiWindup(10, 5, 0, 0, 255);
  for (int i = 0; i < 10000; ++i) {
    assert(antiWindup.update(100, 0, 0.02f) == 255);
  }
  assert(antiWindup.update(0, 0, 0.02f) == 0);

  Pid derivative(0, 0, 1, 0, 255);
  assert(derivative.update(0, 10, 0.02f) == 0);
  assert(derivative.update(100, 10, 0.02f) == 0);  // No setpoint kick.
  assert(derivative.update(100, 9, 0.1f) == 10);
  derivative.reset();
  assert(derivative.update(100, 0, 0.02f) == 0);

  assert(integral.update(1, 0, 0) == 0);
  assert(integral.update(1, 0, -1) == 0);
  assert(integral.update(1, NAN, 0.02f) == 0);
  assert(integral.update(1, 0, INFINITY) == 0);
  assert(integral.setTunings(2, 0, 0));
  assert(integral.update(10, 0, 0.02f) == 20);
  assert(!integral.setTunings(-1, 0, 0));
  assert(!integral.setTunings(1, NAN, 0));
  assert(!integral.setTunings(1, 0, INFINITY));
  assert(integral.update(10, 0, 0.02f) == 20);  // Invalid gains preserve tuning.
  assert(integral.setTunings(0, 1, 0));
  integral.update(10, 0, 1);
  assert(integral.setTunings(0, 1, 0));
  assert(integral.update(0, 0, 0.02f) == 0);  // Applying gains resets integral.
  std::puts("PID tests passed");
}
