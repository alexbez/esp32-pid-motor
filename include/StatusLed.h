#pragma once

#include <stdint.h>

enum class State { WaitZero, Ready, NoFeedback, TuneArmed, Autotune };

struct RgbColor {
  uint8_t red;
  uint8_t green;
  uint8_t blue;
  bool operator==(const RgbColor& other) const {
    return red == other.red && green == other.green && blue == other.blue;
  }
};

// Hardware-independent patterns and write caching; never waits for a blink.
class StatusLed {
 public:
  static RgbColor color(State state, bool driving, uint32_t nowMs, uint8_t level) {
    switch (state) {
      case State::WaitZero:
        return blink(nowMs, 500) ? RgbColor{level, static_cast<uint8_t>(level / 2), 0}
                                 : RgbColor{0, 0, 0};
      case State::Ready:
        return driving ? RgbColor{0, level, level} : RgbColor{0, level, 0};
      case State::NoFeedback:
        return blink(nowMs, 125) ? RgbColor{level, 0, 0} : RgbColor{0, 0, 0};
      case State::TuneArmed:
        return blink(nowMs, 500) ? RgbColor{0, 0, level} : RgbColor{0, 0, 0};
      case State::Autotune:
        return blink(nowMs, 250) ? RgbColor{level, 0, level} : RgbColor{0, 0, 0};
    }
    return {level, 0, 0};
  }

  template <typename Writer>
  void update(State state, bool driving, uint32_t nowMs, uint8_t level, Writer write) {
    const RgbColor next = color(state, driving, nowMs, level);
    if (!initialized_ || !(next == last_)) {
      write(next);
      last_ = next;
      initialized_ = true;
    }
  }

 private:
  static bool blink(uint32_t nowMs, uint32_t halfPeriodMs) {
    return (nowMs / halfPeriodMs) % 2 == 0;
  }
  bool initialized_ = false;
  RgbColor last_{0, 0, 0};
};
