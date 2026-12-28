#include <Arduino.h>
#include <driver/gpio.h>

#include "Config.h"
#include "Pid.h"

namespace {
portMUX_TYPE encoderMux = portMUX_INITIALIZER_UNLOCKED;
volatile uint32_t encoderCount = 0;
volatile uint32_t invalidTransitions = 0;
volatile uint8_t previousEncoderState = 0;
// RAM placement keeps the lookup table available inside the interrupt handler.
DRAM_ATTR int8_t quadratureTable[16] = {
    0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};

void IRAM_ATTR encoderChanged() {
  portENTER_CRITICAL_ISR(&encoderMux);
  const uint8_t state =
      (gpio_get_level(static_cast<gpio_num_t>(config::kEncoderAPin)) << 1) |
      gpio_get_level(static_cast<gpio_num_t>(config::kEncoderBPin));
  if ((state ^ previousEncoderState) == 3) {
    ++invalidTransitions;
  }
  encoderCount += quadratureTable[(previousEncoderState << 2) | state];
  previousEncoderState = state;
  portEXIT_CRITICAL_ISR(&encoderMux);
}

enum class State { WaitZero, Ready, NoFeedback };
State state = State::WaitZero;
Pid pid(config::kKp, config::kKi, config::kKd, 0.0f, config::kMaxDuty);
uint32_t lastControlUs = 0;
uint32_t lastTelemetryMs = 0;
uint32_t lastEncoderCount = 0;
uint32_t encoderErrors = 0;
uint32_t zeroSinceMs = 0;
uint32_t noFeedbackSinceMs = 0;
bool zeroTiming = false;
bool noFeedbackTiming = false;
float potFraction = 0.0f;
float requestedRpm = 0.0f;
float setpointRpm = 0.0f;
float rawRpm = 0.0f;
float measuredRpm = 0.0f;
int duty = 0;

void stopMotor() {
  ledcWrite(config::kPwmChannel, 0);
  digitalWrite(config::kStandbyPin, LOW);  // High-impedance coast, not active braking.
  duty = 0;
  setpointRpm = 0.0f;
  noFeedbackTiming = false;
  pid.reset();
}

void driveMotor(int pwm) {
  digitalWrite(config::kIn1Pin, config::kReverseMotorWires ? LOW : HIGH);
  digitalWrite(config::kIn2Pin, config::kReverseMotorWires ? HIGH : LOW);
  ledcWrite(config::kPwmChannel, pwm);
  digitalWrite(config::kStandbyPin, HIGH);
}

const char* stateName() {
  switch (state) {
    case State::WaitZero: return "WAIT_ZERO";
    case State::Ready: return "READY";
    case State::NoFeedback: return "NO_FEEDBACK";
  }
  return "UNKNOWN";
}

void control(uint32_t nowMs, float dt) {
  uint32_t count;
  portENTER_CRITICAL(&encoderMux);
  count = encoderCount;
  encoderErrors = invalidTransitions;
  portEXIT_CRITICAL(&encoderMux);
  // Unsigned subtraction handles count wrap; interval deltas must fit int32_t.
  const int32_t delta = static_cast<int32_t>(count - lastEncoderCount);
  lastEncoderCount = count;
  rawRpm = static_cast<float>(delta) * config::kEncoderSign * 60.0f /
           (config::kCountsPerOutputRev * dt);
  measuredRpm += dt / (config::kSpeedFilterTimeConstantS + dt) *
                 (rawRpm - measuredRpm);

  const float rawPot = analogRead(config::kPotPin) / 4095.0f;
  potFraction += dt / (config::kPotFilterTimeConstantS + dt) *
                 (rawPot - potFraction);
  // A raw zero reading bypasses the filter for a prompt software stop.
  const bool atZero = rawPot <= config::kPotZeroThreshold &&
                      potFraction <= config::kPotZeroThreshold;
  requestedRpm = potFraction <= config::kPotZeroThreshold
                     ? 0.0f
                     : (potFraction - config::kPotZeroThreshold) /
                           (1.0f - config::kPotZeroThreshold) * config::kMaxOutputRpm;

  if (state != State::Ready) {
    stopMotor();
    if (atZero) {
      if (!zeroTiming) {
        zeroSinceMs = nowMs;
        zeroTiming = true;
      }
      if (nowMs - zeroSinceMs >= config::kZeroHoldMs) {
        state = State::Ready;
        zeroTiming = false;
      }
    } else {
      zeroTiming = false;
    }
    return;
  }

  if (rawPot <= config::kPotZeroThreshold || requestedRpm <= 0.0f) {
    stopMotor();
    return;
  }
  const float maxStep = config::kSetpointRampRpmPerS * dt;
  setpointRpm += constrain(requestedRpm - setpointRpm, -maxStep, maxStep);
  duty = static_cast<int>(lroundf(pid.update(setpointRpm, measuredRpm, dt)));

  // Negative feedback also trips: check encoder polarity during commissioning.
  const bool missingFeedback =
      duty >= config::kNoFeedbackMinDuty &&
      setpointRpm >= config::kNoFeedbackMinSetpointRpm &&
      measuredRpm < config::kNoFeedbackMinMeasuredRpm;
  if (missingFeedback) {
    if (!noFeedbackTiming) {
      noFeedbackSinceMs = nowMs;
      noFeedbackTiming = true;
    }
    if (nowMs - noFeedbackSinceMs >= config::kNoFeedbackTimeoutMs) {
      state = State::NoFeedback;
      zeroTiming = false;
      stopMotor();
      return;
    }
  } else {
    noFeedbackTiming = false;
  }
  driveMotor(duty);
}

void telemetry(uint32_t nowMs) {
  char line[128];
  const int length = snprintf(
      line, sizeof(line), "%lu,%s,%.3f,%.2f,%.2f,%.2f,%.2f,%d,%lu\n",
      static_cast<unsigned long>(nowMs), stateName(), potFraction, requestedRpm,
      setpointRpm, rawRpm, measuredRpm, duty,
      static_cast<unsigned long>(encoderErrors));
  // Drop a sample rather than waiting for a slow/disconnected serial consumer.
  if (length > 0 && length < static_cast<int>(sizeof(line)) &&
      Serial.availableForWrite() >= length) {
    Serial.write(reinterpret_cast<const uint8_t*>(line), length);
  }
}
}  // namespace

void setup() {
  // Add an external STBY pulldown so the driver also stays disabled during reset.
  pinMode(config::kStandbyPin, OUTPUT);
  digitalWrite(config::kStandbyPin, LOW);
  pinMode(config::kIn1Pin, OUTPUT);
  pinMode(config::kIn2Pin, OUTPUT);
  digitalWrite(config::kIn1Pin, LOW);
  digitalWrite(config::kIn2Pin, LOW);
  ledcSetup(config::kPwmChannel, config::kPwmFrequencyHz, config::kPwmBits);
  ledcAttachPin(config::kPwmPin, config::kPwmChannel);
  stopMotor();

  pinMode(config::kPotPin, INPUT);
  analogReadResolution(12);
  analogSetPinAttenuation(config::kPotPin, ADC_11db);
  potFraction = analogRead(config::kPotPin) / 4095.0f;

  pinMode(config::kEncoderAPin, INPUT_PULLUP);
  pinMode(config::kEncoderBPin, INPUT_PULLUP);
  previousEncoderState = (digitalRead(config::kEncoderAPin) << 1) |
                         digitalRead(config::kEncoderBPin);
  attachInterrupt(digitalPinToInterrupt(config::kEncoderAPin), encoderChanged, CHANGE);
  attachInterrupt(digitalPinToInterrupt(config::kEncoderBPin), encoderChanged, CHANGE);

  Serial.begin(115200);
  Serial.println("# Output-shaft RPM; turn potentiometer to zero to arm.");
  Serial.println("ms,state,pot,requested_rpm,setpoint_rpm,raw_rpm,rpm,pwm,encoder_errors");
  lastControlUs = micros();
}

void loop() {
  const uint32_t nowUs = micros();
  const uint32_t elapsedUs = nowUs - lastControlUs;
  const uint32_t nowMs = millis();
  if (elapsedUs >= config::kControlPeriodUs) {
    lastControlUs = nowUs;
    control(nowMs, elapsedUs * 1.0e-6f);
  }
  if (nowMs - lastTelemetryMs >= config::kTelemetryPeriodMs) {
    lastTelemetryMs = nowMs;
    telemetry(nowMs);
  }
}
