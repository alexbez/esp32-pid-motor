# ESP32 JGA25-370 PID speed controller

PlatformIO / Arduino firmware for a generic **ESP32 DevKit (classic ESP32)**,
a JGA25-370 12 V geared DC motor, and TB6612FNG channel A. A 10 kΩ potentiometer
commands **output-shaft RPM**, from stopped to a configurable limit. Rotation
is in one fixed direction; the encoder is on the motor shaft, before the 103:1
gearbox. No external software libraries are needed.

## Electrical limits — check before connecting

- Check your motor's **stall current at 12 V** against the actual driver board
  and its thermal limits. TB6612FNG is typically rated around **1.2 A continuous
  per channel**; the approximately 3.2 A peak rating is only for specified short
  pulses, not continuous operation. Some JGA25-370 variants exceed these limits.
  Use a suitably rated, current-limited driver if needed.
- TB6612 motor supply recommended range is approximately 2.5–13.5 V. A nominal
  12 V supply must stay in range, including regenerative transients; a “12 V”
  battery can exceed that range. Consult the IC and breakout documentation.
- Use a fused, current-limited motor supply and a physical motor-power cutoff.
  The software timeout is **not overcurrent, thermal, or personnel protection**.
- Never power the motor from the ESP32. Power the ESP32 via USB or a suitable
  regulator, not by applying 12 V to its 3V3/5V pins. Join the grounds.
- ESP32 GPIOs are **not 5 V tolerant**. Verify the encoder supply/output
  specification. Use level shifting for 5 V push-pull outputs. For open-collector
  outputs, pull A and B up to **3.3 V** (typically 4.7–10 kΩ); verify there are
  no onboard pullups to a higher voltage. Do not assume encoder wire colors.

## Wiring

Disconnect power while wiring.

| Connection | ESP32 / supply |
| --- | --- |
| TB6612 VCC (logic) | 3.3 V |
| TB6612 VM | Regulated, current-limited 12 V motor supply |
| TB6612 GND | Motor supply negative and ESP32 GND |
| TB6612 PWMA | GPIO25 |
| TB6612 AIN1 | GPIO26 |
| TB6612 AIN2 | GPIO27 |
| TB6612 STBY | GPIO14, with external 10 kΩ pulldown to GND |
| TB6612 AO1 / AO2 | Motor terminals |
| Encoder A / B | GPIO32 / GPIO33, 3.3 V-compatible signals only |
| Encoder VCC / GND | According to encoder specification / common GND |
| Potentiometer outer terminals | 3.3 V and GND |
| Potentiometer wiper | GPIO34 |

GPIO34 is ADC1, avoiding the classic ESP32 ADC2/Wi-Fi conflict. A roughly
100 nF capacitor from wiper to GND can reduce noise. Swap the pot outer terminals
if its direction is reversed. An optional 100 kΩ wiper-to-GND resistor gives a
disconnected wiper a defined low reading, but slightly changes its response.
This is not a safety-rated input circuit.

Use local ceramic bypassing and suitable bulk capacitance at VM (for example,
100 nF plus 100–470 µF, appropriately voltage-rated; follow the board datasheet).
Keep motor power wiring short, route encoder leads away from motor leads, and
consider motor suppression capacitors. Tie unused channel B inputs/PWM low;
leave its outputs disconnected. STBY is shared by both channels. Ensure the
breakout does not force STBY high against the ESP32/pulldown.

## Configure before running

Edit `include/Config.h`:

- `kEncoderCyclesPerMotorRev = 11` is an **unverified example**, not a known
  specification for every JGA25-370. Enter full cycles on one encoder channel
  per motor revolution. Both edges of both channels are counted (x4).
  If the datasheet specifies 44 total quadrature counts/revolution, enter 11,
  **not 44**. If it specifies 11 cycles/channel/revolution, enter 11.
- `kGearRatio = 103` represents motor revolutions/output revolution. Use the
  actual ratio if the manufacturer's nominal ratio is rounded.
- Output counts/revolution = cycles/motor revolution × 4 × gear ratio.
  With the example values: **4532 counts/output revolution**.
- `kMaxOutputRpm = 60` is only an initial commissioning ceiling. Set it below
  the achievable loaded output speed. The pot does not command motor-shaft RPM.
- Set `kEncoderSign` so the selected motor direction measures **positive RPM**.
  `kReverseMotorWires` reverses the drive direction; recheck encoder polarity
  after changing it. Alternatively swap A/B or swap the motor leads.

## Build, upload, monitor

From this directory, with PlatformIO Core installed:

```sh
pio run
pio run --target upload
pio device monitor --baud 115200
```

The default environment is `esp32dev`; change the board and wiring for your
actual module. This project pins `espressif32@6.9.0` (Arduino-ESP32 2.x LEDC API).
It is not an ESP32-C3/S3 pinout. To choose a serial port, use `pio device list`
and add `--upload-port /dev/cu.YOUR_PORT` or `--port /dev/cu.YOUR_PORT` as appropriate.
Opening the serial monitor can reset some boards, requiring the zero-pot interlock
to be satisfied again.

## Operation and commissioning

1. Secure the motor with its load disconnected and output shaft clear. Start
   with a low current limit and have the physical cutoff within reach.
2. At boot, PWM is zero and STBY is low. `WAIT_ZERO` requires holding the pot
   in its bottom 3% for 500 ms; then the state becomes `READY`. A high pot at
   startup cannot immediately command motion.
3. Raise the pot slightly. Verify positive reported RPM. If it is negative,
   return the pot to zero and correct `kEncoderSign` before proceeding. Incorrect
   feedback polarity can drive PWM to full scale.
4. Check encoder scaling against a tachometer using the calibration procedure
   below. RPM is:
   `delta_counts * 60 / (4532 * elapsed_seconds)` with the example parameters.
   Increasing `encoder_errors` indicates invalid sampled A/B transitions:
   inspect noise, connections, signal levels, or interrupt-rate limits. Zero
   errors does not guarantee no missed complete cycles.
5. Tune the gains on your motor/load before increasing the speed ceiling.
   If high PWM and a setpoint of at least 5 RPM coincide with measured speed
   below 1 RPM for 3 seconds, the driver coasts off and latches `NO_FEEDBACK`.
   A reversed encoder can also trigger this fault. Return the pot to zero for
   500 ms to clear it, after checking the cause.

Control runs nominally every 20 ms, using actual elapsed time. Encoder feedback
and the pot are low-pass filtered; nonzero setpoints ramp at 30 RPM/s. Turning
the raw pot into the zero region stops drive on the next control update,
bypassing the filtered command and resetting PID. Stop means **coast**, not
holding torque or an instantaneous mechanical stop. External STBY pulldown
keeps the driver disabled while ESP32 pins are floating during boot/reset.

The timeout only detects sustained low/negative speed under the stated
conditions. It does not cover all stalls, encoder faults, MCU hangs, or
overcurrent events. Small setpoints may not overcome friction; high setpoints
may be unreachable. Motor drive remains open-loop with respect to current.

## Hardware calibration procedure

The steps below are a bench procedure, **not recorded calibration results**.
Do not assume the example encoder resolution, speed ceiling, or PID gains
match your particular motor.

### 1. Prepare and check the electrical interface

- Have a multimeter, current-limited supply, independent optical tachometer
  (or a timed video of a marked output shaft), and physical power cutoff ready.
  A logic analyzer or oscilloscope is useful for checking encoder signals.
- With all power disconnected, verify the wiring and common ground. Confirm the
  motor's documented stall current is compatible with the driver; do not
  deliberately stall the shaft to find it. Set the supply current limit within
  the motor/driver/board ratings. If that limit prevents reliable starting, do
  not simply raise it beyond the driver rating.
- Keep VM disconnected initially. Power the ESP32 and encoder from suitable
  supplies. Verify encoder A/B high levels at the ESP32 never exceed 3.3 V.
  Check STBY is low during boot and while `WAIT_ZERO` is displayed. Use the
  documented encoder supply voltage, which need not equal its output logic level.

### 2. Check the potentiometer and startup interlock

1. With motor power still disconnected, open the 115200-baud monitor. Sweep the
   pot slowly and allow about one second for the filtered `pot` column to settle.
   It should rise monotonically from near 0 to near 1. The classic ESP32 ADC is
   not a precision voltmeter and may saturate before the pot reaches its end.
2. Confirm the minimum position reads comfortably below `kPotZeroThreshold`
   (default 0.03). Above that deadband, the requested speed is
   `kMaxOutputRpm * (pot - kPotZeroThreshold) / (1 - kPotZeroThreshold)`.
   Around `pot = 0.515`, the default requested speed is approximately 30 RPM.
3. If the minimum cannot reach zero, inspect the ground/wiper wiring and noise
   first. Only adjust `kPotZeroThreshold` after measuring repeatable endpoint
   noise; increasing it enlarges the zero-speed region. The firmware has no
   adjustable ADC endpoint calibration or automatic endpoint learning.
4. Reset with the pot high: the state must stay `WAIT_ZERO` and PWM must remain
   zero. Turn it fully down and hold until `READY` appears (500 ms after the
   filtered value also enters the deadband).

### 3. Verify direction and encoder convention

1. Determine cycles/revolution from the encoder datasheet first. Distinguish
   one-channel cycles, one-channel edges, and all-channel x4 counts. Enter
   **one-channel full cycles per motor revolution** in
   `kEncoderCyclesPerMotorRev`; keep `kQuadratureMultiplier = 4`.
2. If checking with an external counter, count all A/B edges for a known number
   of output revolutions. Keep VM disconnected but the encoder powered. Only
   turn an accessible shaft if the gearbox manufacturer permits it; never force
   a gearbox to back-drive. For `N` output revolutions and `C` x4 counts,
   `counts_per_output_rev = abs(C) / N` and
   `cycles_per_motor_rev = abs(C) / (4 * kGearRatio * N)`.
   The current serial format does not expose a cumulative encoder count; use
   an external counter for this method.
3. Power down before connecting VM. Secure the unloaded motor, apply a
   current-limited supply, arm at zero, and raise the pot just enough to run
   briefly. Verify `raw_rpm` and then filtered `rpm` are positive. If negative,
   stop immediately and change `kEncoderSign` or swap encoder A/B with power off.
   Rebuild/upload after changing configuration.
4. Confirm `encoder_errors` does not keep increasing during steady operation.
   If it does, resolve signal integrity or sampling problems before tuning.
   Do not compensate for missed pulses by changing the encoder resolution.

### 4. Calibrate output-shaft RPM against an independent reference

1. Measure the **gearbox output shaft**, not the motor shaft. At a modest stable
   speed, compare a 5–10 second average of telemetry `rpm` with the tachometer.
   For a video/manual reference, use several complete turns:
   `reference_rpm = 60 * output_revolutions / elapsed_seconds`.
2. If the discrepancy is repeatable, first check x4 interpretation, the true
   gear ratio, tachometer markings/settings, and pulse loss. A factor-of-four
   discrepancy usually indicates a cycle/count convention error.
3. With reliable pulses and reference readings, the scale correction is
   `new_counts_per_output_rev = old_counts_per_output_rev * reported_rpm / reference_rpm`.
   For example, reported 50 RPM versus measured 40 RPM means the configured
   counts/revolution must increase by a factor of 1.25.
4. `kCountsPerOutputRev` is derived, so apply that factor to
   `kEncoderCyclesPerMotorRev` with `kGearRatio` fixed, or correct the documented
   gear ratio if it was wrong. A fractional encoder-cycle value used this way
   is an **effective calibration factor**, not a physical encoder specification.
   Do not change both values for the same correction. Stop, rebuild, upload,
   and repeat the measurement after any change.
5. Repeat at three reachable speeds, away from the friction-dominated minimum
   and PWM saturation. As an initial acceptance goal, aim for agreement within
   5% or the reference instrument's uncertainty, whichever is larger. A ratio
   that varies strongly with speed suggests noise, missed pulses, or a poor
   reference rather than a single scale-factor error.

### 5. Establish the operating range and tune

Start with `kKi = 0`, `kKd = 0`, and modest proportional gain as described below.
Find the lowest repeatable running speed without lingering in a stalled state.
Raise the command gradually while watching measured RPM, PWM, supply current,
and driver temperature; stop if ratings are approached or oscillation develops.
Do not use prolonged PWM saturation as a calibration method.

Choose `kMaxOutputRpm` below the highest speed sustainable with the intended
load, leaving control headroom (for example, 10–20% below the measured
sustainable limit). Keep within motor and mechanism ratings. Add integral gain
gradually, then compare low/mid/high reachable commands after each has settled
for at least five seconds. Record steady error, oscillation, and settling time.
Use only a controlled, safe load change; never grab or block the shaft by hand.

### 6. Verify stop and fault behavior

- At a modest speed, turn the pot fully down. PWM should become zero on the
  next nominal 20 ms control update and STBY should go low; allow for mechanical
  coasting. Confirm there is no unexpected restart while the pot remains zero.
- Test the missing-feedback logic **without driving a stalled motor**: power
  everything off, disconnect VM and isolate the motor leads, then power only
  the ESP32/encoder. With the shaft stationary, arm at zero and command a
  speed above 5 RPM. Once setpoint is at least 5 RPM and PWM reaches 100,
  `NO_FEEDBACK` should latch after three continuous seconds below 1 measured
  RPM. Total time from moving the pot can be longer because of the ramp and PID.
  Confirm PWM returns to zero, the fault stays latched with the pot high, and
  holding zero clears it. This checks logic only, not electrical power cutoff.
- Power down before restoring motor wiring. Repeat the high-pot reset check
  with the motor secured and the physical cutoff ready; then recheck normal
  low-speed operation.

### 7. Keep a calibration record

Record the motor/encoder part numbers, board version, supply voltage and current
limit, load, encoder convention, effective counts/output revolution, gear ratio,
polarity, pot endpoint readings, maximum RPM, PID gains, and firmware commit.
Keep the reference RPM versus telemetry results at each test point, error-count
changes, and pass/fail results for startup, stop, and fault checks. Save these
alongside your hardware records; no hardware measurements have been performed
or filled in by this project.

## PID tuning

The controller outputs PWM counts 0–255 at 20 kHz. Error units are output RPM;
`Kp` is PWM/RPM, `Ki` is PWM/(RPM·s), and `Kd` is PWM·s/RPM.
The starting gains (1.0, 3.0, 0.0) are not guaranteed stable for your mechanism.

Start with `Ki = 0` and `Kd = 0`, increase `Kp` gradually until speed follows
without sustained oscillation, then introduce `Ki` slowly to remove steady
error. Leave `Kd` at zero unless needed; encoder quantization/noise can make
derivative action counterproductive. Conditional integration prevents windup
in saturation; derivative is on measurement to avoid setpoint kick. For slow
speeds, longer measurement windows or encoder-period measurement may be needed.
Commissioning changes to fault thresholds must not replace current limiting.

## Serial telemetry

CSV at 115200 baud, nominally 10 Hz:

```csv
ms,state,pot,requested_rpm,setpoint_rpm,raw_rpm,rpm,pwm,encoder_errors
```

`pot` is the filtered ADC fraction, `requested_rpm` the pot command,
`setpoint_rpm` the ramped PID target, `raw_rpm` the unfiltered measured speed,
`rpm` the filtered feedback, and `encoder_errors` the cumulative invalid
quadrature transition count. All RPM values refer to the output shaft.
`READY` includes both idle and running. Samples are dropped if the serial TX
buffer lacks room, so serial output does not intentionally block the control loop.

## Host-side PID tests

Requires a C++11 compiler; no ESP32 hardware is needed:

```sh
c++ -std=c++11 -Wall -Wextra -Werror -Iinclude tests/test_pid.cpp -o /tmp/esp32-pid-test
/tmp/esp32-pid-test
```

These check PID arithmetic, time scaling, saturation, anti-windup, derivative
behavior, invalid input handling, and reset. They do not test the wiring,
interrupt timing, ADC behavior, physical motor response, or fault-state machine.
