# UAV Receiver Firmware

The UAV Receiver Firmware runs on the quadcopter's ESP32-S3 and receives wired Xbox controller reports from the [companion transmitter](../XBOX-Controller_Side/) over ESP-NOW. Reports contain stick and trigger positions, button states, a USB report counter, and radio session and sequence fields. The receiver filters and validates reports, then sends packed CRSF RC channels over UART to a flight controller configured for CRSF and AETR.

![ESP32-S3 receiver board beside the battery strap on the quadcopter](docs/images/receiver-location.png)

*The ESP32-S3 receiver is the board with the red LED, beside the battery strap.*

## Technical specifications

| Parameter | Current setting |
| --- | --- |
| Platform | ESP32-S3, ESP-IDF 6.1.0, FreeRTOS at 100 Hz |
| CPU and crystal | 160 MHz CPU, 40 MHz crystal |
| Radio | ESP-NOW over 2.4 GHz Wi-Fi, channel 1, station mode, power saving disabled |
| Sender filtering | The receiver firmware accepts station MAC `E8:F6:0A:A8:9C:F8`. Qualification uses a build-time MAC. The link is unencrypted. |
| Console | UART0, 115200 baud |
| CRSF serial | UART1, TX GPIO17, RX GPIO16, 420000 baud, non-inverted 8N1, no hardware flow control |
| CRSF output | RC Channels Packed (`0x16`), 16 × 11-bit channels, CRC-8/DVB-S2, AETR order |
| Axis calibration | Stick range −32768 to 32767, center 0, inclusive ±3000-count dead zone. CRSF low, center, and high are 172, 992, and 1811. |
| Output and link timing | 20 ms nominal cycle (50 Hz), 10-packet receive queue, 250 ms expiry from the last accepted packet's arrival |
| Throttle interlock | Receive a release, then a fresh LB+RB press at zero RT. Hold zero RT for the 100 ms dwell before applying throttle. |
| Buzzer | GPIO47, LEDC low-speed timer 0 and channel 0, automatic clock selection, 1 kHz, 10-bit resolution, 50% active duty |
| Flash configuration | 2 MB, DIO at 80 MHz, flash-mode autodetection enabled |

Clock, console, and flash values are configured in [sdkconfig](sdkconfig). Radio, UART assignment, and output scheduling are configured in [receiver_runtime.c](main/receiver_runtime.c).

## Software architecture

```mermaid
flowchart LR
    RX["ESP-NOW receive callback<br/>Filter sender MAC"] -->|"Timestamped packets"| Queue["FreeRTOS receive queue"]
    Queue -->|"Payload and arrival time"| Parse["controller_input<br/>Parse and validate the report"]
    Parse -->|"Validated controller input"| Link["controller_link<br/>Check session, sequence, and expiry"]
    Link -->|"Current accepted sample"| Control["receiver_control<br/>Map axes and supervise throttle and buttons"]
    Control -->|"RC channel values"| CRSF["crsf<br/>Encode RC channel frame"]
    CRSF -->|"Encoded frame"| UART["uart_interface<br/>Write CRSF frames"]
    Control -->|"Buzzer state"| PWM["receiver_runtime<br/>Update duty via LEDC driver"]
```

| Main source | Responsibility |
| --- | --- |
| [main.c](main/main.c) | Sets the transmitter MAC, selects the main encoder, and starts the receiver. |
| [receiver_runtime.c](main/receiver_runtime.c) | Initializes radio, UART, and PWM. Filters sender MACs, queues packets, and schedules frame and buzzer output. |
| [controller_input.c](main/controller_input.c) | Parses and validates input fields, buttons, and the radio session and sequence record. |
| [controller_link.c](main/controller_link.c) | Tracks accepted samples, rejects duplicates and backward updates, and evaluates expiry and session changes. |
| [axis_processing.c](main/axis_processing.c) | Validates axis calibration, applies the dead zone, and maps LX, LY, and RX to Roll, Pitch, and Yaw. |
| [throttle_control.c](main/throttle_control.c) | Supervises RT and the LB+RB request, including release gating, idle dwell, and link recovery. |
| [receiver_control.c](main/receiver_control.c) | Combines accepted input, mapped axes, and throttle state into main or qualification frames and a buzzer flag. |
| [crsf.c](main/crsf.c) | Packs RC channels, computes CRC, parses and resynchronizes CRSF streams, and decodes telemetry. |
| [uart_interface.c](main/uart_interface.c) | Wraps ESP-IDF UART setup, reads, writes, driver events, and teardown. |

The receiver firmware transmits supervised RT on Throttle and the LB+RB request on AUX1. An accepted release of either shoulder button lowers both channels on the next output. Remaining auxiliary channels stay at raw CRSF 172. Button A controls the physical buzzer. After radio expiry, the receiver stops sending CRSF frames and silences the buzzer. The flight controller determines its own failsafe response to loss of frames.

## Project structure

```text
Firmware/UAV_Side/
|-- CMakeLists.txt, sdkconfig     # Root ESP-IDF project and SDK configuration
|-- main/                        # Receiver application and shared modules
|-- apps/diagnostics/            # Independent ESP-IDF project
|   +-- main/                    # Diagnostic entry points and telemetry supervision
+-- tests/                       # Native CMake/CTest project
    +-- support/                 # Host-only joystick reference
```

## Diagnostic applications

Select one profile in the [diagnostic project](apps/diagnostics/CMakeLists.txt). Its [component configuration](apps/diagnostics/main/CMakeLists.txt) specifies the sources and ESP-IDF dependencies for each diagnostic application.

| Profile | Purpose and coverage | Principal sources |
| --- | --- | --- |
| `xbox-input` | Receives and logs decoded reports and raw/normalized inputs for axis, trigger, and button checks. Accepts well-formed reports from any sender MAC. | [Entry point](apps/diagnostics/main/controller_input_diagnostic.c), `controller_input.c`, `axis_processing.c` |
| `serial-loopback` | Verifies the UART path with two raw patterns and six CRSF vectors, including malformed and consecutive frames. | [Entry point](apps/diagnostics/main/serial_loopback_test.c), `uart_interface.c`, `crsf.c` |
| `crsf-telemetry` | Passively decodes battery, attitude, and flight mode. Reports UART errors, measurement age, and link silence and recovery. | [Entry point](apps/diagnostics/main/crsf_telemetry_test.c), [telemetry supervision](apps/diagnostics/main/crsf_telemetry_supervision.c), `uart_interface.c`, `crsf.c` |
| `controller-qualification` | Exercises the shared receiver path and actual stick and buzzer outputs. Throttle and every AUX channel transmit raw CRSF 172. The console logs simulated throttle and arm outputs. | [Entry point](apps/diagnostics/main/controller_qualification.c), `receiver_runtime.c`, `receiver_control.c` and their shared modules |

## Host-side tests

The [native CMake project](tests/CMakeLists.txt) builds seven executables with 52 named cases and 468 assertion call sites. Assertions stay enabled in Release. The tests run without ESP-IDF or FreeRTOS.

| Executable | Coverage |
| --- | --- |
| [test_controller_input](tests/test_controller_input.c) | Report parsing, field bounds, and malformed input rejection. |
| [test_controller_integration](tests/test_controller_integration.c) | Link admission and recovery, packed channel mapping, qualification restrictions, buzzer flags, and exhaustive mapper parity. |
| [test_crsf](tests/test_crsf.c) | CRSF encoding, frame validation, stream resynchronization, and telemetry decoding. |
| [test_crsf_telemetry_supervision](tests/test_crsf_telemetry_supervision.c) | Startup silence, measurement freshness, link recovery, and 64-bit timing. |
| [test_crsf_joystick](tests/test_crsf_joystick.c) | Reference mapper packing, fixed-low channels, expiry, and recovery. |
| [test_axis_processing](tests/test_axis_processing.c) | Normalization, dead-zone boundaries, asymmetric ranges, endpoints, and invalid calibration. |
| [test_throttle_control](tests/test_throttle_control.c) | Release gating, zero-RT dwell, link expiry, and held-chord recovery. |

The [joystick reference](tests/support/crsf_joystick.c) uses independent channel mapping logic and shares the axis normalization function. Integration tests compare it with the receiver encoder across all 65,536 stick counts. Fixtures inject payloads, timestamps, and, for the proposed freshness contract, input evidence. They exercise logic in memory. Physical ESP-NOW filtering, UART, GPIO, and end-to-end USB freshness are outside host coverage.

## Build and flash

Run these commands from `Firmware/UAV_Side` in an ESP-IDF terminal. ESP-IDF creates the output directories. Before flashing, follow the hardware isolation instructions below.

**UAV Receiver Firmware**

A fresh `idf.py build` uses the tracked `sdkconfig` directly and can rewrite it. Configure a fresh default `build/` directory with a local SDK configuration seeded from the tracked file.

```sh
idf.py -D SDKCONFIG=build/sdkconfig -D SDKCONFIG_DEFAULTS=sdkconfig build
idf.py flash monitor
```

After that first build succeeds, `idf.py build` and `idf.py flash monitor` reuse the protected configuration in the same directory. If `build/` has an existing cache from another configuration, use a fresh directory, such as `build/rx`. In that case, add `-B build/rx` to both commands and set `SDKCONFIG=build/rx/sdkconfig` for the first build.

**Diagnostic applications**

Each profile uses its own relative build directory under `build/`. ESP-IDF can switch profiles in an existing cache when given a new `UAV_DIAG_PROFILE`, but the cache retains other settings and the build-local `sdkconfig`. Separate directories keep flash commands tied to the intended profile. The diagnostic project seeds a local SDK configuration on the first build. Use a fresh directory when changing the MAC or other settings.

Run the build and flash pair for the intended profile. Flash commands reuse the cached profile and MAC after a successful build. The qualification profile requires the actual transmitter station MAC in six colon-separated hexadecimal octets. The receiver station MAC must match the transmitter's destination.

```sh
idf.py -C apps/diagnostics -B build/xbox -D UAV_DIAG_PROFILE=xbox-input build
idf.py -C apps/diagnostics -B build/xbox flash monitor

idf.py -C apps/diagnostics -B build/loop -D UAV_DIAG_PROFILE=serial-loopback build
idf.py -C apps/diagnostics -B build/loop flash monitor

idf.py -C apps/diagnostics -B build/telemetry -D UAV_DIAG_PROFILE=crsf-telemetry build
idf.py -C apps/diagnostics -B build/telemetry flash monitor

idf.py -C apps/diagnostics -B build/qual -D UAV_DIAG_PROFILE=controller-qualification -D UAV_XBOX_TX_MAC=E8:F6:0A:A8:9C:F8 build
idf.py -C apps/diagnostics -B build/qual flash monitor
```

**Hardware isolation for testing**

- For the receiver firmware and qualification, physically disconnect propulsion power, remove the propellers, and power the flight controller through USB. Keep AUX1 unassigned to all modes for the receiver firmware. For qualification, verify the existing ARM range excludes low AUX1 and leave flight controller settings unchanged. Stop the check if the flight controller arms.
- For Xbox input and serial loopback, disconnect the flight controller from the ESP32 and physically disconnect propulsion power. Power off the ESP32 before installing or removing the GPIO17-to-GPIO16 jumper.
- For telemetry, keep the ESC unpowered. With power off, connect flight-controller TX to ESP32 GPIO16 and connect ground. Leave ESP32 TX and flight-controller RX disconnected.

When multiple serial devices are connected, add `-p COM_PORT` before `flash monitor` and replace `COM_PORT` with the verified ESP32 serial port.

**Host tests**

From `Firmware/UAV_Side`, with CMake, Ninja, and native GCC on PATH:

```powershell
cmake -S tests -B build/host-tests -G Ninja -D CMAKE_C_COMPILER=gcc -D CMAKE_BUILD_TYPE=Release
cmake --build build/host-tests
ctest --test-dir build/host-tests --output-on-failure
```

## Validation and known limitations

Documented hardware validation is limited to electrically isolated testing. Flight qualification remains unverified.

**Confirmed**

- The receiver firmware and all four diagnostic applications compiled successfully. All seven Release CTest targets passed with assertions enabled, including the 65,536-value joystick parity test.
- Combined UART and CRSF loopback passed on an ESP32-S3. Receive-only telemetry decoding, interruption, and recovery passed during testing with Betaflight 4.5.1.

**Outstanding**

- Verify end-to-end USB input freshness, delayed packets across session changes, UART silence and flight-controller failsafe separately, held-chord recovery, and physical buzzer behavior before operational integration. The 250 ms expiry measures radio freshness. Successful USB status probes can keep cached controls circulating over ESP-NOW. Radio range and latency remain uncharacterized.
- Verify UART error counters under fault injection and sustained overload. A full UART event queue can drop notifications.
- An earlier test boot log indicated 32 MB of flash and octal detection. Confirm the detected capacity and effective mode with a boot log from the target board using the current 2 MB, DIO, autodetect configuration.
