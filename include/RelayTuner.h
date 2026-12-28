#pragma once

#include <cmath>
#include <stddef.h>

// Biased relay identification. No hardware access or automatic gain application.
class RelayTuner {
 public:
  struct Settings {
    float targetRpm;
    float biasPwm;
    float stepPwm;
    float hysteresisRpm;
    float maxRpm;
    float timeoutS;
  };
  struct Gains {
    float kp = 0.0f;
    float ki = 0.0f;
    float kd = 0.0f;
    float ku = 0.0f;
    float periodS = 0.0f;
  };
  enum class Status { Idle, Running, Success, Failed, Aborted };

  bool start(const Settings& settings) {
    *this = RelayTuner();
    settings_ = settings;
    if (!std::isfinite(settings.targetRpm) || !std::isfinite(settings.biasPwm) ||
        !std::isfinite(settings.stepPwm) || !std::isfinite(settings.hysteresisRpm) ||
        !std::isfinite(settings.maxRpm) || !std::isfinite(settings.timeoutS) ||
        settings.hysteresisRpm <= 0 || settings.targetRpm <= settings.hysteresisRpm ||
        settings.stepPwm <= 0 || settings.biasPwm - settings.stepPwm < 0 ||
        settings.biasPwm + settings.stepPwm > 255 ||
        settings.maxRpm <= settings.targetRpm + settings.hysteresisRpm ||
        settings.timeoutS <= 0) {
      fail("invalid_settings");
      return false;
    }
    status_ = Status::Running;
    reason_ = "running";
    return true;
  }

  float update(float rpm, float dt) {
    if (status_ != Status::Running) {
      return 0.0f;
    }
    if (!std::isfinite(rpm) || !std::isfinite(dt) || dt <= 0 || dt > 0.25f) {
      fail("invalid_sample");
      return 0.0f;
    }
    elapsedS_ += dt;
    if (rpm > settings_.maxRpm || rpm < -1.0f) {
      fail("speed_limit");
    } else if (elapsedS_ >= settings_.timeoutS) {
      fail("timeout");
    }
    if (status_ != Status::Running) {
      return 0.0f;
    }
    if (rpm < cycleMin_) cycleMin_ = rpm;
    if (rpm > cycleMax_) cycleMax_ = rpm;

    if (high_ && rpm >= settings_.targetRpm + settings_.hysteresisRpm) {
      high_ = false;
    } else if (!high_ && rpm <= settings_.targetRpm - settings_.hysteresisRpm) {
      high_ = true;
      // Same-direction crossings delimit full cycles; ignore initial partial cycle.
      if (lastBoundaryS_ >= 0.0f) {
        if (warmupCycles_ < 2) {
          ++warmupCycles_;
        } else {
          periods_[samples_] = elapsedS_ - lastBoundaryS_;
          amplitudes_[samples_] = (cycleMax_ - cycleMin_) * 0.5f;
          if (++samples_ == kCycles) {
            finish();
          }
        }
      }
      lastBoundaryS_ = elapsedS_;
      cycleMin_ = cycleMax_ = rpm;
    }
    return output();
  }

  void abort() {
    if (status_ == Status::Running) {
      status_ = Status::Aborted;
      reason_ = "aborted";
    }
  }
  Status status() const { return status_; }
  const char* reason() const { return reason_; }
  const Gains& gains() const { return gains_; }
  float output() const {
    return status_ == Status::Running
               ? settings_.biasPwm + (high_ ? settings_.stepPwm : -settings_.stepPwm)
               : 0.0f;
  }

 private:
  static constexpr size_t kCycles = 6;
  void fail(const char* reason) {
    status_ = Status::Failed;
    reason_ = reason;
  }
  static bool consistent(const float* values, float mean) {
    float low = values[0], high = values[0];
    for (size_t i = 1; i < kCycles; ++i) {
      if (values[i] < low) low = values[i];
      if (values[i] > high) high = values[i];
    }
    return mean > 0 && (high - low) / mean <= 0.35f;
  }
  void finish() {
    float period = 0.0f, amplitude = 0.0f;
    for (size_t i = 0; i < kCycles; ++i) {
      if (periods_[i] < 0.12f || amplitudes_[i] < settings_.hysteresisRpm) {
        fail("insufficient_oscillation");
        return;
      }
      period += periods_[i] / kCycles;
      amplitude += amplitudes_[i] / kCycles;
    }
    if (!consistent(periods_, period) || !consistent(amplitudes_, amplitude)) {
      fail("inconsistent_cycles");
      return;
    }
    // Relay describing-function approximation, then Tyreus-Luyben PID:
    // Kp = Ku/2.2, Ti = 2.2*Tu, Td = Tu/6.3.
    gains_.ku = 4.0f * settings_.stepPwm / (3.14159265359f * amplitude);
    gains_.periodS = period;
    gains_.kp = gains_.ku / 2.2f;
    gains_.ki = gains_.kp / (2.2f * period);
    gains_.kd = gains_.kp * period / 6.3f;
    if (!std::isfinite(gains_.kp) || !std::isfinite(gains_.ki) ||
        !std::isfinite(gains_.kd) || gains_.kp <= 0 || gains_.ki <= 0 ||
        gains_.kd <= 0) {
      fail("invalid_gains");
      return;
    }
    status_ = Status::Success;
    reason_ = "success";
  }

  Settings settings_{};
  Gains gains_{};
  Status status_ = Status::Idle;
  const char* reason_ = "idle";
  bool high_ = true;
  float elapsedS_ = 0.0f;
  float lastBoundaryS_ = -1.0f;
  float cycleMin_ = INFINITY;
  float cycleMax_ = -INFINITY;
  size_t warmupCycles_ = 0;
  size_t samples_ = 0;
  float periods_[kCycles]{};
  float amplitudes_[kCycles]{};
};
