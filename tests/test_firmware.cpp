// Include the actual firmware with fake Arduino I/O to exercise its interlocks.
#include <cassert>
#include <cstdio>
#include "Arduino.h"
#include "../src/main.cpp"

namespace fake {
int adc = 0;
int pwm = 0;
int pins[49]{};
int ledPin = -1;
uint8_t ledRed = 0, ledGreen = 0, ledBlue = 0;
unsigned ledWrites = 0;
uint32_t nowMs = 0;
}
FakeSerial Serial;

#if defined(MOTOR_TDISPLAY_S3)
namespace fake {
bool displayInitOk = true;
bool displayPublishOk = true;
unsigned displayPublishes = 0;
DashboardSnapshot lastDisplay;
}
bool beginTDisplayDashboard() {
  assert(fake::pwm == 0 && fake::pins[config::kStandbyPin] == LOW);
  return fake::displayInitOk;
}
bool publishTDisplayDashboard(const DashboardSnapshot& data) {
  ++fake::displayPublishes;
  fake::lastDisplay = data;
  return fake::displayPublishOk;
}
#endif

namespace {
void resetFirmware(bool eraseEeprom = true) {
  if (eraseEeprom) pidEeprom.erase();
  fake::adc = fake::pwm = 0;
  fake::nowMs = 0;
  fake::ledPin = -1;
  fake::ledRed = fake::ledGreen = fake::ledBlue = 0;
  fake::ledWrites = 0;
  for (int& pin : fake::pins) pin = 0;
  Serial = FakeSerial();
  state = State::WaitZero;
  statusLed = StatusLed();
  tuner = RelayTuner();
  pid.setTunings(config::kKp, config::kKi, config::kKd);
  encoderCount = invalidTransitions = previousEncoderState = 0;
  lastEncoderCount = encoderErrors = lastControlUs = lastTelemetryMs = 0;
  zeroSinceMs = noFeedbackSinceMs = tuneArmedMs = tuneEncoderErrors = 0;
  zeroTiming = noFeedbackTiming = tuneSawZero = false;
  potFraction = rawPotFraction = requestedRpm = setpointRpm = rawRpm = measuredRpm = 0;
  pendingMessage[0] = '\0';
  latestStatusMessage[0] = '\0';
#if defined(MOTOR_TDISPLAY_S3)
  dashboardReady = dashboardPublished = false;
  lastDashboardMs = 0;
  fake::displayPublishes = 0;
  fake::lastDisplay = DashboardSnapshot();
#endif
  setup();
}
void tick(float rpm = 0) {
  fake::nowMs += 20;
  const int32_t delta = static_cast<int32_t>(
      lroundf(rpm * config::kCountsPerOutputRev * 0.02f / 60));
  encoderCount += delta;
  control(fake::nowMs, 0.02f);
}
void send(char command) {
  Serial.input.assign(1, command);
  serialCommands(fake::nowMs);
}
void ready() {
  fake::adc = 0;
  for (int i = 0; i < 100; ++i) tick();
  assert(state == State::Ready);
}
void startTune() {
  ready();
  send('t');
  assert(state == State::TuneArmed && fake::pwm == 0);
  tick();  // Require a fresh zero observation after the serial command.
  fake::adc = 1000;
  for (int i = 0; i < 10 && state == State::TuneArmed; ++i) tick();
  assert(state == State::Autotune);
}
void assertStopped() {
  assert(fake::pwm == 0 && fake::pins[config::kStandbyPin] == LOW);
}

void assertGains(float kp, float ki, float kd) {
  const auto gains = pid.tunings();
  assert(gains.kp == kp && gains.ki == ki && gains.kd == kd);
}

void testStatusIndication() {
#if defined(MOTOR_TDISPLAY_S3)
  resetFirmware();
  assertStopped();
  assert(fake::ledWrites == 0 && fake::displayPublishes == 1);
  assert(fake::lastDisplay.state == State::WaitZero);
  ready();
  send('v');
  pendingMessage[0] = '\0';  // Serial has sent the line; screen must retain it.
  publishDashboard(fake::nowMs);
  assert(std::strstr(fake::lastDisplay.message, "active Kp="));
  const unsigned sent = fake::displayPublishes;
  publishDashboard(fake::nowMs + 99);
  assert(fake::displayPublishes == sent);
  state = State::Autotune;
  requestedRpm = 50;
  setpointRpm = 20;
  measuredRpm = 19;
  publishDashboard(fake::nowMs + 100);
  assert(fake::displayPublishes == sent + 1);
  assert(fake::lastDisplay.commandRpm == 20 && fake::lastDisplay.targetRpm == 20);
  assert(fake::lastDisplay.actualRpm == 19);
  updateStatusLed(fake::nowMs);
  assert(fake::ledWrites == 0);

  fake::displayInitOk = false;
  resetFirmware();
  assert(!dashboardReady && fake::displayPublishes == 0);
  assert(std::strstr(latestStatusMessage, "LCD unavailable"));
  ready();  // Display failure must not bypass or deadlock the normal interlocks.
  assert(state == State::Ready);
  fake::displayInitOk = true;
#else
  resetFirmware();
  assertStopped();
  assert(fake::ledPin == config::kStatusLedPin && fake::ledWrites == 1);
  const uint8_t level = config::kStatusLedBrightness;
  assert(fake::ledRed == level && fake::ledGreen == level / 2 && fake::ledBlue == 0);
  updateStatusLed(0);
  assert(fake::ledWrites == 1);  // Identical state/color does not resend an RMT frame.
  state = State::Ready;
  updateStatusLed(0);
  assert(fake::ledRed == 0 && fake::ledGreen == level && fake::ledBlue == 0);
  duty = 20;
  updateStatusLed(0);
  assert(fake::ledRed == 0 && fake::ledGreen == level && fake::ledBlue == level);
  state = State::NoFeedback;
  updateStatusLed(0);
  assert(fake::ledRed == level && fake::ledGreen == 0 && fake::ledBlue == 0);
  updateStatusLed(125);
  assert(fake::ledRed == 0 && fake::ledGreen == 0 && fake::ledBlue == 0);
  state = State::TuneArmed;
  updateStatusLed(0);
  assert(fake::ledRed == 0 && fake::ledGreen == 0 && fake::ledBlue == level);
  state = State::Autotune;
  updateStatusLed(0);
  assert(fake::ledRed == level && fake::ledGreen == 0 && fake::ledBlue == level);
  assertStopped();  // Updating indications never touches motor drive.
#endif
}

void testBootDefaultPersistence() {
  pidEeprom.erase();
  pidEeprom.onCommit = []() {
    assertStopped();
    assert(state == State::WaitZero);
  };
  resetFirmware(false);
  assert(Serial.output.find("Config.h defaults saved") != std::string::npos);
  assert(std::strstr(latestStatusMessage, "Config.h defaults saved"));
  assert(pidEeprom.commits == 1);
  assertStopped();
  Pid::Tunings stored{};
  assert(gainStore.load(stored) == GainStore::Result::Ok);
  assert(stored.kp == config::kKp && stored.ki == config::kKi && stored.kd == config::kKd);
  resetFirmware(false);
  assert(Serial.output.find("loaded from EEPROM") != std::string::npos);
  assert(pidEeprom.commits == 1);  // No rewrite on a valid subsequent boot.

  // Repair malformed records once, regardless of whether the CRC itself is valid.
  for (int fault = 0; fault < 3; ++fault) {
    GainStore::Record broken{};
    pidEeprom.get(0, broken);
    if (fault == 0) {
      broken.crc ^= 1;
    } else {
      if (fault == 1) broken.version = 99;
      if (fault == 2) broken.gains.kp = NAN;
      broken.crc = GainStore::checksum(broken);
    }
    std::memcpy(pidEeprom.flash.data(), &broken, sizeof(broken));
    const unsigned before = pidEeprom.commits;
    resetFirmware(false);
    assert(pidEeprom.commits == before + 1);
    assertGains(config::kKp, config::kKi, config::kKd);
    assert(gainStore.load(stored) == GainStore::Result::Ok);
    resetFirmware(false);
    assert(pidEeprom.commits == before + 1);
  }

  pidEeprom.erase();
  pidEeprom.beginOk = false;
  resetFirmware(false);
  assert(Serial.output.find("EEPROM unavailable") != std::string::npos);
  assert(pidEeprom.commits == 0);  // An unopened backend cannot be written.
  assertGains(config::kKp, config::kKi, config::kKd);
  assertStopped();

  pidEeprom.erase();
  pidEeprom.commitOk = false;
  pidEeprom.onCommit = []() { assertStopped(); };
  resetFirmware(false);
  assert(Serial.output.find("default save failed") != std::string::npos);
  assert(pidEeprom.commits == 1);
  assert(gainStore.load(stored) == GainStore::Result::Unavailable);
  assertGains(config::kKp, config::kKi, config::kKd);
  ready();
  assert(pidEeprom.commits == 1);  // Never retry flash writes in the control loop.
  pidEeprom.commitOk = true;
  resetFirmware(false);
  assert(Serial.output.find("Config.h defaults saved") != std::string::npos);
  assert(pidEeprom.commits == 2);
  resetFirmware(false);
  assert(pidEeprom.commits == 2);
}

void testPersistenceCommands() {
  resetFirmware();
  assert(Serial.output.find("EEPROM empty/invalid") != std::string::npos);
  const unsigned bootCommits = pidEeprom.commits;
  assert(bootCommits == 1);  // First boot initializes the previously empty record.
  send('s');
  assert(std::strstr(pendingMessage, "rejected"));
  assert(pidEeprom.commits == bootCommits);
  ready();
  send('r');
  assert(std::strstr(pendingMessage, "loaded/applied"));
  assertGains(config::kKp, config::kKi, config::kKd);

  ready();
  pid.setTunings(2.5f, 1.25f, 0.05f);
  send('v');
  assert(std::strstr(pendingMessage, "active Kp=2.5 Ki=1.25 Kd=0.05"));
  pidEeprom.onCommit = []() {
    assertStopped();
    assert(state == State::WaitZero);
  };
  send('s');
  assert(std::strstr(pendingMessage, "EEPROM saved"));
  assert(state == State::WaitZero);
  assertStopped();
  assert(pidEeprom.commits == bootCommits + 1);
  ready();
  send('s');
  assert(std::strstr(pendingMessage, "no write"));
  assert(pidEeprom.commits == bootCommits + 1);
  resetFirmware(false);  // Preserve simulated flash across restart.
  assert(Serial.output.find("loaded from EEPROM") != std::string::npos);
  assert(state == State::WaitZero);
  assertStopped();
  assertGains(2.5f, 1.25f, 0.05f);

  ready();
  send('d');
  assert(std::strstr(pendingMessage, "defaults active"));
  assertGains(config::kKp, config::kKi, config::kKd);
  assert(pidEeprom.commits == bootCommits + 1);  // Command d is still RAM-only.
  ready();
  send('r');
  assert(std::strstr(pendingMessage, "loaded/applied"));
  assertGains(2.5f, 1.25f, 0.05f);

  ready();
  fake::adc = 1500;
  for (int i = 0; i < 10; ++i) tick();
  const auto runningGains = pid.tunings();
  for (char command : {'s', 'r', 'd'}) {
    send(command);
    assert(std::strstr(pendingMessage, "rejected"));
    assertGains(runningGains.kp, runningGains.ki, runningGains.kd);
    assert(pidEeprom.commits == bootCommits + 1);
  }
  ready();
  tick(10);  // Zero command, but feedback still indicates shaft motion.
  send('r');
  assert(std::strstr(pendingMessage, "rejected"));
  ready();
  send('t');
  for (char command : {'s', 'r', 'd'}) {
    send(command);
    assert(std::strstr(pendingMessage, "rejected"));
    assert(state == State::TuneArmed);
  }
  send('a');
  startTune();
  for (char command : {'s', 'r', 'd'}) {
    send(command);
    assert(std::strstr(pendingMessage, "rejected"));
    assert(state == State::Autotune);
  }
  send('a');

  ready();
  pid.setTunings(4, 5, 0.2f);
  pidEeprom.commitOk = false;
  send('s');
  assert(std::strstr(pendingMessage, "commit failed"));
  assertGains(4, 5, 0.2f);
  assertStopped();
  ready();
  send('r');
  assert(std::strstr(pendingMessage, "unavailable"));
  assertGains(4, 5, 0.2f);
  pidEeprom.commitOk = true;
  resetFirmware(false);
  assertGains(2.5f, 1.25f, 0.05f);  // Failed save did not replace durable values.

  ready();
  send('d');
  ready();
  send('s');
  resetFirmware(false);
  assertGains(config::kKp, config::kKi, config::kKd);  // Persisted factory defaults.

  pidEeprom.flash[8] ^= 0x01;  // Corrupt the saved Kp without updating CRC.
  resetFirmware(false);
  assert(Serial.output.find("empty/invalid") != std::string::npos);
  assertGains(config::kKp, config::kKi, config::kKd);
  pidEeprom.beginOk = false;
  resetFirmware(false);
  assert(Serial.output.find("EEPROM unavailable") != std::string::npos);
  ready();
  send('d');  // Defaults remain usable even when storage initialization fails.
  assertGains(config::kKp, config::kKi, config::kKd);
}
}

int main() {
  resetFirmware();
  send('t');
  assert(state == State::WaitZero);
  startTune();
  tick();
  assert(fake::pwm == 130);
  fake::adc = 0;
  tick();
  assert(state == State::WaitZero);
  assertStopped();
  fake::adc = 1000;
  for (int i = 0; i < 100; ++i) tick();
  assert(state == State::WaitZero);  // No restart without a zero hold.
  assertStopped();

  resetFirmware();
  startTune();
  send('a');
  assert(state == State::WaitZero);
  assertStopped();

  resetFirmware();
  ready();
  send('t');
  fake::nowMs += config::kTuneArmTimeoutMs;
  control(fake::nowMs, 0.02f);
  assert(state == State::WaitZero);
  assertStopped();

  resetFirmware();
  startTune();
  for (int i = 0; i < 160 && state == State::Autotune; ++i) tick();
  assert(state == State::NoFeedback);
  assertStopped();

  resetFirmware();
  startTune();
  tick(config::kTuneMaxRpm + 10);
  assert(state == State::WaitZero);
  assertStopped();

  resetFirmware();
  startTune();
  ++invalidTransitions;
  tick();
  assert(state == State::WaitZero);
  assertStopped();

  resetFirmware();
  startTune();
  float rpm = 0;
  for (int i = 0; i < 3000 && state == State::Autotune; ++i) {
    rpm += (0.2f * fake::pwm - rpm) * (0.02f / 0.3f);
    tick(rpm);
  }
  assert(tuner.status() == RelayTuner::Status::Success);
  assert(state == State::WaitZero);
  assertStopped();
  Pid beforeApply = pid;
  assert(fabsf(beforeApply.update(10, 0, 0.02f) - 10.6f) < 0.001f);
  send('p');
  assert(std::strstr(pendingMessage, "rejected"));
  ready();
  send('g');
  assert(std::strstr(pendingMessage, "candidate Kp="));
  send('p');
  assert(std::strstr(pendingMessage, "applied in RAM"));
  assertStopped();
  Pid afterApply = pid;
  const auto& gains = tuner.gains();
  assert(fabsf(afterApply.update(1, 0, 0.02f) -
               (gains.kp + gains.ki * 0.02f)) < 0.001f);

  // Serial backpressure must not prevent a control update or zero-pot abort.
  startTune();
  fake::adc = 0;
  Serial.txSpace = 0;
  fake::nowMs += 20;
  loop();
  assert(state == State::WaitZero);
  assertStopped();
  testPersistenceCommands();
  testBootDefaultPersistence();
  testStatusIndication();
  std::puts("Firmware interlock tests passed");
}
