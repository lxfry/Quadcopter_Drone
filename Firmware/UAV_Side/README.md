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

From an ESP-IDF-enabled terminal in the project directory, select a build below. The three diagnostic options default to OFF. Use separate build directories because CMake caches the selected option.

| Mode | Build command |
| --- | --- |
| Default ESP-NOW receiver and buzzer | `idf.py -B build/esp-now -D UAV_AUX5_BENCH_HOLD=OFF build` |
| USB-only AUX5 bench hold | `idf.py -B build/aux5-bench -D UAV_AUX5_BENCH_HOLD=ON build` |
| Supervised AETR throttle | `idf.py -B build/throttle -D UAV_OPERATIONAL_THROTTLE=ON -D UAV_XBOX_TX_MAC=XX:XX:XX:XX:XX:XX build` |
| Raw UART hardware loopback | `idf.py -B build/uart-loopback -D UAV_UART_LOOPBACK_TEST=ON build` |
| CRSF hardware integration loopback | `idf.py -B build/crsf-loopback -D UAV_CRSF_LOOPBACK_TEST=ON build` |
| Receive-only CRSF telemetry | `idf.py -B build/crsf-telemetry -D UAV_CRSF_TELEMETRY_TEST=ON build` |

Flash and monitor using the same build directory. Replace `COM_PORT` with the receiver's serial port. This example uses the telemetry build.

```sh
idf.py -B build/crsf-telemetry -p COM_PORT flash monitor
```

The console uses UART0 at 115200 baud. All three diagnostics use UART1 with non-inverted 8N1, no flow control, and 420000 baud in the current source.

### USB-only AUX5 bench hold

**Unsuitable for powered propulsion.** Use USB power for the flight controller with propulsion power disconnected. Confirm AETR channel order and leave AUX5 unassigned in Betaflight's Modes tab. Leave the Betaflight failsafe configuration as set.

Both receiver builds wait for a valid RT report before sending CRSF at 50 Hz. The default build stops sending when the latest valid report reaches 250 ms of age. The bench build repeats the last valid RT on AUX5 until a new valid report arrives or the receiver restarts. This keeps AUX5 visible when a stationary input produces no reports, and it also keeps CRSF frames flowing if the Xbox or ESP-NOW link is lost. The startup console identifies the bench build.

### Supervised throttle

Build the companion Xbox transmitter with `idf.py build` from `Firmware/XBOX-Controller_Side`. USB supervision is built in. Use its startup station MAC as `UAV_XBOX_TX_MAC` and verify the transmitter's `receiver_mac` matches the UAV. The first line of the report stays the same. A second line carries the USB-session ID and a sequence number, renewed only after a successful USB `GET_STATUS` transfer. A stationary input can then remain visible while the controller is responsive. MAC filtering identifies the intended board on the bench. The current ESP-NOW link is unencrypted.

With the LiPo disconnected, use Betaflight's Receiver tab to verify AETR order, throttle on channel 3, the arm request on AUX1, and that roll, pitch and yaw remain centered. The receiver requires a released LB+RB chord to be observed first. Hold LB+RB with RT fully released for at least 100 ms before moving RT. Releasing either shoulder button lowers both throttle and AUX1. Betaflight owns the actual arming decision and its existing failsafe configuration.

The receiver stops sending CRSF after 250 ms without a fresh, accepted update. An expired link or new session clears the arm request and requires a new release and press. The transmitter starts a new session after USB reconnect or releasing the chord, so a release between updates still clears the request. The receiver tolerates isolated packet loss within the timeout. USB unplug, transmitter reset, RF interruption, and stationary-input behavior still require LiPo-disconnected hardware verification before considering powered operation. A USB status response proves the device answers control transfers. It cannot certify that the controller's internal input-report logic is functioning.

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

Expect a `PASS` line for each of the 26 tests, a final `Total passed: 26`, and exit code `0`. The test source rejects compilation with `NDEBUG` defined.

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
| Host software tests | 26 of 26 passed with assertions enabled. |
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

