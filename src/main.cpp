#include <Arduino.h>
#include <EEPROM.h>
#include <driver/gpio.h>
#if !defined(MOTOR_TDISPLAY_S3)
#include <esp32-hal-rgb-led.h>
#endif

#include "Config.h"
#include "Pid.h"
#include "PidStore.h"
#include "RelayTuner.h"
#include "StatusLed.h"
#if defined(MOTOR_TDISPLAY_S3)
#include "TDisplayDashboard.h"
#endif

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

State state = State::WaitZero;
StatusLed statusLed;
Pid pid(config::kKp, config::kKi, config::kKd, 0.0f, config::kMaxDuty);
EEPROMClass pidEeprom("motor_pid");
using GainStore = PidStore<EEPROMClass>;
GainStore gainStore(pidEeprom);
RelayTuner tuner;
char pendingMessage[128]{};
char latestStatusMessage[128]{};
#if defined(MOTOR_TDISPLAY_S3)
bool dashboardReady = false;
bool dashboardPublished = false;
uint32_t lastDashboardMs = 0;
#endif
uint32_t tuneArmedMs = 0;
uint32_t tuneEncoderErrors = 0;
bool tuneSawZero = false;
uint32_t lastControlUs = 0;
uint32_t lastTelemetryMs = 0;
uint32_t lastEncoderCount = 0;
uint32_t encoderErrors = 0;
uint32_t zeroSinceMs = 0;
uint32_t noFeedbackSinceMs = 0;
bool zeroTiming = false;
bool noFeedbackTiming = false;
float potFraction = 0.0f;
float rawPotFraction = 0.0f;
float requestedRpm = 0.0f;
float setpointRpm = 0.0f;
float rawRpm = 0.0f;
float measuredRpm = 0.0f;
int duty = 0;

void updateStatusLed(uint32_t nowMs) {
#if defined(MOTOR_TDISPLAY_S3)
  (void)nowMs;  // GPIO38 is the LCD backlight; never emit RGB data on this target.
#else
  if (!config::kStatusLedEnabled) return;
  statusLed.update(state, duty > 0, nowMs, config::kStatusLedBrightness,
                   [](RgbColor color) {
                     // One short blocking RMT frame, only when the color changes.
                     neopixelWrite(config::kStatusLedPin, color.red, color.green, color.blue);
                   });
#endif
}

void publishDashboard(uint32_t nowMs) {
#if defined(MOTOR_TDISPLAY_S3)
  if (!dashboardReady ||
      (dashboardPublished && nowMs - lastDashboardMs < config::kDisplayPeriodMs)) return;
  DashboardSnapshot data;
  data.nowMs = nowMs;
  data.state = state;
  data.gains = pid.tunings();
  data.commandRpm = state == State::Autotune ? setpointRpm : requestedRpm;
  data.targetRpm = setpointRpm;
  data.actualRpm = measuredRpm;
  data.maxRpm = config::kMaxOutputRpm;
  data.pwm = duty;
  snprintf(data.message, sizeof(data.message), "%s", latestStatusMessage);
  publishTDisplayDashboard(data);  // Depth-one overwrite; never wait for rendering.
  dashboardPublished = true;
  lastDashboardMs = nowMs;
#else
  (void)nowMs;
#endif
}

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
    case State::TuneArmed: return "TUNE_ARMED";
    case State::Autotune: return "AUTOTUNE";
  }
  return "UNKNOWN";
}

void rememberStatusMessage(const char* message) {
  snprintf(latestStatusMessage, sizeof(latestStatusMessage), "%s", message);
  const size_t length = strlen(latestStatusMessage);
  if (length && latestStatusMessage[length - 1] == '\n') {
    latestStatusMessage[length - 1] = '\0';
  }
}

void queueMessage(const char* message) {
  snprintf(pendingMessage, sizeof(pendingMessage), "# %s\n", message);
  rememberStatusMessage(pendingMessage);
}

void reportActiveGains(const char* label) {
  const auto gains = pid.tunings();
  snprintf(pendingMessage, sizeof(pendingMessage), "# %s Kp=%.6g Ki=%.6g Kd=%.6g\n",
           label, gains.kp, gains.ki, gains.kd);
  rememberStatusMessage(pendingMessage);
}

const char* loadBootGains() {
  pid.setTunings(config::kKp, config::kKi, config::kKd);
  if (!gainStore.begin()) return "# EEPROM unavailable; using Config.h defaults";
  Pid::Tunings saved{};
  if (gainStore.load(saved) != GainStore::Result::Ok) {
    // Startup runs with STBY low. Initialize an unusable record once, not every loop.
    const auto result = gainStore.save(pid.tunings());
    if (result == GainStore::Result::Ok || result == GainStore::Result::Unchanged) {
      return "# EEPROM empty/invalid; Config.h defaults saved";
    }
    return "# EEPROM empty/invalid; default save failed; using defaults in RAM";
  }
  pid.setTunings(saved.kp, saved.ki, saved.kd);
  return "# PID gains loaded from EEPROM";
}

void reportGains() {
  if (tuner.status() != RelayTuner::Status::Success) {
    snprintf(pendingMessage, sizeof(pendingMessage), "# tune_result=%s; no candidate gains\n",
             tuner.reason());
    rememberStatusMessage(pendingMessage);
    return;
  }
  const auto& gains = tuner.gains();
  snprintf(pendingMessage, sizeof(pendingMessage),
           "# candidate Kp=%.6g Ki=%.6g Kd=%.6g Ku=%.6g Tu_s=%.6g; p=apply_RAM\n",
           gains.kp, gains.ki, gains.kd, gains.ku, gains.periodS);
  rememberStatusMessage(pendingMessage);
}

void endTuning(const char* reason) {
  tuner.abort();  // Successful results remain available.
  stopMotor();
  state = State::WaitZero;
  zeroTiming = false;
  queueMessage(reason);
}

bool potAtZero() {
  return rawPotFraction <= config::kPotZeroThreshold &&
         potFraction <= config::kPotZeroThreshold;
}

bool stoppedForCommand() {
  return state == State::Ready && potAtZero() && duty == 0 &&
         fabsf(measuredRpm) < 1.0f && fabsf(rawRpm) < 1.0f;
}

void serialCommands(uint32_t nowMs) {
  // Bounded work per loop; commands are single characters, CR/LF are ignored.
  if (!Serial.available()) return;
  const char command = static_cast<char>(Serial.read());
  switch (command) {
    case 't':
      if (!stoppedForCommand()) {
        queueMessage("t rejected: need READY, pot zero, and stopped shaft");
        break;
      }
      tuner = RelayTuner();  // Invalidate any earlier candidate before a new run.
      stopMotor();
      state = State::TuneArmed;
      tuneArmedMs = nowMs;
      tuneSawZero = false;
      queueMessage("TUNE_ARMED: keep zero briefly, then raise pot above 5%; a=abort");
      break;
    case 'a':
      // Also stops ordinary PID operation; raising the pot cannot instantly restart.
      endTuning("aborted/stopped; return pot to zero to rearm");
      break;
    case 'g':
      reportGains();
      break;
    case 'p':
      if (!stoppedForCommand() || tuner.status() != RelayTuner::Status::Success) {
        queueMessage("p rejected: need successful candidate, READY, pot zero, stopped shaft");
        break;
      }
      if (pid.setTunings(tuner.gains().kp, tuner.gains().ki, tuner.gains().kd)) {
        queueMessage("candidate gains applied in RAM; s=save EEPROM, v=active gains");
      }
      break;
    case 'v':
      reportActiveGains("active");
      break;
    case 's':
    case 'r':
    case 'd': {
      if (!stoppedForCommand()) {
        queueMessage("s/r/d rejected: need READY, pot zero, and stopped shaft");
        break;
      }
      // Flash access may block. Never do it while driving, or resume on a high pot.
      stopMotor();
      state = State::WaitZero;
      zeroTiming = false;
      if (command == 'd') {
        pid.setTunings(config::kKp, config::kKi, config::kKd);
        reportActiveGains("Config.h defaults active (RAM only); s=save;");
      } else if (command == 'r') {
        Pid::Tunings saved{};
        const auto result = gainStore.load(saved);
        if (result == GainStore::Result::Ok) {
          pid.setTunings(saved.kp, saved.ki, saved.kd);
          reportActiveGains("EEPROM loaded/applied;");
        } else {
          queueMessage(result == GainStore::Result::Unavailable
                           ? "EEPROM unavailable; active gains unchanged; reboot to retry"
                           : "EEPROM empty/invalid; active gains unchanged");
        }
      } else {
        const auto result = gainStore.save(pid.tunings());
        if (result == GainStore::Result::Ok || result == GainStore::Result::Unchanged) {
          reportActiveGains(result == GainStore::Result::Ok
                                ? "EEPROM saved;"
                                : "EEPROM unchanged (no write);");
        } else {
          queueMessage(result == GainStore::Result::WriteFailed
                           ? "EEPROM commit failed; active gains unchanged; reboot to retry"
                           : result == GainStore::Result::Unavailable
                                 ? "EEPROM unavailable; active gains unchanged; reboot to retry"
                                 : "invalid active gains; EEPROM not written");
        }
      }
      break;
    }
    case '?':
      queueMessage("t=arm,a=stop,g=candidate,p=apply_RAM,v=active,s=save_EEPROM,r=load,d=defaults");
      break;
    case '\r':
    case '\n':
    case ' ':
      break;
    default:
      queueMessage("unknown command; ?=help");
      break;
  }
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

  rawPotFraction = analogRead(config::kPotPin) / 4095.0f;
  potFraction += dt / (config::kPotFilterTimeConstantS + dt) *
                 (rawPotFraction - potFraction);
  // A raw zero reading bypasses the filter for a prompt software stop.
  const bool atZero = potAtZero();
  requestedRpm = potFraction <= config::kPotZeroThreshold
                     ? 0.0f
                     : (potFraction - config::kPotZeroThreshold) /
                           (1.0f - config::kPotZeroThreshold) * config::kMaxOutputRpm;

  if (state == State::TuneArmed) {
    stopMotor();
    if (nowMs - tuneArmedMs >= config::kTuneArmTimeoutMs) {
      endTuning("tune arm timeout; return pot to zero");
    } else if (atZero) {
      tuneSawZero = true;
    } else if (tuneSawZero && rawPotFraction > config::kPotZeroThreshold + 0.02f &&
               potFraction > config::kPotZeroThreshold + 0.02f) {
      const float speedLimit = fminf(config::kTuneMaxRpm, config::kMaxOutputRpm);
      const RelayTuner::Settings settings{
          config::kTuneTargetRpm, config::kTuneBiasPwm, config::kTuneStepPwm,
          config::kTuneHysteresisRpm, speedLimit, config::kTuneTimeoutS};
      if (!tuner.start(settings)) {
        endTuning("tune invalid_settings; check Config.h");
      } else {
        state = State::Autotune;
        tuneEncoderErrors = encoderErrors;
        queueMessage("AUTOTUNE at fixed Config.h target; zero pot or a aborts");
      }
    }
    return;
  }

  if (state != State::Ready && state != State::Autotune) {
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

  if (rawPotFraction <= config::kPotZeroThreshold || requestedRpm <= 0.0f) {
    if (state == State::Autotune) {
      endTuning("tune aborted by zero pot");
      return;
    }
    stopMotor();
    return;
  }
  if (state == State::Autotune) {
    const float speedLimit = fminf(config::kTuneMaxRpm, config::kMaxOutputRpm);
    if (rawRpm > speedLimit || rawRpm < -1.0f || encoderErrors != tuneEncoderErrors) {
      endTuning("tune aborted: raw speed limit, reversed encoder, or encoder errors");
      return;
    }
    setpointRpm = config::kTuneTargetRpm;
    duty = static_cast<int>(lroundf(tuner.update(measuredRpm, dt)));
    if (tuner.status() == RelayTuner::Status::Success) {
      endTuning("tune success; return pot to zero, g=report gains, p=apply_RAM");
      return;
    }
    if (tuner.status() != RelayTuner::Status::Running) {
      endTuning(tuner.reason());
      return;
    }
  } else {
    const float maxStep = config::kSetpointRampRpmPerS * dt;
    setpointRpm += constrain(requestedRpm - setpointRpm, -maxStep, maxStep);
    duty = static_cast<int>(lroundf(pid.update(setpointRpm, measuredRpm, dt)));
  }

  // Negative feedback also trips: check encoder polarity during commissioning.
  const bool missingFeedback =
      (state == State::Autotune ? duty > 0 : duty >= config::kNoFeedbackMinDuty) &&
      (state == State::Autotune || setpointRpm >= config::kNoFeedbackMinSetpointRpm) &&
      measuredRpm < config::kNoFeedbackMinMeasuredRpm;
  if (missingFeedback) {
    if (!noFeedbackTiming) {
      noFeedbackSinceMs = nowMs;
      noFeedbackTiming = true;
    }
    if (nowMs - noFeedbackSinceMs >= config::kNoFeedbackTimeoutMs) {
      tuner.abort();
      state = State::NoFeedback;
      zeroTiming = false;
      stopMotor();
      queueMessage("NO_FEEDBACK; check wiring/load, then return pot to zero");
      return;
    }
  } else {
    noFeedbackTiming = false;
  }
  driveMotor(duty);
}

void telemetry(uint32_t nowMs) {
  if (pendingMessage[0]) return;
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
  updateStatusLed(millis());  // Initialize RGB only after disabling motor drive.

  // Storage initialization/loading happens with STBY low, before encoder interrupts.
  const char* bootGainMessage = loadBootGains();
  rememberStatusMessage(bootGainMessage);
#if defined(MOTOR_TDISPLAY_S3)
  dashboardReady = beginTDisplayDashboard();  // Startup delays happen while stopped.
#endif

  pinMode(config::kPotPin, INPUT);
  analogReadResolution(12);
  analogSetPinAttenuation(config::kPotPin, ADC_11db);
  rawPotFraction = potFraction = analogRead(config::kPotPin) / 4095.0f;

  pinMode(config::kEncoderAPin, INPUT_PULLUP);
  pinMode(config::kEncoderBPin, INPUT_PULLUP);
  previousEncoderState = (digitalRead(config::kEncoderAPin) << 1) |
                         digitalRead(config::kEncoderBPin);
  attachInterrupt(digitalPinToInterrupt(config::kEncoderAPin), encoderChanged, CHANGE);
  attachInterrupt(digitalPinToInterrupt(config::kEncoderBPin), encoderChanged, CHANGE);

  Serial.begin(115200);
  Serial.println(bootGainMessage);
  Serial.println("# Output-shaft RPM; turn potentiometer to zero to arm.");
  Serial.println("# ?=commands; s=save EEPROM; r=load EEPROM; d=defaults; v=active gains");
  Serial.println("ms,state,pot,requested_rpm,setpoint_rpm,raw_rpm,rpm,pwm,encoder_errors");
#if defined(MOTOR_TDISPLAY_S3)
  if (!dashboardReady) queueMessage("LCD unavailable; controller active, use Serial status");
#endif
  publishDashboard(millis());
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
  serialCommands(nowMs);
  updateStatusLed(nowMs);
  publishDashboard(millis());
  if (pendingMessage[0]) {
    const size_t length = strlen(pendingMessage);
    if (Serial.availableForWrite() >= static_cast<int>(length)) {
      Serial.write(reinterpret_cast<const uint8_t*>(pendingMessage), length);
      pendingMessage[0] = '\0';
    }
  }
  if (nowMs - lastTelemetryMs >= config::kTelemetryPeriodMs) {
    lastTelemetryMs = nowMs;
    telemetry(nowMs);
  }
}
