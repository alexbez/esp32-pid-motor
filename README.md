# ESP32 JGA25-370 PID speed controller

PlatformIO / Arduino firmware for a **classic ESP32 DevKit with an external
ST7735 TFT**, **ESP32-S3-DevKitC-1**, or **LilyGO T-Display S3**.
It controls a JGA25-370 12 V geared DC motor through TB6612FNG channel A.
A 10 kΩ potentiometer
commands **output-shaft RPM**, from stopped to a configurable limit. Rotation
is in one fixed direction; the encoder is on the motor shaft, before the 103:1
gearbox. DevKitC-1 uses its onboard RGB LED for status; both TFT targets use
their screens for status, live speed traces, and PID/command readouts.
DevKitC-1 needs no external libraries; the LCD targets use pinned TFT_eSPI.

An optional **supervised PID autotune** mode can identify candidate gains using
a bounded two-level PWM experiment. It is explicitly armed over Serial and never
starts at boot or automatically changes your active PID gains.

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

## Supported boards and migration from classic ESP32

| Environment | Controller and status display |
| --- | --- |
| `esp32-s3-devkitc-1` (default) | S3 DevKitC-1, native USB, onboard RGB |
| `esp32-s3-devkitc-1-uart` | S3 DevKitC-1, USB-to-UART bridge, onboard RGB |
| `lilygo-t-display-s3` | Standard T-Display S3, onboard 320×170 landscape LCD |
| `esp32-st7735` | Classic ESP32-WROOM-32 DevKit, external 128×160 ST7735/ST7735S SPI TFT |

The **default** PlatformIO board profile is `esp32-s3-devkitc-1`: **8 MB Quad-SPI flash,
PSRAM disabled** (N8 profile). Match the flash/memory settings to your actual
module before flashing; this does not configure every ESP32-S3 board or
Octal-flash/PSRAM variant automatically. DevKitC-1 firmware does not require PSRAM.

The default RGB pin is **GPIO38 for DevKitC-1 v1.1**. The original v1.0 board
uses **GPIO48**: change `kStatusLedPin` in `include/Config.h` for that revision.
Other S3 boards/clones may have different RGB wiring or no addressable LED;
check the schematic, change the pin, or set `kStatusLedEnabled = false`.
There is no LED-pin autodetection. See
[Espressif's board/revision guide](https://documentation.espressif.com/projects/esp-dev-kits/en/latest/esp32s3/esp32-s3-devkitc-1/user_guide_v1.1.html).

**Rewire from the old classic-ESP32 version using the table below.** The old
GPIO25/26/27/32/33/34 assignments must not be reused blindly: the S3 has different
ADC and flash/PSRAM restrictions. The new map avoids strapping pins, flash/PSRAM,
native USB GPIO19/20, UART0 GPIO43/44, and the RGB LED pin.

Recheck pot endpoints, encoder polarity, RPM calibration, and PID behavior after
changing boards. Saved gains stay on the old board's flash; they are not copied
by uploading firmware to a new board. Use validated compiled defaults or retune
on the new hardware.

The separate `lilygo-t-display-s3` target supports the standard non-touch
**1.9-inch 170×320 ST7789 T-Display S3**, with 16 MB flash and 8 MB OPI PSRAM.
It has a different motor pin map and uses the LCD instead of RGB. See the
dedicated LilyGO section below. This is **not** a target for T-Display AMOLED,
Pro, MIDI, or touch controls.

The `esp32-st7735` environment is for a **classic ESP32**, not S3. It uses the
`esp32dev` profile (4 MB flash, no PSRAM required) and its own motor and SPI
pin map. See the external-TFT section below before connecting either device.

## Wiring

Disconnect power while wiring. This table is for **S3 DevKitC-1 only**; use the
dedicated LilyGO or external-ST7735 tables below for those targets.

| Connection | DevKitC-1 / supply |
| --- | --- |
| TB6612 VCC (logic) | 3.3 V |
| TB6612 VM | Regulated, current-limited 12 V motor supply |
| TB6612 GND | Motor supply negative and ESP32 GND |
| TB6612 PWMA | GPIO7 |
| TB6612 AIN1 | GPIO15 |
| TB6612 AIN2 | GPIO16 |
| TB6612 STBY | GPIO17, with external 10 kΩ pulldown to GND |
| TB6612 AO1 / AO2 | Motor terminals |
| Encoder A / B | GPIO5 / GPIO6, 3.3 V-compatible signals only |
| Encoder VCC / GND | According to encoder specification / common GND |
| Potentiometer outer terminals | 3.3 V and GND |
| Potentiometer wiper | GPIO4 (ADC1_CH3) |
| Onboard RGB LED data | GPIO38 (v1.1), or configure GPIO48 for v1.0; no external wire |

GPIO4 is an ESP32-S3 ADC1 input. A roughly 100 nF capacitor from wiper to GND
can reduce noise. Swap the pot outer terminals
if its direction is reversed. An optional 100 kΩ wiper-to-GND resistor gives a
disconnected wiper a defined low reading, but slightly changes its response.
This is not a safety-rated input circuit.

Use local ceramic bypassing and suitable bulk capacitance at VM (for example,
100 nF plus 100–470 µF, appropriately voltage-rated; follow the board datasheet).
Keep motor power wiring short, route encoder leads away from motor leads, and
consider motor suppression capacitors. Tie unused channel B inputs/PWM low;
leave its outputs disconnected. STBY is shared by both channels. Ensure the
breakout does not force STBY high against the ESP32/pulldown.

## DC motor and encoder wire colors

The JGA25-370 encoder motor usually has **six leads**: two for the brushed motor
and four for the encoder (VCC, GND, A, B). **Colors are not standardized.**
The table below is a common example, not a verified pinout for your particular
motor. The 12 V rating and 103:1 gearbox ratio do not identify the harness wiring.
Confirm the seller's diagram and encoder PCB markings before connecting power.

| Example wire color | Function in this common scheme | Project connection |
| --- | --- | --- |
| Red | Motor M1 / nominal motor + | TB6612 AO1 |
| White | Motor M2 / nominal motor − | TB6612 AO2, **not directly to GND** |
| Blue | Encoder VCC | Regulated encoder supply; use 3.3 V only if the encoder supports it |
| Black | Encoder GND | Common ESP32 / TB6612 / supply ground |
| Yellow | Encoder signal; assign to A/C1 for this example | Encoder A: LilyGO GPIO2, S3 DevKitC-1 GPIO5, classic ESP32/ST7735 GPIO32 |
| Green | Other encoder signal; assign to B/C2 for this example | Encoder B: LilyGO GPIO10, S3 DevKitC-1 GPIO6, classic ESP32/ST7735 GPIO33 |

Yellow/green A/B naming can be reversed in a supplier's diagram. Once the two
signal leads are positively identified, exchanging A and B changes the measured
direction, not the encoder supply polarity. Check that the selected forward
motor direction produces positive RPM, as described in calibration.

**Important variant example:** another published JGA25-370 harness uses
**black for encoder VCC and blue for encoder GND**, rather than the blue-VCC /
black-GND scheme above. Other motor harnesses can also use black as a motor
lead. Never infer that a black wire is ground, or that a white wire is a motor
lead, without checking the actual assembly.

Reference examples illustrating the disagreement:

- [Agarwal JGA25-370 wiring](https://www.agarwalelectronics.com/product/jga25-370-25ga370-micro-metal-gear-motor/):
  red/white motor, blue encoder VCC, black encoder GND, yellow/green signals.
- [WAVGAT JGA25-370 wiring](https://wavgat.com/product/jga25-370-dc-gear-motor-12v-170rpm-25mm-encoder-dc-reduction-motor-for-robot-smart-car/):
  red/white motor, black encoder VCC, blue encoder GND, yellow A, green B.

### Verify the leads before applying power

1. Disconnect USB, motor supply, and encoder power. Look for PCB labels such
   as `M1/M2`, `M+/M−`, `VCC/V+`, `GND`, and `A/B` or `C1/C2`. Compare the
   connector orientation with the exact supplier diagram; color order is not
   a universal connector pin numbering scheme.
2. Trace the motor pair to the motor's brush terminals where accessible.
   An unpowered continuity/resistance check can corroborate those connections,
   but resistance readings alone do not identify encoder VCC versus GND.
   If the supply pins remain uncertain, obtain the motor's wiring diagram
   instead of finding them by trial-and-error powering.
3. Power the encoder only at its specified voltage. **Never apply the motor's
   12 V to encoder VCC, A, or B.** ESP32 inputs must remain 3.3 V-compatible:
   use level shifting for 5 V push-pull signals, and check onboard pull-ups
   before using 3.3 V pull-ups with open-collector outputs.
4. Connect the verified motor pair to AO1/AO2. Both are driven H-bridge outputs;
   neither motor lead is a permanent ground. To reverse physical direction,
   power down and swap only these two motor leads, or use
   `kReverseMotorWires`. **Never swap encoder VCC and GND.**
5. During the first brief unloaded run, verify positive measured RPM. Stop
   immediately if it is negative, then correct A/B order or `kEncoderSign`
   before continuing PID operation or autotuning.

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
- Saved EEPROM gains override `kKp`, `kKi`, and `kKd` at boot. After editing
  compiled gains, send `d` while stopped to activate the new defaults, then
  `s` after rearming if they should also replace the saved gains.

## Build, upload, monitor

Keep the motor's 12 V supply disconnected while flashing. DevKitC-1 environments
pin `espressif32@6.9.0`, using Arduino-ESP32 2.x LEDC, EEPROM, and RGB/RMT APIs.
Choose the firmware environment to match the USB connector you will use for
**runtime telemetry and commands**.

### Native ESP32-S3 USB (default)

Connect the board's native **USB** connector, not the **UART** connector.
`esp32-s3-devkitc-1` enables USB CDC on boot; the board profile selects hardware
USB Serial/JTAG mode. From the project directory:

```sh
pio device list
pio run
pio run --target upload --upload-port /dev/cu.usbmodemYOUR_PORT
pio device monitor --environment esp32-s3-devkitc-1 --port /dev/cu.usbmodemYOUR_PORT --baud 115200
```

Replace example port names with those from `pio device list`. The port may
change after flashing/reset; list devices again if needed. On first upload or
if automatic download fails, hold **BOOT**, tap **RESET/EN**, release BOOT, then
retry. Close the monitor before uploading. The firmware does not wait for a
serial connection before running its interlocks/control loop.

### Board's USB-to-UART bridge

Use the **UART** connector and select `esp32-s3-devkitc-1-uart`. This environment
keeps `Serial` on UART0 (GPIO43/44) rather than native USB:

```sh
pio run --environment esp32-s3-devkitc-1-uart
pio run --environment esp32-s3-devkitc-1-uart --target upload --upload-port /dev/cu.usbserial-YOUR_PORT
pio device monitor --environment esp32-s3-devkitc-1-uart --port /dev/cu.usbserial-YOUR_PORT --baud 115200
```

Use the same environment consistently for build, upload, and monitor. The
default native-USB firmware does not send its runtime `Serial` telemetry to
the UART bridge; the UART variant does not send it to native USB.
Some boards reset when a monitor connects, requiring the zero-pot interlock
again. Initial boot messages may be missed: reset with the monitor open or send
`?` for commands and `v` for active coefficients.

## Onboard RGB status LED

This section applies to the S3 DevKitC-1 targets only. Neither LCD target sends
RGB LED data; LilyGO GPIO38 is its LCD backlight.

| Controller condition | RGB indication |
| --- | --- |
| `WAIT_ZERO` — boot/rearm, serial stop, tuning completion/abort, or storage command | Amber blink, 1 Hz |
| `READY`, PWM zero | Steady green |
| `READY`, PWM above zero | Steady cyan |
| `NO_FEEDBACK` latched fault | Fast red blink, 4 Hz |
| `TUNE_ARMED`, waiting for pot enable | Blue blink, 1 Hz |
| `AUTOTUNE` active | Magenta blink, 2 Hz |

Blink patterns have equal on/off time. Configure `kStatusLedBrightness`
(per-channel 0–255, default 16), `kStatusLedPin`, and `kStatusLedEnabled`
in `include/Config.h`, then rebuild/upload. The LED is WS2812-style addressable,
not a three-pin analog RGB device. The pinned framework's `neopixelWrite()`
uses GRB wire order and RMT; motor PWM still uses LEDC. If a clone displays the
wrong colors, verify its LED type/color order before relying on this legend.

Patterns are scheduled using `millis()` with no blink delays. A color frame is
sent only on a change, via a short **blocking** RMT transfer; the API is not
fully asynchronous. The first indication is initialized after disabling the
motor driver. Flash operations can briefly pause blinking while the motor is off.

The LED reports firmware state, **not a safety guarantee or shaft-motion sensor**:
green means PWM is zero, but the motor can still coast. Tuning/EEPROM failures
that return to `WAIT_ZERO` show amber; consult Serial for the precise reason.
The LED cannot indicate every electrical fault or an MCU hang, and may retain
an old color during a reset/hang. Always retain the physical motor-power cutoff.

## LilyGO T-Display S3 target and live dashboard

Select environment **`lilygo-t-display-s3`** for the standard 1.9-inch,
170×320, non-touch ST7789 board. The existing default environment and both
DevKitC-1 targets are unchanged.

### LilyGO-specific motor wiring

**Do not reuse the DevKitC-1 wiring.** On this board GPIO5–9 are LCD controls,
GPIO15 enables peripheral power, and GPIO38 drives the backlight.

| Connection | T-Display S3 pin |
| --- | --- |
| 10 kΩ potentiometer wiper | GPIO1 / ADC1_CH0 |
| Encoder A / B | GPIO2 / GPIO10 |
| TB6612 PWMA | GPIO11 |
| TB6612 AIN1 / AIN2 | GPIO12 / GPIO13 |
| TB6612 STBY | GPIO17, external 10 kΩ pulldown to GND |
| Pot outer terminals | 3.3 V / GND |
| Encoder supply / output levels | Follow encoder specification; A/B must be 3.3 V-compatible |
| TB6612 logic VCC / VM | 3.3 V / separate current-limited 12 V motor supply |
| All grounds | Common ground |

GPIO4 belongs to the onboard battery-voltage circuit and must not be used for
the potentiometer. GPIO17 repurposes I2C SCL: **do not attach touch/I2C/SD
shields or devices to these motor pins**. GPIO11–13 also conflict with the
optional SD shield. Buttons GPIO0/14 and native USB GPIO19/20 remain reserved.
The motor pins are on the standard board's header rows; identify pins by GPIO
label, not physical header position or wire color.

The LCD uses GPIO5/6/7/8/9 and data GPIO39/40/41/42/45/46/47/48.
The firmware drives peripheral power GPIO15 high and backlight GPIO38 high.
No external RGB LED wiring is used. Keep the existing supply/current/level
shifting precautions and physical cutoff; never apply 12 V to the LilyGO board.
See the [vendor's pinout and examples](https://github.com/Xinyuan-LilyGO/T-Display-S3).

### Build, flash, and monitor LilyGO

The target pins **`espressif32@6.5.0` / Arduino-ESP32 2.0.14** and
**`bodmer/TFT_eSPI@2.5.43`** independently of the DevKitC-1 targets. LilyGO
documents compatibility issues between its parallel TFT_eSPI driver and newer
Arduino cores; do not casually replace this environment's core version.
PlatformIO installs the dependency for this target only. Its board profile and
`BOARD_HAS_PSRAM` enable the board's OPI PSRAM.

The project-owned `include/TDisplaySetup.h` supplies the vendor setup-206
parallel LCD mapping via build flags. There is no need to edit files inside
`.pio/libdeps` or globally modify TFT_eSPI's `User_Setup_Select.h`.

From the project directory, with motor power disconnected:

```sh
pio run --environment lilygo-t-display-s3
pio run --environment lilygo-t-display-s3 --target upload --upload-port /dev/cu.usbmodemYOUR_PORT
pio device monitor --environment lilygo-t-display-s3 --port /dev/cu.usbmodemYOUR_PORT --baud 115200
```

Use `pio device list` to find the actual USB-C/native-USB port. If upload does
not connect, hold BOOT, tap RESET, release BOOT, and list ports again. Native USB
CDC handles the existing telemetry and all serial commands. Buttons and touch
input do not change speed or PID settings; speed still comes from the pot.

### Screen contents

The landscape dashboard is **320×170**:

- **Header:** `WAIT_ZERO`, `READY_IDLE`, `RUNNING`, `NO_FEEDBACK`,
  `TUNE_ARMED`, or `AUTOTUNE`, with state-dependent color.
- **SET RPM:** potentiometer-requested output-shaft speed during normal
  operation; during active autotune it shows the fixed tuning target.
- **ACT RPM:** filtered measured gearbox output speed.
- **Kp / Ki / Kd:** the currently active coefficients, not an unapplied
  autotune candidate. `p`, `r`, and `d` changes appear on the next screen update.
  Screen coefficients use three significant digits; `v` reports more precision
  over Serial.
- **PID target / PWM:** the ramped target actually used by the regulator (or
  the fixed target during tuning), and raw PWM command 0–255.
- **Live graph:** green actual RPM and yellow active PID-target RPM over the
  last **12 seconds**. New data enters at the right; older data scrolls left.
  This plots the active/ramped target rather than the pre-ramp SET value.
- **Footer:** the latest boot, command, tuning, storage, or fault message.
  It stays visible after Serial sends the message and is replaced by the next
  message. Two lines are shown; long messages end in `...`. Serial retains the
  full line.

The vertical graph scale is fixed from `-0.1 × kMaxOutputRpm` to
`1.2 × kMaxOutputRpm` (initially −6 to 72 output RPM). Out-of-range traces are
clipped to the graph, **not used to clamp motor control**; numeric RPM still
shows the actual reading. The graph is sampled at up to 10 Hz with a bounded
121-sample ring. Timestamps determine horizontal position, so dropped frames
do not falsely compress the time axis. Gaps may be connected by line segments;
this is an operator trend, not a high-rate oscilloscope or safety monitor.

### Timing and panel variants

The 50 Hz motor loop remains on core 1. Display initialization, including any
panel delays, happens with STBY low before control starts. Runtime rendering
and LCD writes run in a dedicated core-0 task. The controller publishes
copy-only snapshots through a one-slot overwrite queue at up to 10 Hz and
never waits for screen rendering. Slower drawing drops intermediate snapshots.
EEPROM flash operations can still pause both cores briefly while stopped;
this is best-effort scheduling, not a hard real-time guarantee.

A 16-bit offscreen sprite (about 106 KiB, using PSRAM when available) reduces
redraw flicker. Allocation/queue/task startup failures report `LCD unavailable`
on Serial; the existing controller and zero-pot interlocks continue to work
using Serial for status. The TFT API cannot reliably detect an electrically
disconnected or failed panel.

`kDisplayUseVendorInit = true` in `include/Config.h` applies LilyGO's newer
`LCD_MODULE_CMD_1` ST7789 initialization sequence. For an older panel that
needs the original setup-206 initialization, set it false and rebuild. If the
screen is blank or colors are wrong, verify the exact board/panel revision,
power GPIO15, backlight GPIO38, and reserved-pin wiring before enabling motor
power. TFT setup changes must match the physical panel.

Recheck calibration and validate PID behavior on the new board. The screen can
freeze or show stale values during a fault/hang; it does not replace current
limiting or the motor-power cutoff.

## Classic ESP32 with external 1.8-inch SPI TFT

Select **`esp32-st7735`** for a classic ESP32 DevKit / ESP32-WROOM-32 and a
**128×160 ST7735/ST7735S SPI RGB TFT**. It uses landscape rotation, so the
dashboard canvas is **160×128**. This is a fourth target; the existing S3 and
LilyGO environments and default target are preserved.

The smaller screen displays the same information as LilyGO, rearranged rather
than shrinking the larger layout:

- Controller state at the top, including running, idle, rearm, tuning, and fault.
- Set and actual output-shaft RPM in larger numeric text.
- Active Kp/Ki/Kd, raw PWM 0–255, and the ramped/fixed PID target.
- Green actual-speed and yellow PID-target traces over the same **12-second**
  window and the same vertical scale relative to `kMaxOutputRpm`.
- The latest retained status message in two 26-character lines. Longer
  messages end in `...`; read the complete message over Serial.

During normal operation SET is the potentiometer request; during active
autotuning it is the fixed tuning command. The graph plots the active PID
target, not the pre-ramp request. Gains displayed are active coefficients,
not an unapplied candidate. All existing serial/PID/EEPROM commands and safety
interlocks remain available.

### Classic ESP32 motor wiring

Do not use either S3 pin map with this target:

| Signal | Classic ESP32 pin |
| --- | --- |
| 10 kΩ potentiometer wiper | GPIO34 (ADC1) |
| Potentiometer outer terminals | 3.3 V / GND |
| Encoder A / B | GPIO32 / GPIO33 |
| TB6612 PWMA | GPIO25 |
| TB6612 AIN1 / AIN2 | GPIO26 / GPIO27 |
| TB6612 STBY | GPIO14, external 10 kΩ pulldown to GND |
| TB6612 VCC / VM | 3.3 V logic / separate current-limited 12 V motor supply |
| Grounds | Common ESP32, display, encoder, and motor-supply ground |

GPIO34 is input-only and has no internal pull-up/down; the potentiometer must
provide a defined wiper voltage. Encoder outputs must remain 3.3 V-compatible.
The boot strapping pins, flash pins, and UART0 pins are not used for these
motor or display signals.

### External TFT wiring

| TFT label (common alternatives) | Connection |
| --- | --- |
| VCC | Module-rated regulated supply; 3.3 V for a 3.3 V-compatible module |
| GND | Common GND |
| SCK / SCL / CLK | GPIO18 |
| SDA / DIN / MOSI | GPIO23 |
| CS / TFT_CS | GPIO21 |
| DC / A0 / RS | GPIO22 |
| RES / RST / RESET | GPIO19 |
| LED / BL / BLK | Appropriate external backlight supply/current limiting |
| SDO / MISO, if present | Not connected; this target is write-only |

**SCL and SDA on this SPI display are SPI clock and MOSI, not I2C.**
`A0` is the display's digital data/command input, not an ESP32 analog input.
Connect the LCD reset to GPIO19, not to the ESP32 EN/reset line.

TFT logic uses **3.3 V signals**. Breakouts differ: some include a regulator and
backlight resistor, while bare modules need external current limiting. Verify
the module's power/backlight specification; a module requiring 5 V VCC still
must not drive 5 V into ESP32 inputs. Never connect any display pin to 12 V.
Do **not** power a bare backlight directly from a GPIO. This target does not
control backlight brightness; use the module's suitable supply/resistor, or
a properly designed transistor driver if adding brightness control later.

The screen uses the classic ESP32's hardware SPI bus on the listed pins.
Motor and TFT pins are separate. SD-card slots and touch controllers on
combined modules are not configured; leave SD cards out and follow the
module's requirements for keeping unused device chip-selects inactive.

### Panel settings and initialization

The target uses `espressif32@6.9.0`, `board = esp32dev`, and
`bodmer/TFT_eSPI@2.5.43`. Configuration is in **`include/ST7735Setup.h`** and
is applied through this environment's build flags; do not modify library files
inside `.pio/libdeps`.

The starting settings are **ST7735_BLACKTAB**, 128×160 portrait dimensions,
RGB color order, and a conservative **10 MHz SPI clock**. Tab names are driver
profiles; the color of protective film is not a reliable hardware identifier.
For shifted, mirrored, or incorrectly colored output, check the module's
datasheet and select exactly one appropriate profile (such as REDTAB or
GREENTAB) in that header. If red/blue are exchanged, adjust `TFT_RGB_ORDER`;
if colors are inverted, select the appropriate inversion option. Rebuild and
upload after changing settings. This target does not autodetect panel variants
and is not an ST7789/ILI9341 configuration.

### Build, upload, and monitor

From the project directory, with motor power disconnected:

```sh
pio run --environment esp32-st7735
pio run --environment esp32-st7735 --target upload --upload-port /dev/cu.usbserial-YOUR_PORT
pio device monitor --environment esp32-st7735 --port /dev/cu.usbserial-YOUR_PORT --baud 115200
```

Use `pio device list` to find the actual port; classic ESP32 normally uses its
USB-to-UART bridge, not S3 native USB. If upload does not connect, hold BOOT
while starting upload and release once writing begins. Do not flash this
environment onto the connected LilyGO/S3: it is a different chip target.

### Rendering and verification

The LCD targets share `src/TftDashboard.cpp` and the history/snapshot model.
Classic ESP32 allocates an approximately **40 KiB 16-bit sprite in internal
RAM**, with no PSRAM requirement. The display task runs on core 0 and receives
up to 10 snapshots/s through a one-slot overwrite queue; motor control stays
on core 1 with no LCD drawing in its loop. SPI transfers may take tens of
milliseconds, so rendering is asynchronous relative to control, and stale
intermediate snapshots are dropped. LCD initialization delays occur only
before control starts, with the driver disabled.

As on LilyGO, allocation/task failures are reported over Serial and the
existing controller interlocks remain active. No software check can prove
that the external panel is wired correctly or updating. Verify status text,
gain changes, set/actual values, graph direction/scale, and stop behavior on
the actual hardware before connecting a motor load. A frozen graph is not an
emergency-stop mechanism; keep the physical motor-power cutoff.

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
   It should rise monotonically from near 0 to near 1. The ESP32 ADC is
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
If EEPROM contains saved gains, activate your newly compiled values with `d`
while stopped before testing; reflashing alone need not erase the saved record.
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

## PID self-tuning (supervised relay autotune)

Complete the hardware calibration procedure **before** using autotune. Encoder
scale and polarity must already be correct, encoder signals must be clean, and
the motor/driver current ratings must be compatible. Secure the mechanism, use
a current-limited supply and physical cutoff, and stay at the bench throughout.
The experiment intentionally oscillates speed. Do not use it on a mechanism
where that motion is unsafe, or use the physical motor shaft as a hand brake.

This is an on-demand commissioning tool, not continuous adaptive control.
Results apply around the tested speed/load and are **not a stability guarantee**.
Autotune itself never changes the active PID gains. Normal operation uses the
last explicitly applied coefficients, or the saved/default coefficients loaded
at boot.

### Configure the experiment

Edit `include/Config.h`, rebuild, and upload:

| Setting | Initial value | Meaning |
| --- | --- | --- |
| `kTuneTargetRpm` | 20 | Fixed gearbox output-shaft target during tuning |
| `kTuneBiasPwm` | 100 | Midpoint PWM, in 0–255 counts |
| `kTuneStepPwm` | 30 | Relay half-step: initial outputs are 70 and 130 |
| `kTuneHysteresisRpm` | 1 | Switch low at target + 1 RPM; high at target − 1 RPM |
| `kTuneMaxRpm` | 40 | Software abort ceiling; also limited by `kMaxOutputRpm` |
| `kTuneTimeoutS` | 60 | Maximum active experiment duration |
| `kTuneArmTimeoutMs` | 30000 | Time allowed to enable an armed experiment |

These settings are **unverified starting values for your motor**, not known
operating points. Choose a target that the motor reaches comfortably and a bias
near the steady PWM needed there. The low PWM must let speed fall below the
lower threshold, and the high PWM must let it rise above the upper threshold.
Both levels must be within 0–255 and within your safe current/mechanical limits.
If both levels drive on the same side of the target, tuning will time out.
Do not increase PWM until it oscillates without first checking current and load.

The target must be greater than the positive hysteresis, and target + hysteresis
must be below the effective speed ceiling. The step must be positive. Tune near
a representative operating point with a secure, controlled load; start unloaded
when commissioning unfamiliar hardware.

**Unlike normal PID operation, relay PWM changes are deliberate steps and are
not passed through the setpoint ramp.** The pot becomes an enable/stop input:
raising it farther does not raise the fixed tuning target or adjust relay PWM.

### Serial commands

Open the 115200-baud monitor for your selected USB/UART environment as described
above. Type a **single lowercase character**;
commands execute as soon as received, with no Enter required. CR/LF are ignored.
If the monitor is in line-entry mode, press Enter to send the character.

| Command | Action |
| --- | --- |
| `?` | Print command help |
| `t` | Arm autotune only while `READY`, zero pot, PWM zero, shaft below 1 RPM |
| `a` | Abort tuning or stop ordinary PID operation; zero-pot rearming required |
| `g` | Report candidate Kp/Ki/Kd plus estimated Ku and period Tu, or last tuner status |
| `p` | Apply a successful candidate **in RAM only**, while `READY` and stopped at zero |
| `v` | Display currently active Kp/Ki/Kd without changing anything |
| `s` | Save the **active** Kp/Ki/Kd to EEPROM |
| `r` | Read, display, and apply saved EEPROM gains |
| `d` | Activate compiled `Config.h` default gains in RAM; leave EEPROM unchanged |

Commands `s`, `r`, and `d` also require `READY`, pot zero, PWM zero, and a stopped
shaft (both raw and filtered feedback below 1 RPM in magnitude). Each accepted
command disables the driver and enters `WAIT_ZERO`, including failed/no-op
storage operations. Keep the pot down until `READY` before the next such command.
They are rejected during motion, faults, and armed/active tuning.

Do not send command words such as `tune`: each character is processed separately.
Serial messages start with `#`; exclude those lines when parsing CSV. Status
messages are nonblocking and latest-message-wins if several commands/events
arrive before transmission; send `g` to retrieve the current candidate again.

### Run and apply a tune

1. Turn the pot fully down, wait for `READY`, and let the shaft stop. Send `t`.
   Confirm `TUNE_ARMED`; PWM and STBY remain off. Any previous candidate is
   discarded when a new run is armed.
2. Keep the pot at zero for at least one control update (hold about half a second
   in practice), then raise it until telemetry `pot` is above 0.05 with the
   default deadband. This must happen within 30 seconds. The state becomes
   `AUTOTUNE`, and relay drive starts on the following control update.
3. Watch RPM, PWM, current, and the mechanism. Speed should cycle around 20 RPM
   with the initial settings. The tuner ignores the first partial cycle and two
   full warmup cycles, then collects six full cycles. Leave the pot steady above
   zero; its position no longer selects RPM in this mode.
4. **Abort active tuning** by turning the pot to zero or sending `a`.
   While merely armed at zero, use `a` to cancel (or wait for the arm timeout).
   Zero-pot abort is checked at the next nominal 20 ms control update; neither command
   substitutes for a physical cutoff if the MCU hangs. The motor coasts.
5. On success, the motor stops automatically and `WAIT_ZERO` is displayed.
   Send `g` and record the candidate gains. On failure, it also stops and emits
   a reason; do not apply gains from a failed run.
6. Turn the pot fully down until `READY` and wait for the shaft to stop. Send `p`
   to apply the candidate gains temporarily. The integral and derivative history
   reset; **applying gains does not start the motor**.
7. Raise the pot slightly to test normal PID control, then validate low/mid/high
   reachable speeds and safe load changes as described in calibration. Stop for
   oscillation, excessive current, or large PWM chatter. Derivative noise may
   require reducing `Kd` manually, possibly to zero.
8. To retain validated **active** gains after reset, return the pot to zero,
   wait for `READY` and a stopped shaft, then send `s`. Confirm the
   `EEPROM saved` or `EEPROM unchanged` response. Sending `s` before `p` saves
   the old active gains, not the autotune candidate. Keep a source backup by
   optionally copying validated values into `kKp`, `kKi`, and `kKd`; their units
   already match. Reset clears the candidate but restores saved active gains,
   or compiled defaults if no valid record exists.

### Method and rejection criteria

The tuner uses the existing filtered RPM signal and alternates PWM around its
bias with hysteresis. For relay half-step `d`, mean measured oscillation
half-amplitude `a`, and mean full-cycle period `Tu` in seconds, it estimates:

- `Ku ≈ 4*d / (pi*a)`
- Tyreus–Luyben PID: `Kp = Ku/2.2`, `Ki = Kp/(2.2*Tu)`, `Kd = Kp*Tu/6.3`

These are describing-function approximations. Bias asymmetry, hysteresis,
friction, nonlinear load, feedback filtering, quantization, and PWM limitations
can all affect the estimate. Even repeatable cycles do not prove the candidate
PID will be stable. Autotune does not calibrate encoder counts or discover a
safe motor current limit.

The tuner rejects periods under 0.12 seconds, half-amplitudes smaller than the
configured hysteresis, and cycle period/amplitude ranges larger than 35% of
their respective six-cycle means. Error messages include:

- `invalid_settings`: target/limits or PWM levels are invalid.
- `timeout`: no accepted experiment completed within the configured duration;
  check whether relay levels actually bracket the target.
- `inconsistent_cycles` / `insufficient_oscillation`: noisy, unstable, or
  undersampled response; inspect hardware and operating point before retrying.
- `invalid_sample`: nonfinite data, a nonpositive interval, or a gap over 250 ms.
- `speed_limit` or the raw-speed/encoder-error abort message: excessive forward
  RPM, reverse RPM below −1, or a new invalid encoder transition.

Raw and filtered speeds are checked against the lower of `kTuneMaxRpm` and
`kMaxOutputRpm`. These checks stop drive, not the shaft instantaneously; they
are software abort thresholds, **not guaranteed physical speed limits**.
No-feedback shutdown also remains active during tuning, at **any nonzero PWM**
when measured speed stays below 1 RPM for three continuous seconds. At very low
targets this may abort a tune intentionally. Failures/aborts require zero-pot
rearming and never fall straight back into running PID with a high pot.

## PID EEPROM persistence and defaults

ESP32 has no dedicated byte-addressable EEPROM chip. This firmware uses the
Arduino-ESP32 **EEPROM emulation library**, backed by internal flash/NVS, in a
dedicated `motor_pid` namespace. No external EEPROM hardware is required.

### Common workflows

Send one character at a time and wait for the status response:

- **Save an autotune result:** `p` to apply the successful candidate; validate
  normal motor operation; stop at zero, wait for `READY`, then `s` to save.
  `v` displays the active values you are saving. The candidate reported by `g`
  and the active values reported by `v` can differ.
- **Reload saved gains:** stop at zero, wait for `READY`, then `r`.
  It reads/validates the EEPROM record, prints its Kp/Ki/Kd, and applies it in RAM
  with PID history reset. It does not write EEPROM or start the motor.
- **Use compiled defaults temporarily:** stop at zero, wait for `READY`,
  then `d`. Defaults are `kKp`, `kKi`, and `kKd` from `include/Config.h`
  (initially 1.0, 3.0, and 0.0). Previously saved gains remain in EEPROM
  and will be loaded again on reset or with `r`.
- **Make defaults persistent:** send `d`, keep the pot at zero until `READY`,
  then send `s`. This replaces the saved coefficients with the compiled defaults;
  it does not erase or modify `Config.h`.

Accepted `s`/`r`/`d` commands all require the zero-pot hold again before normal
operation or another stopped-only command. Do not send `ds` as a batch: `s`
will be rejected while the controller is still in `WAIT_ZERO`.

### Startup and failure behavior

At every boot, the driver is disabled before storage is initialized:

1. A valid saved record is loaded and its gains become active.
2. An empty, incompatible, or corrupt record uses the compiled `Config.h`
   defaults **and automatically saves them to EEPROM once during startup**.
   Records with a mismatched version, invalid CRC, or invalid gains are repaired.
   A successful repair reports `EEPROM empty/invalid; Config.h defaults saved`
   on Serial and in the LilyGO message footer. The next boot loads that record
   normally; valid stored gains are never overwritten or rewritten at boot.
3. If EEPROM initialization fails, the controller uses defaults in RAM and
   reports `EEPROM unavailable`; an unopened backend cannot be written. If
   saving the default record fails, it reports `default save failed` and still
   uses defaults in RAM. There is no write-retry loop; repair can be retried on
   the next reset. These are fallback coefficients, not guaranteed-safe tuning.
4. The normal `WAIT_ZERO` startup interlock still applies; loading gains
   never bypasses it. Use `v` to inspect the active values.

The stored 24-byte record includes a magic value, format version, three 32-bit
floating-point coefficients, and CRC32 for accidental corruption detection.
NaN, infinity, and negative coefficients are rejected even with a valid CRC.
Record validity does **not** establish that gains are suitable or stable for
your motor. Only the gains are saved, not encoder calibration, pins, speed
limits, relay settings, PID history, or candidate identification results.

Saving unchanged data skips the flash commit. Flash has finite endurance:
save only after deliberate tuning changes, not periodically. Apart from the
one-time boot initialization/repair described above, saves are explicit.
EEPROM commits can block, so storage commands are restricted to the stopped
state and boot repair runs before control starts, always with STBY low.
Keep power stable until the save response appears.

The explicit `r` command remains read/apply-only: if it encounters an invalid
record, active gains remain unchanged and it does not write defaults. Use
`d`, wait for `READY`, then `s` to repair manually, or reboot for automatic
repair. A failed save leaves active gains unchanged and disables further storage
access until reboot, so
an unsaved RAM buffer cannot be mistaken for a successful persistent save.
After a write/power failure, reboot and inspect the startup message and `v`;
do not assume the previous or new record necessarily survived. Invalid data
will fall back to defaults and trigger a boot-time attempt to save them again.

Normal firmware uploads usually preserve NVS; a full flash erase, changed
partition layout, or incompatible record version may invalidate saved values.
After changing motor, encoder scaling, or load, revalidate gains even if the
old record still passes integrity checks.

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
During `TUNE_ARMED` the motor is off; during `AUTOTUNE`, `setpoint_rpm` is the
fixed tuning target and `pwm` is the relay output. `requested_rpm` still shows
the pot-derived normal command but is **not** the active tuning target.
Additional status/result lines start with `#`.

## Host-side control tests

Requires Python 3 and a C++11 compiler; no ESP32 hardware is needed. Run from
the project directory:

```sh
python3 tests/run_host_tests.py
python3 tests/run_host_tests.py --sanitize
```

The second command additionally requires compiler support for AddressSanitizer
and UndefinedBehaviorSanitizer. The runner treats warnings as errors, exits
nonzero on a failure, and removes its temporary binaries. Set `CXX` to select
a different compiler if needed.

- `test_pid.cpp`: arithmetic, timing, saturation, anti-windup, derivative,
  invalid inputs, reset, and runtime gain updates.
- `test_autotune.cpp`: synthetic-plant convergence and candidate formulas,
  output bounds, timeout, overspeed, invalid data/settings, abort, and rejection
  of inconsistent cycles.
- `test_storage.cpp`: save/load round trips, simulated reboot, unchanged-save
  suppression, invalid/missing/corrupt/version-mismatched data, gain validation,
  and initialization/commit failure behavior.
- `test_status_led.cpp`: status colors, blink boundaries/rates, brightness,
  timer extremes, and suppression of redundant LED writes.
- `test_dashboard.cpp`: history wrap/duplicate timestamps, 12-second window,
  coordinate clipping and extreme inputs, wide/compact layout bounds and fields,
  wrapped messages, and distinct actual/target traces.
- `test_pinmap.cpp`: all board motor-pin maps, uniqueness, reserved pins,
  and both LCD buses' separation from motor and encoder pins.
- `test_display_worker.cpp`: actual LCD worker code with fake TFT/FreeRTOS;
  sprite/queue/task failure handling, core-0 task selection, one-slot overwrite
  behavior, and rendering the newest snapshot rather than a stale backlog.
- `test_firmware.cpp`: actual firmware compiled against minimal Arduino fakes;
  verifies arm/enable, zero/serial abort, rearming, armed timeout, no-feedback
  and speed/encoder faults, successful stop, stopped-only gain application,
  control progress under serial backpressure, stopped-only EEPROM commands,
  boot fallback/loading, automatic default persistence and corrupt-record repair,
  no repeated boot writes, saved versus temporary defaults, storage failures,
  and onboard RGB state-to-output integration. It also runs with both LCD
  configurations to verify RGB suppression, screen snapshots, message retention,
  display update-rate limits, and operation when display initialization fails.
  Worker tests also run for both the LilyGO and classic ESP32/ST7735 targets.

These tests do not validate electrical wiring, real interrupt timing, actual
ADC/USB/UART/flash/RMT/LCD behavior, LED wiring, motor current, or physical closed-loop
stability. Bench validation is required before relying on autotuned gains.
