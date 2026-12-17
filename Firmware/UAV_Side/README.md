# UAV-Side ESP32-S3 Firmware

The default ESP-IDF application receives controller reports over ESP-NOW, prints them to the serial console, and controls a buzzer through PWM on GPIO47. Separate diagnostic images provide raw UART loopback, CRSF frame loopback, and receive-only CRSF telemetry from Betaflight 4.5.1. Each image runs one application.

The companion [Xbox-controller transmitter](../XBOX-Controller_Side/) reads a wired Xbox controller over USB and sends its button, trigger, and joystick states. No router is required.

## Default ESP-NOW application

- Receives text reports on Wi-Fi channel **1** with Wi-Fi power saving disabled.
- Enables **1 kHz PWM at 50% duty cycle** when the received `Buttons=` list contains `A`; otherwise, GPIO47 is held low. The output starts low.
- Copies incoming reports into a **10-message FreeRTOS queue**. The main loop processes each report, updates the buzzer, and prints the text.
- Accepts payloads of **1–249 bytes**. New reports are dropped if the queue is full.

A received report looks like this.

```text
Report=12 | LT=0 RT=0 | L=(0,0) R=(0,0) | Buttons=A,LB
```

The application uses the button list for buzzer control and prints the full report as received.

## Hardware and configuration

The bench setup uses an ESP32-S3 receiver board with a buzzer connected directly to GPIO47, plus a second board running the companion transmitter firmware. The controller connects to the transmitter's USB Host interface.

| Setting | Current value |
| --- | --- |
| Framework | ESP-IDF v6.1.0 configuration |
| Target | ESP32-S3 |
| Radio channel | `ESPNOW_CHANNEL = 1` |
| Serial baud rate | 115200 |
| CPU / main crystal | 160 MHz / 40 MHz |
| PWM output | GPIO47, LEDC channel 0, timer 0, low-speed mode |
| PWM frequency / resolution | 1 kHz / 10 bits (1024 counts) |
| PWM clock selection | `LEDC_AUTO_CLK`; current ESP-IDF driver selects APB at 80 MHz |

The LEDC driver calculates the PWM divider automatically (`80,000,000 / (1000 × 1024) = 78.125`). Clock and target settings are in [sdkconfig](sdkconfig). Radio and PWM settings are in [main/main.c](main/main.c).

## Build and flash

From an ESP-IDF-enabled terminal in the project directory, select a build below. Diagnostic options default to OFF. Use separate build directories because CMake caches the selected option.

| Mode | Build command |
| --- | --- |
| Default ESP-NOW receiver and buzzer | `idf.py -B build/esp-now -D UAV_AUX5_BENCH_HOLD=OFF build` |
| USB-only AUX5 bench hold | `idf.py -B build/aux5-bench -D UAV_AUX5_BENCH_HOLD=ON build` |
| Supervised AETR throttle | `idf.py -B build/throttle -D UAV_OPERATIONAL_THROTTLE=ON -D UAV_XBOX_TX_MAC=XX:XX:XX:XX:XX:XX build` |
| Raw UART hardware loopback | `idf.py -B build/uart-loopback -D UAV_UART_LOOPBACK_TEST=ON build` |
| CRSF hardware integration loopback | `idf.py -B build/crsf-loopback -D UAV_CRSF_LOOPBACK_TEST=ON build` |
| Receive-only CRSF telemetry | `idf.py -B build/crsf-telemetry -D UAV_CRSF_TELEMETRY_TEST=ON build` |
| Xbox input diagnostic | `idf.py -B build/xbox-input -D UAV_CONTROLLER_INPUT_DIAGNOSTIC=ON build` |
| Non-arming CRSF joystick diagnostic | `idf.py -B build/crsf-joystick -D UAV_CRSF_JOYSTICK_DIAGNOSTIC=ON -D UAV_XBOX_TX_MAC=XX:XX:XX:XX:XX:XX build` |
| Combined controller bench diagnostic | `idf.py -B build/controller-bench -D UAV_COMBINED_CONTROLLER_DIAGNOSTIC=ON -D UAV_XBOX_TX_MAC=E8:F6:0A:A8:9C:F8 build` |
| Interlocked controller qualification | `idf.py -B build/controller-qualification -D UAV_CONTROLLER_QUALIFICATION=ON -D UAV_XBOX_TX_MAC=E8:F6:0A:A8:9C:F8 build` |

Flash and monitor using the same build directory. Replace `COM_PORT` with the receiver's serial port. This example uses the telemetry build.

```sh
idf.py -B build/crsf-telemetry -p COM_PORT flash monitor
```

The console uses UART0 at 115200 baud. The UART and CRSF diagnostics use UART1 with non-inverted 8N1, no flow control, and 420000 baud. The Xbox input diagnostic uses the console only.

### USB-only AUX5 bench hold

**Unsuitable for powered propulsion.** Use USB power for the flight controller with propulsion power disconnected. Confirm AETR channel order and leave AUX5 unassigned in Betaflight's Modes tab. Leave the Betaflight failsafe configuration as set.

Both receiver builds wait for a valid RT report before sending CRSF at 50 Hz. The default build stops sending when the latest valid report reaches 250 ms of age. The bench build repeats the last valid RT on AUX5 until a new valid report arrives or the receiver restarts. This keeps AUX5 visible when a stationary input produces no reports, and it also keeps CRSF frames flowing if the Xbox or ESP-NOW link is lost. The startup console identifies the bench build.

### Supervised throttle

Build the companion Xbox transmitter with `idf.py build` from `Firmware/XBOX-Controller_Side`. USB supervision is built in. Use its startup station MAC as `UAV_XBOX_TX_MAC` and verify the transmitter's `receiver_mac` matches the UAV. The first line of the report stays the same. A second line carries the USB-session ID and a sequence number, renewed only after a successful USB `GET_STATUS` transfer. A stationary input can then remain visible while the controller is responsive. MAC filtering identifies the intended board on the bench. The current ESP-NOW link is unencrypted.

With the LiPo disconnected, use Betaflight's Receiver tab to verify AETR order, throttle on channel 3, the arm request on AUX1, and that roll, pitch and yaw remain centered. The receiver requires a released LB+RB chord to be observed first. Hold LB+RB with RT fully released for at least 100 ms before moving RT. Releasing either shoulder button lowers both throttle and AUX1. Betaflight owns the actual arming decision and its existing failsafe configuration.

The receiver stops sending CRSF after 250 ms without a fresh, accepted update. An expired link or new session clears the arm request and requires a new release and press. The transmitter starts a new session after USB reconnect or releasing the chord, so a release between updates still clears the request. The receiver tolerates isolated packet loss within the timeout. USB unplug, transmitter reset, RF interruption, and stationary-input behavior still require LiPo-disconnected hardware verification before considering powered operation. A USB status response proves the device answers control transfers. It cannot certify that the controller's internal input-report logic is functioning.

### Xbox input diagnostic

Use a receiver bench with propulsion power physically disconnected and the flight controller disconnected from the ESP32. The diagnostic runs as a standalone ESP-NOW listener on channel 1. Its image has no CRSF or buzzer application code. The CMake option is mutually exclusive with supervised throttle, AUX5 bench hold, and the UART and CRSF diagnostics.

Build from `Firmware/UAV_Side` in an ESP-IDF terminal. For a future bench run, replace `COM_PORT` with the receiver's serial port and make sure its printed station MAC matches the existing transmitter destination.

```powershell
idf.py -B build/xbox-input -D UAV_CONTROLLER_INPUT_DIAGNOSTIC=ON build
idf.py -B build/xbox-input -p COM_PORT flash monitor
```

Each accepted v1.1.4 payload prints the arrival time in microseconds, sender MAC, USB report sequence, ESP-NOW session and sequence, six `raw/normalized` input pairs, and the names of all pressed buttons. The transmitter can send the same cached USB report under multiple ESP-NOW sequence numbers. The diagnostic logs arrival samples and does not infer a new USB sample from each update. It accepts well-formed reports from any source MAC and prints that MAC for bench identification.

The stick defaults are `-32768 / 0 / 32767` for minimum, center, and maximum. The inclusive provisional dead zone is 3000 counts on either side of center. Each axis has its own calibration in `main/controller_input_diagnostic.c`. Outside the dead zone each side is rescaled independently to its endpoint. Triggers use their measured 0 to 1023 range, scaled to 0 to 1 without a dead zone. Raw values are retained.

Capture a stationary baseline, move one axis or trigger at a time through its full travel, and repeat the neutral readings after releasing each control. Compare raw rest ranges, signs, endpoints, and jitter using the logged values. Repeated cached reports are not independent USB samples.

### Non-arming CRSF joystick diagnostic

Physically disconnect the LiPo, remove the propellers, and power the flight controller through USB. Use the existing CRSF wiring from ESP32 UART1 TX GPIO17 to the flight controller's configured serial RX, with a common ground. The diagnostic sends CRSF at 420000 baud, 8N1. Check that the existing Betaflight receiver settings use CRSF and AETR. Leave all settings as they are.

Use the transmitter's startup station MAC as `UAV_XBOX_TX_MAC`. The diagnostic listens on ESP-NOW channel 1, and its receiver station MAC must match the transmitter's existing destination. Build and, for the bench procedure only, flash the UAV board from `Firmware/UAV_Side`. Replace the MAC and `COM_PORT` placeholders.

```powershell
idf.py -B build/crsf-joystick -D UAV_CRSF_JOYSTICK_DIAGNOSTIC=ON -D UAV_XBOX_TX_MAC=XX:XX:XX:XX:XX:XX build
idf.py -B build/crsf-joystick -p COM_PORT flash monitor
```

This application is mutually exclusive with the operational throttle build, AUX5 bench hold, and all other diagnostics. It preserves the raw sign of each assigned axis. The inclusive +/-3000-count dead zone maps to CRSF center (992). The verified stick endpoints map to CRSF low (172) and high (1811). AETR channel 3 (throttle) and all AUX channels are fixed at 172 in every transmitted frame. Controller buttons, triggers, and RY cannot change these channels.

1. With the link established, open Betaflight Configurator's Receiver tab. At rest, roll, pitch, and yaw should be centered. Throttle and AUX1 should stay low.
2. Move LX left/right, LY up/down, and RX left/right one at a time. Only roll, pitch, and yaw respectively should move. Check both endpoints, the return to center, and the physical sign convention. Depending on the existing receiver calibration, the display can differ from raw CRSF units.
3. Move RY, pull both triggers, and press buttons including LB+RB. Throttle and AUX1 must stay at the same low values. Confirm the flight controller remains disarmed and stop the bench check if it does not.
4. Hold one stick off center, then unplug the Xbox controller or switch off the transmitter. The UAV sends frames at 50 Hz only while the last accepted ESP-NOW update is younger than 250 ms. After it expires the UAV stops sending frames. Confirm receiver signal loss and record what Betaflight displays under its existing fallback configuration. A displayed fallback value is not a frame sent by the UAV. Reconnect and verify that fresh packets restore joystick movement with throttle and AUX1 still low.

The ESP-NOW timeout measures accepted radio updates. A responsive USB status endpoint can allow the transmitter to keep forwarding cached stick input even if new USB input reports stop.

### Combined controller bench diagnostic

This flashable image validates the intended Xbox channel assignments on an electrically isolated flight-controller bench. It is mutually exclusive with the other receiver modes and uses the existing ESP-NOW channel 1, payload, and UART1 CRSF wiring. The receiver station MAC must match the transmitter's existing destination.

| Output | Diagnostic source |
| --- | --- |
| Roll, Pitch, Yaw | LX, LY, RX, using the inclusive +/-3000-count dead zone |
| Throttle (AETR channel 3) | Supervised RT mapped from 0 to 1023 onto raw CRSF 172 to 1811 |
| AUX1 (channel 5) | Supervised LB+RB request, raw CRSF 172 when off and 1811 when requested |
| Physical GPIO47 buzzer | A button, 1 kHz PWM |
| AUX2 through AUX12 | Fixed at raw CRSF 172 |

The existing throttle state machine raises AUX1 when it receives a fresh LB+RB press at zero RT after a release. Throttle stays low for the 100 ms dwell. Applying RT during the dwell cancels the request. Releasing either shoulder button lowers both Throttle and AUX1 immediately, even with RT held. The buzzer starts off and turns off on radio expiry.

**Physically disconnect propulsion power, remove the propellers, and power the flight controller through USB.** Use CRSF with AETR on the isolated controller and keep AUX1 unassigned to any Betaflight mode, including ARM. Use the Receiver tab to observe channel movement. [Betaflight Receiver tab](https://betaflight.com/docs/wiki/app/receiver-tab) · [Betaflight Modes tab](https://betaflight.com/docs/wiki/app/auxiliary-tab)

From `Firmware/UAV_Side` in an ESP-IDF shell, use the configured transmitter MAC and verify that `COM5` is the UAV ESP32 before flashing.

```powershell
idf.py -B build/controller-bench -D UAV_COMBINED_CONTROLLER_DIAGNOSTIC=ON -D UAV_XBOX_TX_MAC=E8:F6:0A:A8:9C:F8 build
idf.py -B build/controller-bench -p COM5 flash monitor
```

1. With controls released, verify centered Roll, Pitch, and Yaw, low Throttle and AUX channels, and a silent buzzer.
2. Move LX, LY, and RX one at a time and then together. Verify axis assignment, direction, and return to center. Press and release A to check that the physical buzzer follows it and the channel values stay steady.
3. Release both shoulder buttons and RT, then hold LB+RB. Verify that AUX1 rises. Wait at least 100 ms before sweeping RT and verify that Throttle follows the sweep. Check that AUX11 and AUX12 stay low. Release either shoulder button with RT held and verify that AUX1 and Throttle drop. Try pressing the chord with RT already raised and verify that both stay low.
4. With A and the chord held, switch off the transmitter. The receiver stops sending CRSF frames and silences the buzzer when it evaluates the 250 ms radio expiry. Record what Betaflight displays after frame loss. Reconnect with LB+RB held and verify low Throttle and AUX1 until a fresh release and zero-RT press.

Successful transmitter USB status probes can keep cached input circulating after fresh Xbox reports stop. Roll, Pitch, Yaw, Throttle, AUX1, and the buzzer can retain their cached states while ESP-NOW remains live. The 250 ms timeout measures radio freshness. Use this image only on the electrically isolated bench.

### Interlocked controller qualification

This flashable receiver uses the combined application's parser, axis calibration, radio supervisor, throttle state machine, buzzer and CRSF transport. It is mutually exclusive with the combined diagnostic and other receiver modes. LX, LY, and RX drive Roll, Pitch, and Yaw with the existing +/-3000-count dead zone. A drives the GPIO47 buzzer. Channel 3 (Throttle) and every AUX channel, including AUX1, stay at raw CRSF 172. Raw RT, the supervised throttle result, and the simulated arm request go to the console. The former AUX11 and AUX12 displays stay low in this image.

From `Firmware/UAV_Side`, build with the configured transmitter station MAC. Confirm that `COM5` is the UAV ESP32 before using the flash command.

```powershell
idf.py -B build/controller-qualification -D UAV_CONTROLLER_QUALIFICATION=ON -D UAV_XBOX_TX_MAC=E8:F6:0A:A8:9C:F8 build
idf.py -B build/controller-qualification -p COM5 flash monitor
```

**Physically disconnect propulsion power, remove the propellers, and power the flight controller through USB.** Inspect the existing CRSF/AETR settings and confirm that the ARM range excludes low AUX1. Leave the flight controller settings unchanged.

1. With the transmitter quiet, verify that CRSF is silent and the buzzer is off. Establish the link, verify centered Roll, Pitch, and Yaw at rest, and exercise each axis and the A button. Move RT and exercise LB+RB. Throttle and every AUX, including AUX11 and AUX12, must stay low. Compare the console's raw RT, simulated throttle and arm request with the input gestures.
2. Record the transmitter firmware, controller firmware and receiver log. Compare a stationary neutral position, held nonzero RT, and deliberate input changes. The console records `Link=`, the USB `Report=` byte and when the receiver first observed that byte in the current interval. A baseline after expiry or session change establishes a new observation interval. A repeated report byte can result from stationary input, cached or frozen input, or a counter wrap across missed reports. An advancing `Link=` sequence only confirms radio traffic. If several packets are drained in one cycle, the console shows the latest accepted packet.
3. Correlate the receiver log with a wired USB capture on the same controller. Observe endpoint 0 status completions separately from valid input reports on endpoint 0x82. Check the response to deliberate movement when input seems frozen. No receiver-side report-age cutoff is used because stationary input can legitimately go unreported.
4. Interrupt ESP-NOW and verify that CRSF frames stop and the buzzer goes off after the 250 ms receive-time expiry is evaluated. Reconnect with LB+RB held. The simulated request must stay low until a release is received and a fresh zero-RT press occurs. UART silence and Betaflight's actual fallback behavior are separate observations.

Operational Throttle and AUX1 remain blocked until controller-input validity can be established independently of USB status responses and the loss and recovery contract has been verified on the connected flight controller.

## ESP-NOW bench test

1. Flash the default build and read the **UAV station MAC** from the console at startup.
2. Set the transmitter's `receiver_mac` to that address. Confirm that both boards use channel **1**, then rebuild and flash the transmitter if needed.
3. Send controller reports and verify that they appear in the receiver console. Press **A** to enable the buzzer and release it to turn the output off on the next report.

The receiver setup is powered by a custom battery pack containing **three 1.5 V alkaline cells in series**, providing approximately **4.5 V** to the board's supply input. The buzzer is driven directly from GPIO47 by the firmware's **1 kHz, 50% duty-cycle PWM** when button A is reported as pressed.

![Battery-powered ESP32-S3 receiver, buzzer, wiring, and USB-to-UART bridge](docs/images/bench-setup.jpeg)

Received ESP-NOW reports are printed through **UART0**. An **FTDI FT232 USB-to-UART bridge** connects the board's UART0 pins to the PC, where **PuTTY** displays the reports at **115200 baud, 8 data bits, no parity, 1 stop bit, and no flow control**. The photo below shows reports alternating between `Buttons=A` and `Buttons=none`.

![PuTTY displaying controller reports received over ESP-NOW and forwarded through UART0](docs/images/putty-controller-reports.jpeg)

## Firmware architecture and files

In the default application, the ESP-NOW callback queues incoming controller reports. The main task consumes the queue, updates the buzzer, and prints each report. In the telemetry application, UART1 feeds the bounded CRSF stream parser. Valid frames update per-type counts, and successful decodes update the battery, attitude, and flight-mode samples. The receive task also collects UART driver events. A separate reporting task prints roughly once per second using the latest snapshot, so serial logging does not block the receive task.

| File | Responsibility |
| --- | --- |
| [CMakeLists.txt](CMakeLists.txt) | Declares the ESP-IDF project and loads the ESP-IDF build system. |
| [main/CMakeLists.txt](main/CMakeLists.txt) | Selects one application entry point and registers component sources and dependencies. |
| [main/main.c](main/main.c) | Initializes Wi-Fi and ESP-NOW, queues and logs controller reports, and drives the buzzer using LEDC. |
| [main/controller_input.h](main/controller_input.h) / [main/controller_input.c](main/controller_input.c) | Decode the full v1.1.4 payload, enforce field bounds, and expose raw values and named buttons. |
| [main/input_calibration.h](main/input_calibration.h) / [main/input_calibration.c](main/input_calibration.c) | Normalize a joystick axis using its configured endpoints, center, and dead zone. |
| [main/controller_input_diagnostic.c](main/controller_input_diagnostic.c) | Standalone receive and console application for input characterization. |
| [main/controller_bench_diagnostic.c](main/controller_bench_diagnostic.c) / [main/controller_bench.c](main/controller_bench.c) | Combined bench application and shared frame builder tested by the host integration fixture. |
| [main/controller_link.c](main/controller_link.c) / [main/controller_axes.c](main/controller_axes.c) | Shared accepted-input state and unpacked directional channel mapping. |
| [main/crsf_joystick.h](main/crsf_joystick.h) / [main/crsf_joystick.c](main/crsf_joystick.c) | Validate fresh joystick reports and build non-arming AETR frames. |
| [main/crsf_joystick_diagnostic.c](main/crsf_joystick_diagnostic.c) | Standalone ESP-NOW and UART1 application for the Betaflight joystick bench test. |
| [tests/test_crsf_joystick.c](tests/test_crsf_joystick.c) | Host tests for packed channels, link expiry, and recovery. |
| [tests/test_controller_input.c](tests/test_controller_input.c) / [tests/test_input_calibration.c](tests/test_input_calibration.c) | Host tests for payload validation and joystick calibration. |
| [main/uart_interface.h](main/uart_interface.h) | Defines UART configuration and the initialization, read, write, event queue, and teardown APIs. |
| [main/uart_interface.c](main/uart_interface.c) | Wraps the ESP-IDF UART driver and enables event delivery and framing-error interrupts when requested. |
| [main/crsf.h](main/crsf.h) | Defines frame limits, parsed frame and telemetry types, stream state, and public APIs. |
| [main/crsf.c](main/crsf.c) | Implements CRC-8/DVB-S2, length and header validation, bounded stream parsing and resynchronization, and telemetry decoders. |
| [main/crsf_telemetry_supervision.h](main/crsf_telemetry_supervision.h) | Defines supervision thresholds, timestamps, link states, and measurement freshness APIs. |
| [main/crsf_telemetry_supervision.c](main/crsf_telemetry_supervision.c) | Tracks link age and recoveries and classifies each measurement independently. |
| [main/uart_loopback_test.c](main/uart_loopback_test.c) | Sends and compares raw byte patterns through the UART jumper. |
| [main/crsf_loopback_test.c](main/crsf_loopback_test.c) | Sends six synthetic CRSF fixtures through the jumper and checks frame acceptance, rejection, and metadata. |
| [main/crsf_telemetry_test.c](main/crsf_telemetry_test.c) | Receives Betaflight telemetry, runs the parser and decoders, tracks freshness, and reports frame rates and UART events. |
| [tests/test_crsf.c](tests/test_crsf.c) | Runs host-side assertions for frame integrity, parsing, decoder reference vectors, and communication supervision. |

The CRSF parser, decoders, and supervision logic use standard C and run on the host without ESP-IDF or FreeRTOS.

## Software tests

Run from the project directory with a host GCC toolchain. These PowerShell commands compile with assertions enabled and run the test executable.

```powershell
New-Item -ItemType Directory -Force build | Out-Null
gcc -std=c99 -Wall -Wextra -Wconversion -pedantic -Werror -UNDEBUG -I main main/crsf.c main/crsf_telemetry_supervision.c tests/test_crsf.c -o build/crsf_host_tests.exe
if ($LASTEXITCODE -ne 0) { throw 'CRSF test compilation failed' }
& './build/crsf_host_tests.exe'
$LASTEXITCODE
```

Expect a `PASS` line for each of the 27 tests, a final `Total passed: 27`, and exit code `0`. The test source rejects compilation with `NDEBUG` defined.

Run the Xbox parser, calibration, and throttle regression tests with the same host GCC toolchain from `Firmware/UAV_Side`.

```powershell
$flags = @('-std=c99', '-Wall', '-Wextra', '-Wconversion', '-pedantic', '-Werror', '-UNDEBUG', '-I', 'main')
gcc @flags main/controller_input.c tests/test_controller_input.c -o build/xbox_input_tests.exe
if ($LASTEXITCODE -ne 0) { throw 'Xbox input test compilation failed' }
& './build/xbox_input_tests.exe'
if ($LASTEXITCODE -ne 0) { throw 'Xbox input tests failed' }

gcc @flags main/input_calibration.c tests/test_input_calibration.c -o build/input_calibration_tests.exe
if ($LASTEXITCODE -ne 0) { throw 'Calibration test compilation failed' }
& './build/input_calibration_tests.exe'
if ($LASTEXITCODE -ne 0) { throw 'Calibration tests failed' }

gcc @flags main/throttle_control.c tests/test_throttle_control.c -o build/throttle_control_tests.exe
if ($LASTEXITCODE -ne 0) { throw 'Throttle test compilation failed' }
& './build/throttle_control_tests.exe'
if ($LASTEXITCODE -ne 0) { throw 'Throttle tests failed' }
```

Build and run the CRSF joystick host tests with the same `$flags` from above.

```powershell
gcc @flags main/crsf_joystick.c main/controller_input.c main/input_calibration.c main/crsf.c tests/test_crsf_joystick.c -o build/crsf_joystick_tests.exe
if ($LASTEXITCODE -ne 0) { throw 'CRSF joystick test compilation failed' }
& './build/crsf_joystick_tests.exe'
if ($LASTEXITCODE -ne 0) { throw 'CRSF joystick tests failed' }
```

### Controller integration fixture

The integration fixture and combined bench image parse each payload once with `controller_input_parse()`. The link module in [controller_link.c](main/controller_link.c) owns the accepted sample and its receiver arrival timestamp. It rejects stale, duplicate, and backward updates, and reports a discontinuity on the first update, a session change, or recovery after expiry. This prototype assumes the caller has already selected the transmitter.

The axis mapper applies the validated calibration and inclusive +/-3000-count dead zone. The fixture exercises the same encoder as the combined firmware, checking the packed AETR frame, the supervised LB+RB request on AUX1, and the separate buzzer flag used by the GPIO47 driver. A parity test compares all 65,536 stick counts against the standalone joystick diagnostic. [Axis mapper](main/controller_axes.c)

Run from `Firmware/UAV_Side` with the same `$flags` from above.

```powershell
gcc @flags main/controller_input.c main/input_calibration.c main/crsf_joystick.c main/throttle_control.c main/crsf.c main/controller_link.c main/controller_axes.c main/controller_bench.c tests/test_controller_integration.c -o build/controller_integration_tests.exe
if ($LASTEXITCODE -ne 0) { throw 'Controller integration test compilation failed' }
& './build/controller_integration_tests.exe'
if ($LASTEXITCODE -ne 0) { throw 'Controller integration tests failed' }
```

The cached-input case models successful USB status probes with an advancing `Link=` sequence and unchanged `Report=` and control values. A healthy stationary controller can produce the same trace. The bench display continues to show the cached values, while the host preview suppresses frames and clears the simulated request if independent input-freshness evidence is absent or revoked. The tests inject that evidence to exercise the proposed contract. The existing ESP-NOW payload carries no such evidence, and a successful `GET_STATUS` is insufficient.

#### Requirements before operational integration

The operational receiver parses RT, link metadata, and button tokens separately. The strict parser used by the fixture can reject an otherwise usable throttle update when an unrelated field is malformed. Verify the acceptance change against recorded traffic before migrating the operational path. Convert the accepted snapshot into stick, throttle, and buzzer outputs after a single source, timestamp, session, and sequence decision. The standalone joystick diagnostic and the existing throttle module each still track freshness and order. The latter keeps its defensive checks in this fixture. The default AUX5 path has a separate age limit and the bench-hold path intentionally retains the last sample.

Treat transport liveness and controller-input liveness as separate requirements. Measure the supported controller's report cadence with stationary sticks, held throttle, and a stalled reporting path. An expiry rule based only on the last changed report would also expire legitimate stationary input. A flight integration requires either a verified freshness signal from the input path or an explicit timeout policy for stationary commands.

Preserve the 250 ms radio expiry. Once it expires or input validity is lost, the host contract suppresses CRSF, clears both arming flags, and turns the buzzer flag off. A valid release on a healthy link instead sends a frame with low throttle and low AUX1. The fixture covers an unverified release, duplicate delivery, a packet processed from the backlog after expiry, and recovery with LB+RB already held. Only a verified release and new press at zero RT can start another arm request. Actual arming, disarming, and fallback behavior are flight-controller decisions.

Before migration, define how the freshness provider binds evidence to an accepted sample and revokes it between packets. Validate normal stationary commands, a frozen report path with responsive EP0, and USB recovery after a pending control transfer. Define how a delayed packet from a retired session is handled, because random session IDs carry no order. Then verify packet acceptance, the UART frame gap and Betaflight failsafe, valid-release disarming and held-chord recovery, and physical buzzer behavior with propulsion power physically disconnected. The combined diagnostic's physical buzzer is available for bench validation. Use the interlocked qualification build to gather the input and link evidence while actual throttle and AUX1 are fixed low. Once they are satisfied, the operational path can use the host-validated AETR map with supervised RT on throttle and the verified arm request on AUX1.

## Hardware diagnostic procedures

### UART and CRSF loopback

1. Disconnect the flight controller. Jumper ESP32-S3 GPIO17 (UART1 TX) to GPIO16 (UART1 RX).
2. Flash and monitor the raw UART loopback build. Reset the ESP32-S3 with the monitor open if needed to capture the startup output. Both patterns, including `0x00` and `0xFF`, should match byte for byte. Expect `UART loopback: PASS`.
3. Keep the jumper in place and flash and monitor the CRSF loopback build. Expect `CRSF loopback: PASS (6/6 cases passed)`. The six cases cover a broadcast heartbeat, extended device information, a CRC mismatch, an incorrect declared length, a truncated frame, and two consecutive frames.
4. Remove the loopback jumper before connecting the flight controller.

### Receive-only Betaflight 4.5.1 telemetry

1. Keep the ESC unpowered. With power off, connect the flight controller's CRSF TX to ESP32-S3 GPIO16 (UART1 RX) and connect the grounds. Leave the ESP32-S3 TX and flight controller RX disconnected.
2. Flash and monitor the receive-only telemetry build. Power the flight controller separately with its CRSF telemetry output configured.
3. Confirm that valid frame counts rise and that battery, attitude, and flight-mode samples appear. Compare decoded values against Betaflight, accounting for its battery voltage reporting setting. Check that CRSF error counters and UART hardware event counters stay at zero on the normal link.
4. Interrupt telemetry for several seconds while keeping the ESP32-S3 running. Expect each previously decoded measurement to become stale after 500 ms without a new sample and its old value to disappear. A measurement that has never been decoded displays as unavailable. The link becomes silent after 1000 ms without a valid frame.
5. Restore telemetry. Expect a recovery report, increasing frame counts, and each measurement returning to fresh as new samples of its type arrive. Watch for these changes in the periodic console reports.

The UART report counts hardware RX FIFO overflow, driver RX ring-buffer full, serial framing errors, parity errors, and RX breaks (the line held low). The CRSF report separately counts invalid length, CRC, header, truncation, and payload errors. A valid frame of an unsupported type still counts toward link activity.

## Validated functionality

| Validation | Recorded result |
| --- | --- |
| CRSF host software tests | 27 of 27 passed with assertions enabled. |
| Raw UART hardware loopback | Passed on the physical ESP32-S3 at 115200 and 420000 baud. The current loopback source selects 420000. |
| CRSF hardware integration | All six synthetic frame loopback cases passed on the physical ESP32-S3. |
| Betaflight 4.5.1 telemetry | Receive-only reception and battery, attitude, and flight-mode decoding verified. A recorded run received 58,994 valid frames with zero detected CRC, length, header, or payload errors. |
| Link supervision | Physical interruption, stale measurements, and recovery verified. |
| UART hardware monitoring | Counter reporting verified during normal receive operation. |

The validated Betaflight setup produced the following approximate rates. Rates depend on the flight controller configuration and telemetry schedule.

| CRSF type | Message | Observed rate |
| --- | --- | --- |
| `0x08` | Battery Sensor | 10 Hz |
| `0x0B` | Heartbeat | 20 Hz |
| `0x1E` | Attitude | 10 Hz |
| `0x21` | Flight Mode | 10 Hz |
| `0x28` | Device Ping | 4 Hz |

## Limitations and outstanding validation

- The telemetry app is passive. It sends no CRSF responses or RC, arming, or motor commands. Heartbeat, Device Ping, and other types without decoders contribute frame counts and rates only. Physical interoperability has been verified with Betaflight 4.5.1 on the bench setup.
- Betaflight's `report_cell_voltage` setting selects pack voltage (OFF) or average cell voltage (ON). The battery frame carries no indicator for this setting, so the console labels the value as reported voltage.
- Deliberate UART fault injection is outstanding. Verify counter increments for FIFO overflow, RX ring-buffer full, framing errors, and breaks in an isolated bench setup. A parity-enabled fixture is needed to exercise parity mismatch detection because the diagnostic uses 8N1.
- UART totals count delivered ESP-IDF events. A full event queue can drop notifications, so the totals cannot establish how many bytes were lost under overload. Sustained overload behavior and event detection limits remain unmeasured.
- The default ESP-NOW application leaves the buzzer in its last state if controller reports stop. It has no sender MAC filtering or encrypted-peer setup. ESP-NOW range and latency have not been characterized.

