#pragma once

#include <cmath>

class Pid {
 public:
  struct Tunings {
    float kp;
    float ki;
    float kd;
  };

  Pid(float kp, float ki, float kd, float minimum, float maximum)
      : kp_(kp), ki_(ki), kd_(kd), minimum_(minimum), maximum_(maximum) {}

  Tunings tunings() const { return {kp_, ki_, kd_}; }

  bool setTunings(float kp, float ki, float kd) {
    if (!std::isfinite(kp) || !std::isfinite(ki) || !std::isfinite(kd) ||
        kp < 0.0f || ki < 0.0f || kd < 0.0f) {
      return false;
    }
    kp_ = kp;
    ki_ = ki;
    kd_ = kd;
    reset();
    return true;
  }

  void reset() {
    integral_ = 0.0f;
    previousMeasurement_ = 0.0f;
    hasPreviousMeasurement_ = false;
  }

  float update(float setpoint, float measurement, float dt) {
    if (!std::isfinite(dt) || dt <= 0.0f ||
        !std::isfinite(setpoint) || !std::isfinite(measurement)) {
      reset();
      return minimum_;
    }
    const float error = setpoint - measurement;
    // Derivative on measurement avoids a kick when the setpoint changes.
    const float derivative = hasPreviousMeasurement_
                                 ? -kd_ * (measurement - previousMeasurement_) / dt
                                 : 0.0f;
    previousMeasurement_ = measurement;
    hasPreviousMeasurement_ = true;
    const float candidateIntegral = clamp(integral_ + ki_ * error * dt);
    const float candidateOutput = kp_ * error + candidateIntegral + derivative;
    // Integrate only when unsaturated or when error drives output out of saturation.
    if ((candidateOutput >= minimum_ && candidateOutput <= maximum_) ||
        (candidateOutput > maximum_ && error < 0.0f) ||
        (candidateOutput < minimum_ && error > 0.0f)) {
      integral_ = candidateIntegral;
    }
    return clamp(kp_ * error + integral_ + derivative);
  }

 private:
  float clamp(float value) const {
    return value < minimum_ ? minimum_ : (value > maximum_ ? maximum_ : value);
  }
  float kp_, ki_, kd_, minimum_, maximum_;
  float integral_ = 0.0f;
  float previousMeasurement_ = 0.0f;
  bool hasPreviousMeasurement_ = false;
};
