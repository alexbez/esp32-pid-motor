#include <cassert>
#include <cstdio>
#include <set>

#include "Config.h"
#if defined(MOTOR_TDISPLAY_S3)
#include "TDisplaySetup.h"
#elif defined(MOTOR_ST7735)
#include "ST7735Setup.h"
#endif

int main() {
  const std::set<int> used{
      config::kPotPin, config::kEncoderAPin, config::kEncoderBPin, config::kPwmPin,
      config::kIn1Pin, config::kIn2Pin, config::kStandbyPin};
  assert(used.size() == 7);
#if defined(MOTOR_TDISPLAY_S3)
  const std::set<int> reserved{0, 3, 4, 5, 6, 7, 8, 9, 14, 15, 16, 19, 20, 21,
                             26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37,
                             38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48};
  for (int pin : used) assert(reserved.count(pin) == 0);
  const std::set<int> lcd{
      TFT_CS, TFT_DC, TFT_RST, TFT_WR, TFT_RD, TFT_BL, TFT_D0, TFT_D1, TFT_D2,
      TFT_D3, TFT_D4, TFT_D5, TFT_D6, TFT_D7, config::kDisplayPowerPin};
  for (int pin : used) assert(lcd.count(pin) == 0);
  assert(config::kPotPin == 1 && !config::kStatusLedEnabled);
  std::puts("LilyGO pin map tests passed");
#elif defined(MOTOR_ST7735)
  const std::set<int> lcd{TFT_CS, TFT_DC, TFT_RST, TFT_SCLK, TFT_MOSI};
  assert(lcd.size() == 5 && TFT_MISO == -1);
  const std::set<int> reserved{0, 1, 2, 3, 5, 6, 7, 8, 9, 10, 11, 12, 15};
  for (int pin : used) {
    assert(lcd.count(pin) == 0);
    assert(reserved.count(pin) == 0);
  }
  for (int pin : lcd) {
    assert(reserved.count(pin) == 0);
    assert(pin < 34);  // Classic ESP32 GPIO34..39 are input-only.
  }
  assert(config::kPotPin == 34 && !config::kStatusLedEnabled);
  assert(config::kDisplayWidth == 160 && config::kDisplayHeight == 128);
  std::puts("Classic ESP32/ST7735 pin map tests passed");
#else
  for (int pin : used) assert(pin != config::kStatusLedPin);
  assert(config::kPotPin == 4 && config::kStatusLedEnabled);
  std::puts("DevKitC-1 pin map tests passed");
#endif
}
