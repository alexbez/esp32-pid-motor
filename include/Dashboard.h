#pragma once

#include <cmath>
#include <cstdio>
#include <cstring>
#include <stddef.h>
#include <stdint.h>

#include "Pid.h"
#include "StatusLed.h"

// Copied through a depth-one queue. No pointers into mutable controller memory.
struct DashboardSnapshot {
  uint32_t nowMs = 0;
  State state = State::WaitZero;
  Pid::Tunings gains{};
  float commandRpm = 0.0f;
  float targetRpm = 0.0f;
  float actualRpm = 0.0f;
  float maxRpm = 60.0f;
  int pwm = 0;
  char message[128]{};
};

class SpeedHistory {
 public:
  static constexpr size_t kCapacity = 121;
  static constexpr uint32_t kWindowMs = 12000;
  struct Sample {
    uint32_t timeMs;
    float target;
    float actual;
  };

  void add(uint32_t nowMs, float target, float actual) {
    if (!std::isfinite(target) || !std::isfinite(actual)) return;
    if (size_ && at(size_ - 1).timeMs == nowMs) {
      samples_[(next_ + kCapacity - 1) % kCapacity] = {nowMs, target, actual};
      return;
    }
    samples_[next_] = {nowMs, target, actual};
    next_ = (next_ + 1) % kCapacity;
    if (size_ < kCapacity) ++size_;
  }
  size_t size() const { return size_; }
  const Sample& at(size_t index) const {
    return samples_[(next_ + kCapacity - size_ + index) % kCapacity];
  }

 private:
  Sample samples_[kCapacity]{};
  size_t next_ = 0;
  size_t size_ = 0;
};

namespace dashboard {
constexpr uint16_t kBackground = 0x0841;
constexpr uint16_t kWhite = 0xffff;
constexpr uint16_t kGreen = 0x07e0;
constexpr uint16_t kYellow = 0xffe0;
constexpr uint16_t kRed = 0xf800;
constexpr uint16_t kBlue = 0x041f;
constexpr uint16_t kMagenta = 0xf81f;
constexpr uint16_t kGrid = 0x4208;
constexpr int kPlotX = 29;
constexpr int kPlotY = 83;
constexpr int kPlotWidth = 288;
constexpr int kPlotHeight = 59;

inline const char* statusLabel(State state, int pwm) {
  switch (state) {
    case State::WaitZero: return "WAIT_ZERO";
    case State::Ready: return pwm > 0 ? "RUNNING" : "READY_IDLE";
    case State::NoFeedback: return "NO_FEEDBACK";
    case State::TuneArmed: return "TUNE_ARMED";
    case State::Autotune: return "AUTOTUNE";
  }
  return "UNKNOWN";
}

inline uint16_t statusColor(State state) {
  switch (state) {
    case State::WaitZero: return kYellow;
    case State::Ready: return kGreen;
    case State::NoFeedback: return kRed;
    case State::TuneArmed: return kBlue;
    case State::Autotune: return kMagenta;
  }
  return kRed;
}

// -1 marks a sample older than the window. Unsigned age handles millis wrap.
inline int plotX(uint32_t nowMs, uint32_t sampleMs) {
  const uint32_t age = nowMs - sampleMs;
  if (age > SpeedHistory::kWindowMs) return -1;
  return kPlotX + kPlotWidth - 1 -
         static_cast<int>(age * static_cast<uint32_t>(kPlotWidth - 1) /
                          SpeedHistory::kWindowMs);
}

inline int plotY(float rpm, float minimum, float maximum) {
  if (!std::isfinite(rpm) || !std::isfinite(minimum) || !std::isfinite(maximum) ||
      maximum <= minimum) return kPlotY + kPlotHeight - 1;
  const double fraction = (static_cast<double>(rpm) - minimum) /
                          (static_cast<double>(maximum) - minimum);
  const double clipped = fraction < 0 ? 0 : (fraction > 1 ? 1 : fraction);
  return kPlotY + kPlotHeight - 1 -
         static_cast<int>(std::lround(clipped * (kPlotHeight - 1)));
}

inline void formatRpm(char* text, size_t length, float rpm) {
  if (!std::isfinite(rpm)) {
    std::snprintf(text, length, "---");
  } else if (std::fabs(rpm) <= 999.9f) {
    std::snprintf(text, length, "%.1f", rpm);
  } else {
    std::snprintf(text, length, "%.2g", rpm);
  }
}

// Canvas is a TFT_eSprite on hardware; host tests use a recording canvas.
template <typename Canvas>
void render(Canvas& canvas, const DashboardSnapshot& data, const SpeedHistory& history) {
  canvas.fillSprite(kBackground);
  canvas.setTextColor(kWhite, kBackground);
  canvas.drawString("MOTOR / LILYGO", 4, 0, 2);
  canvas.setTextColor(statusColor(data.state), kBackground);
  canvas.drawString(statusLabel(data.state, data.pwm), 212, 5, 1);

  canvas.setTextColor(kYellow, kBackground);
  canvas.drawString("SET RPM", 4, 19, 1);
  char text[64];
  formatRpm(text, sizeof(text), data.commandRpm);
  canvas.drawString(text, 4, 29, 4);
  canvas.setTextColor(kGreen, kBackground);
  canvas.drawString("ACT RPM", 158, 19, 1);
  formatRpm(text, sizeof(text), data.actualRpm);
  canvas.drawString(text, 158, 29, 4);

  canvas.setTextColor(kWhite, kBackground);
  std::snprintf(text, sizeof(text), "Kp %.3g  Ki %.3g  Kd %.3g",
                data.gains.kp, data.gains.ki, data.gains.kd);
  canvas.drawString(text, 4, 56, 1);
  std::snprintf(text, sizeof(text), "PID target %.1f RPM   PWM %d", data.targetRpm, data.pwm);
  canvas.drawString(text, 4, 66, 1);

  canvas.setTextColor(kGreen, kBackground);
  canvas.drawString("ACT", 32, 74, 1);
  canvas.setTextColor(kYellow, kBackground);
  canvas.drawString("TARGET", 60, 74, 1);
  canvas.setTextColor(kWhite, kBackground);
  canvas.drawString("12s", 295, 74, 1);
  const float scale = std::isfinite(data.maxRpm) && data.maxRpm > 0 ? data.maxRpm : 60;
  const float minimum = -0.1f * scale, maximum = 1.2f * scale;
  std::snprintf(text, sizeof(text), "%.0f", maximum);
  canvas.drawString(text, 0, kPlotY, 1);
  std::snprintf(text, sizeof(text), "%.0f", minimum);
  canvas.drawString(text, 0, kPlotY + kPlotHeight - 8, 1);
  canvas.drawRect(kPlotX - 1, kPlotY - 1, kPlotWidth + 2, kPlotHeight + 2, kGrid);
  const int zeroY = plotY(0, minimum, maximum);
  canvas.drawLine(kPlotX, zeroY, kPlotX + kPlotWidth - 1, zeroY, kGrid);

  int previousX = -1, previousActual = 0, previousTarget = 0;
  for (size_t i = 0; i < history.size(); ++i) {
    const auto& sample = history.at(i);
    const int x = plotX(data.nowMs, sample.timeMs);
    if (x < 0) {
      previousX = -1;
      continue;
    }
    const int actualY = plotY(sample.actual, minimum, maximum);
    const int targetY = plotY(sample.target, minimum, maximum);
    if (previousX >= 0) {
      canvas.drawLine(previousX, previousTarget, x, targetY, kYellow);
      canvas.drawLine(previousX, previousActual, x, actualY, kGreen);
    }
    previousX = x;
    previousActual = actualY;
    previousTarget = targetY;
  }

  canvas.setTextColor(kWhite, kBackground);
  const char* message = data.message;
  if (message[0] == '#' && message[1] == ' ') message += 2;
  for (int row = 0; row < 2; ++row) {
    char line[52]{};
    const size_t remaining = std::strlen(message);
    const size_t count = remaining > 51 ? 51 : remaining;
    std::memcpy(line, message, count);
    if (row == 1 && remaining > 51) std::memcpy(line + 48, "...", 3);
    canvas.drawString(line, 4, 149 + row * 10, 1);
    message += count;
  }
}
}  // namespace dashboard
