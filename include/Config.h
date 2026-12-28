#pragma once

#include <stdint.h>

namespace config {
// ESP32-S3-DevKitC-1: avoid flash/PSRAM, USB, UART0, and strapping pins.
constexpr uint8_t kPotPin = 4;  // ADC1_CH3.
constexpr uint8_t kEncoderAPin = 5;
constexpr uint8_t kEncoderBPin = 6;
constexpr uint8_t kPwmPin = 7;
constexpr uint8_t kIn1Pin = 15;
constexpr uint8_t kIn2Pin = 16;
constexpr uint8_t kStandbyPin = 17;

// DevKitC-1 v1.1 uses GPIO38; v1.0 uses GPIO48. Check your board schematic.
constexpr uint8_t kStatusLedPin = 38;
constexpr uint8_t kStatusLedBrightness = 16;  // Per-channel maximum (0..255).
constexpr bool kStatusLedEnabled = true;

constexpr uint8_t kPwmChannel = 0;
constexpr uint32_t kPwmFrequencyHz = 20000;
constexpr uint8_t kPwmBits = 8;
constexpr int kMaxDuty = (1 << kPwmBits) - 1;
constexpr bool kReverseMotorWires = false;
constexpr int kEncoderSign = 1;  // Change to -1 if forward rotation reports negative RPM.

// EXAMPLE ONLY: verify your encoder's cycles per motor-shaft revolution.
// A/B CHANGE interrupts decode all four edges of each quadrature cycle.
constexpr float kEncoderCyclesPerMotorRev = 11.0f;
constexpr float kQuadratureMultiplier = 4.0f;
constexpr float kGearRatio = 103.0f;  // Motor revolutions per output revolution.
constexpr float kCountsPerOutputRev =
    kEncoderCyclesPerMotorRev * kQuadratureMultiplier * kGearRatio;
constexpr float kMaxOutputRpm = 60.0f;  // Commissioning limit; not a motor specification.

constexpr uint32_t kControlPeriodUs = 20000;
constexpr uint32_t kTelemetryPeriodMs = 100;
constexpr float kSpeedFilterTimeConstantS = 0.10f;
constexpr float kPotFilterTimeConstantS = 0.08f;
constexpr float kPotZeroThreshold = 0.03f;
constexpr float kSetpointRampRpmPerS = 30.0f;

// Gains use output-shaft RPM and PWM counts (0..255), with time in seconds.
// Starting values only; tune on the actual unloaded mechanism first.
constexpr float kKp = 1.0f;
constexpr float kKi = 3.0f;
constexpr float kKd = 0.0f;

constexpr uint32_t kZeroHoldMs = 500;
constexpr int kNoFeedbackMinDuty = 100;
constexpr float kNoFeedbackMinSetpointRpm = 5.0f;
constexpr float kNoFeedbackMinMeasuredRpm = 1.0f;
constexpr uint32_t kNoFeedbackTimeoutMs = 3000;

// Relay autotune: these PWM levels must bracket the target speed for YOUR load.
constexpr float kTuneTargetRpm = 20.0f;
constexpr float kTuneBiasPwm = 100.0f;
constexpr float kTuneStepPwm = 30.0f;  // Outputs 70 / 130, never negative.
constexpr float kTuneHysteresisRpm = 1.0f;
constexpr float kTuneMaxRpm = 40.0f;  // Additional abort ceiling, not a speed guarantee.
constexpr float kTuneTimeoutS = 60.0f;
constexpr uint32_t kTuneArmTimeoutMs = 30000;

static_assert(kEncoderSign == 1 || kEncoderSign == -1, "Encoder sign must be +/-1");
static_assert(kCountsPerOutputRev > 0, "Encoder resolution must be positive");
static_assert(kMaxOutputRpm > 0, "Maximum RPM must be positive");
static_assert(kPotPin >= 1 && kPotPin <= 10, "ESP32-S3 potentiometer must use ADC1");
static_assert(!kStatusLedEnabled ||
                  (kStatusLedPin != kPotPin && kStatusLedPin != kEncoderAPin &&
                   kStatusLedPin != kEncoderBPin && kStatusLedPin != kPwmPin &&
                   kStatusLedPin != kIn1Pin && kStatusLedPin != kIn2Pin &&
                   kStatusLedPin != kStandbyPin),
              "RGB LED must not share a motor, encoder, or potentiometer pin");
}  // namespace config
