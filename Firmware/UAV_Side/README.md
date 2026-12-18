# UAV-Side ESP32-S3 Firmware

The root ESP-IDF project builds the combined controller application for an electrically isolated bench. It receives Xbox controller reports over ESP-NOW, sends AETR channels over CRSF, and controls the GPIO47 buzzer. The independent diagnostics project builds interlocked qualification, Xbox input characterization, non-arming CRSF joystick output, UART loopback, CRSF loopback, and receive-only telemetry.

The companion [Xbox-controller transmitter](../XBOX-Controller_Side/) reads a wired Xbox controller over USB and sends its button, trigger, and joystick states. No router is required.

## Hardware and configuration

The bench setup uses an ESP32-S3 receiver board with a buzzer connected directly to GPIO47, plus a second board running the companion transmitter firmware. The controller connects to the transmitter's USB Host interface.

| Setting | Current value |
| --- | --- |
| Framework | ESP-IDF v6.1.0 configuration |
| Target | ESP32-S3 |
| Radio channel | `ESPNOW_CHANNEL = 1` |
| UART0 console | 115200 baud |
| UART1 CRSF | GPIO17 TX, GPIO16 RX, 420000 baud, non-inverted 8N1, no flow control |
| Controller output cadence | 20 ms per cycle, nominally 50 Hz |
| Radio expiry | 250 ms since the last accepted update |
| CPU / main crystal | 160 MHz / 40 MHz |
| PWM output | GPIO47, LEDC channel 0, timer 0, low-speed mode |
| PWM frequency / resolution | 1 kHz / 10 bits (1024 counts) |
| PWM clock selection | `LEDC_AUTO_CLK`; current ESP-IDF driver selects APB at 80 MHz |

The LEDC driver calculates the PWM divider automatically (`80,000,000 / (1000 × 1024) = 78.125`). Clock and target settings are in [sdkconfig](sdkconfig). Radio and PWM settings are in [main/receiver_runtime.c](main/receiver_runtime.c).

## Build and flash

In an ESP-IDF-enabled PowerShell session, define this helper from `Firmware/UAV_Side`. It creates a fresh, short build directory for each invocation and copies the tracked `sdkconfig` into it. Pass `-DiagnosticProfile` to build a standalone diagnostic. After a successful build, the helper records the project and output paths.

```powershell
function Build-UavFirmware {
    param(
        [ValidateNotNullOrEmpty()][string]$DiagnosticProfile,
        [string]$TxMac
    )

    $script:uavBuildDir = $null
    $script:uavProjectDir = $null
    if ($TxMac -and -not $DiagnosticProfile) {
        throw 'Use -TxMac with a diagnostic profile. The root application reads its transmitter MAC from main/main.c.'
    }

    $buildName = (New-Guid).ToString('N').Substring(0, 8)
    $out = New-Item -ItemType Directory -Path "build/u-$buildName" -ErrorAction Stop
    $config = Join-Path $out.FullName 'sdkconfig'
    Copy-Item -LiteralPath 'sdkconfig' -Destination $config -ErrorAction Stop

    $projectDir = (Get-Location).Path
    $selection = @()
    if ($DiagnosticProfile) {
        $projectDir = Join-Path $projectDir 'apps/diagnostics'
        $selection += @('-D', "UAV_DIAG_PROFILE=$DiagnosticProfile")
    }
    if ($TxMac) {
        $selection += @('-D', "UAV_XBOX_TX_MAC=$TxMac")
    }

    idf.py -C $projectDir -B $out.FullName -D "SDKCONFIG=$config" @selection build
    if ($LASTEXITCODE -ne 0) { throw 'UAV build failed.' }

    $script:uavBuildDir = $out.FullName
    $script:uavProjectDir = $projectDir
    Write-Host "Built UAV image in $uavBuildDir"
}
```

The root application uses the transmitter station MAC `E8:F6:0A:A8:9C:F8` from [main/main.c](main/main.c). To pair a different transmitter with the root application, edit that array and rebuild. For interlocked qualification or the standalone CRSF joystick diagnostic, set `$stationMac` to the transmitter's station MAC in `XX:XX:XX:XX:XX:XX` format. Use a fresh build directory per image. The root project builds a single application from a fixed source list. The diagnostics project selects one image with `UAV_DIAG_PROFILE`. Both use the tracked `sdkconfig` as the starting configuration.

| Application | Build command |
| --- | --- |
| Combined controller application for the isolated bench (root project) | `Build-UavFirmware` |
| Interlocked controller qualification | `Build-UavFirmware -DiagnosticProfile controller-qualification -TxMac $stationMac` |
| Raw UART hardware loopback | `Build-UavFirmware -DiagnosticProfile uart-loopback` |
| CRSF hardware integration loopback | `Build-UavFirmware -DiagnosticProfile crsf-loopback` |
| Receive-only CRSF telemetry | `Build-UavFirmware -DiagnosticProfile crsf-telemetry` |
| Xbox input diagnostic | `Build-UavFirmware -DiagnosticProfile xbox-input` |
| Non-arming CRSF joystick diagnostic | `Build-UavFirmware -DiagnosticProfile crsf-joystick -TxMac $stationMac` |

For a later flash, use the path printed by the successful build for the intended application and replace `COM_PORT` with the receiver's serial port. In the same PowerShell session:

```powershell
if (-not $uavBuildDir) { throw 'Build the intended UAV application first.' }
idf.py -C $uavProjectDir -B $uavBuildDir -p COM_PORT flash monitor
```

The console uses UART0 at 115200 baud. The UART and CRSF diagnostics use UART1 with non-inverted 8N1, no flow control, and 420000 baud. The Xbox input diagnostic uses the console only.

### Xbox input diagnostic

Use a receiver bench with propulsion power physically disconnected and the flight controller disconnected from the ESP32. The diagnostic runs as a standalone ESP-NOW listener on channel 1. The `xbox-input` image has no CRSF or buzzer application code.

Build from `Firmware/UAV_Side` in an ESP-IDF terminal. For a future bench run, replace `COM_PORT` with the receiver's serial port and make sure its printed station MAC matches the existing transmitter destination.

```powershell
Build-UavFirmware -DiagnosticProfile xbox-input
if (-not $uavBuildDir) { throw 'Build the intended UAV application first.' }
idf.py -C $uavProjectDir -B $uavBuildDir -p COM_PORT flash monitor
```

Each accepted v1.1.4 payload prints the arrival time in microseconds, sender MAC, USB report sequence, ESP-NOW session and sequence, six `raw/normalized` input pairs, and the names of all pressed buttons. The transmitter can send the same cached USB report under multiple ESP-NOW sequence numbers. The diagnostic logs arrival samples and does not infer a new USB sample from each update. It accepts well-formed reports from any source MAC and prints that MAC for bench identification.

The stick defaults are `-32768 / 0 / 32767` for minimum, center, and maximum. The inclusive provisional dead zone is 3000 counts on either side of center. Each axis has its own calibration in `apps/diagnostics/main/controller_input_diagnostic.c`. Outside the dead zone each side is rescaled independently to its endpoint. Triggers use their measured 0 to 1023 range, scaled to 0 to 1 without a dead zone. Raw values are retained.

Capture a stationary baseline, move one axis or trigger at a time through its full travel, and repeat the neutral readings after releasing each control. Compare raw rest ranges, signs, endpoints, and jitter using the logged values. Repeated cached reports are not independent USB samples.

### Non-arming CRSF joystick diagnostic

Physically disconnect the LiPo, remove the propellers, and power the flight controller through USB. Use the existing CRSF wiring from ESP32 UART1 TX GPIO17 to the flight controller's configured serial RX, with a common ground. The diagnostic sends CRSF at 420000 baud, 8N1. Check that the existing Betaflight receiver settings use CRSF and AETR. Leave all settings as they are.

Use the transmitter's startup station MAC as `UAV_XBOX_TX_MAC`. The diagnostic listens on ESP-NOW channel 1, and its receiver station MAC must match the transmitter's existing destination. Build and, for the bench procedure only, flash the UAV board from `Firmware/UAV_Side`. Replace the MAC and `COM_PORT` placeholders.

```powershell
Build-UavFirmware -DiagnosticProfile crsf-joystick -TxMac $stationMac
if (-not $uavBuildDir) { throw 'Build the intended UAV application first.' }
idf.py -C $uavProjectDir -B $uavBuildDir -p COM_PORT flash monitor
```

The `crsf-joystick` profile preserves the raw sign of each assigned axis. The inclusive +/-3000-count dead zone maps to CRSF center (992). The verified stick endpoints map to CRSF low (172) and high (1811). AETR channel 3 (throttle) and all AUX channels are fixed at 172 in every transmitted frame. Controller buttons, triggers, and RY cannot change these channels.

1. With the link established, open Betaflight Configurator's Receiver tab. At rest, roll, pitch, and yaw should be centered. Throttle and AUX1 should stay low.
2. Move LX left/right, LY up/down, and RX left/right one at a time. Only roll, pitch, and yaw respectively should move. Check both endpoints, the return to center, and the physical sign convention. Depending on the existing receiver calibration, the display can differ from raw CRSF units.
3. Move RY, pull both triggers, and press buttons including LB+RB. Throttle and AUX1 must stay at the same low values. Confirm the flight controller remains disarmed and stop the bench check if it does not.
4. Hold one stick off center, then unplug the Xbox controller or switch off the transmitter. The UAV sends frames at 50 Hz only while the last accepted ESP-NOW update is younger than 250 ms. After it expires the UAV stops sending frames. Confirm receiver signal loss and record what Betaflight displays under its existing fallback configuration. A displayed fallback value is not a frame sent by the UAV. Reconnect and verify that fresh packets restore joystick movement with throttle and AUX1 still low.

The ESP-NOW timeout measures accepted radio updates. A responsive USB status endpoint can allow the transmitter to keep forwarding cached stick input even if new USB input reports stop.

### Combined controller application

The root image validates Xbox channel assignments on an electrically isolated flight-controller bench. It uses ESP-NOW channel 1, filters reports against the transmitter station MAC in `main/main.c`, and sends CRSF through UART1. The receiver station MAC must match the transmitter's existing destination.

| Output | Diagnostic source |
| --- | --- |
| Roll, Pitch, Yaw | LX, LY, RX, using the inclusive +/-3000-count dead zone |
| Throttle (AETR channel 3) | Supervised RT mapped from 0 to 1023 onto raw CRSF 172 to 1811 |
| AUX1 (channel 5) | Supervised LB+RB request, raw CRSF 172 when off and 1811 when requested |
| Physical GPIO47 buzzer | A button, 1 kHz PWM |
| AUX2 through AUX12 | Fixed at raw CRSF 172 |

The existing throttle state machine raises AUX1 when it receives a fresh LB+RB press at zero RT after a release. Throttle stays low for the 100 ms dwell. Applying RT during the dwell cancels the request. Releasing either shoulder button lowers both Throttle and AUX1 immediately, even with RT held. The buzzer starts off and turns off on radio expiry.

**Physically disconnect propulsion power, remove the propellers, and power the flight controller through USB.** Use CRSF with AETR on the isolated controller and keep AUX1 unassigned to any Betaflight mode, including ARM. Use the Receiver tab to observe channel movement. [Betaflight Receiver tab](https://betaflight.com/docs/wiki/app/receiver-tab) · [Betaflight Modes tab](https://betaflight.com/docs/wiki/app/auxiliary-tab)

Build from `Firmware/UAV_Side` in an ESP-IDF shell. Verify the transmitter station MAC against `main/main.c` and confirm that `COM5` is the UAV ESP32 before flashing.

```powershell
Build-UavFirmware
if (-not $uavBuildDir) { throw 'Build the intended UAV application first.' }
idf.py -C $uavProjectDir -B $uavBuildDir -p COM5 flash monitor
```

1. With controls released, verify centered Roll, Pitch, and Yaw, low Throttle and AUX channels, and a silent buzzer.
2. Move LX, LY, and RX one at a time and then together. Verify axis assignment, direction, and return to center. Press and release A to check that the physical buzzer follows it and the channel values stay steady.
3. Release both shoulder buttons and RT, then hold LB+RB. Verify that AUX1 rises. Wait at least 100 ms before sweeping RT and verify that Throttle follows the sweep. Check that AUX11 and AUX12 stay low. Release either shoulder button with RT held and verify that AUX1 and Throttle drop. Try pressing the chord with RT already raised and verify that both stay low.
4. With A and the chord held, switch off the transmitter. The receiver stops sending CRSF frames and silences the buzzer when it evaluates the 250 ms radio expiry. Record what Betaflight displays after frame loss. Reconnect with LB+RB held and verify low Throttle and AUX1 until a fresh release and zero-RT press.

Successful transmitter USB status probes can keep cached input circulating after fresh Xbox reports stop. Roll, Pitch, Yaw, Throttle, AUX1, and the buzzer can retain their cached states while ESP-NOW remains live. The 250 ms timeout measures radio freshness. Use this image only on the electrically isolated bench.

### Interlocked controller qualification

This standalone diagnostic uses the combined application's parser, axis calibration, radio supervisor, throttle state machine, buzzer and CRSF transport. LX, LY, and RX drive Roll, Pitch, and Yaw with the existing +/-3000-count dead zone. A drives the GPIO47 buzzer. Channel 3 (Throttle) and every AUX channel, including AUX1, stay at raw CRSF 172. Raw RT, the supervised throttle result, and the simulated arm request go to the console. The former AUX11 and AUX12 displays stay low in this image.

From `Firmware/UAV_Side`, build with the configured transmitter station MAC. Confirm that `COM5` is the UAV ESP32 before using the flash command.

```powershell
Build-UavFirmware -DiagnosticProfile controller-qualification -TxMac $stationMac
if (-not $uavBuildDir) { throw 'Build the intended UAV application first.' }
idf.py -C $uavProjectDir -B $uavBuildDir -p COM5 flash monitor
```

**Physically disconnect propulsion power, remove the propellers, and power the flight controller through USB.** Inspect the existing CRSF/AETR settings and confirm that the ARM range excludes low AUX1. Leave the flight controller settings unchanged.

1. With the transmitter quiet, verify that CRSF is silent and the buzzer is off. Establish the link, verify centered Roll, Pitch, and Yaw at rest, and exercise each axis and the A button. Move RT and exercise LB+RB. Throttle and every AUX, including AUX11 and AUX12, must stay low. Compare the console's raw RT, simulated throttle and arm request with the input gestures.
2. Record the transmitter firmware, controller firmware and receiver log. Compare a stationary neutral position, held nonzero RT, and deliberate input changes. The console records `Link=`, the USB `Report=` byte and when the receiver first observed that byte in the current interval. A baseline after expiry or session change establishes a new observation interval. A repeated report byte can result from stationary input, cached or frozen input, or a counter wrap across missed reports. An advancing `Link=` sequence only confirms radio traffic. If several packets are drained in one cycle, the console shows the latest accepted packet.
3. Correlate the receiver log with a wired USB capture on the same controller. Observe endpoint 0 status completions separately from valid input reports on endpoint 0x82. Check the response to deliberate movement when input seems frozen. No receiver-side report-age cutoff is used because stationary input can legitimately go unreported.
4. Interrupt ESP-NOW and verify that CRSF frames stop and the buzzer goes off after the 250 ms receive-time expiry is evaluated. Reconnect with LB+RB held. The simulated request must stay low until a release is received and a fresh zero-RT press occurs. UART silence and Betaflight's actual fallback behavior are separate observations.

Qualification keeps actual throttle and every AUX channel low. Future operational use requires independent evidence of controller-input freshness and physical verification of link loss and recovery on the flight controller.

## ESP-NOW bench test

1. On the isolated bench, read the **UAV station MAC** from the combined application's startup console.
2. Set the transmitter's `receiver_mac` to that address. Confirm that both boards use channel **1**, then rebuild and flash the transmitter if needed.
3. Send controller reports. Press **A** to enable the buzzer and release it to turn the output off on the next accepted update. Use the Xbox input diagnostic for a decoded report log or qualification for radio and throttle observations.

The receiver setup is powered by a custom battery pack containing **three 1.5 V alkaline cells in series**, providing approximately **4.5 V** to the board's supply input. The buzzer is driven directly from GPIO47 by the firmware's **1 kHz, 50% duty-cycle PWM** when button A is reported as pressed.

![Battery-powered ESP32-S3 receiver, buzzer, wiring, and USB-to-UART bridge](docs/images/bench-setup.jpeg)

The bench uses an **FTDI FT232 USB-to-UART bridge** to monitor **UART0** in **PuTTY** at **115200 baud, 8 data bits, no parity, 1 stop bit, and no flow control**. The photo below shows a historical raw report capture. Use the Xbox input or qualification diagnostic for current report logs.

![PuTTY displaying controller reports received over ESP-NOW and forwarded through UART0](docs/images/putty-controller-reports.jpeg)

## Firmware architecture and files

```text
Firmware/UAV_Side/
|-- CMakeLists.txt, sdkconfig       # Root ESP-IDF build and board configuration
|-- main/                          # Single combined controller app and shared modules
|-- apps/diagnostics/              # Independent ESP-IDF project
|   `-- main/                      # Six diagnostic entry points and local support
|-- tests/                         # Independent native CMake/CTest project
`-- docs/images/                   # Bench reference photos
```

| Main module | Responsibility |
| --- | --- |
| [main.c](main/main.c) | Defines the transmitter MAC and starts the isolated-bench application with `receiver_encode_main()`. |
| [receiver_runtime](main/receiver_runtime.c) | Initializes ESP-NOW, UART and the buzzer. Filters the sender by MAC, timestamps and queues packets, then processes output on the CRSF schedule. Qualification shares this runtime. |
| [receiver_control](main/receiver_control.c) | Admits parsed input through link supervision, updates throttle state, and prepares CRSF and buzzer output. Output metadata carries supervised RT in input units and the Boolean arm request alongside the packed frame. The main encoder maps those values to throttle and AUX1. Qualification keeps those wire channels low and reports the simulated values through UART0. |
| [controller_input](main/controller_input.c) | Validates and parses the controller report and its `Link=` record, exposing raw input values and button flags. |
| [controller_link](main/controller_link.c) | Tracks accepted reports, radio expiry, session and sequence ordering, and observations of the USB report byte. |
| [controller_axes](main/controller_axes.c) | Validates calibration, normalizes raw stick input, and maps LX, LY and RX to the AETR directional channels. |
| [throttle_control](main/throttle_control.c) | Supervises RT and the LB+RB arm request, including release gating, idle dwell, expiry and recovery. |
| [crsf](main/crsf.c) | Encodes RC channels, computes CRC-8/DVB-S2, validates and parses frames, resynchronizes byte streams, and decodes telemetry. |
| [uart_interface](main/uart_interface.c) | Wraps ESP-IDF UART configuration, reads, writes, event queues and teardown. |

The diagnostics have their own [project CMake configuration](apps/diagnostics/CMakeLists.txt) and [component source list](apps/diagnostics/main/CMakeLists.txt).

| Diagnostic profile | Purpose |
| --- | --- |
| `controller-qualification` | [Qualification application](apps/diagnostics/main/controller_qualification.c) sharing the receiver runtime with the main app. Throttle and all AUX channels stay low on the wire. UART0 logs report observations and supervised RT and arm state as simulated outputs. |
| `xbox-input` | [Console characterization](apps/diagnostics/main/controller_input_diagnostic.c) of decoded Xbox reports and calibrated input values. |
| `crsf-joystick` | [Non-arming joystick application](apps/diagnostics/main/crsf_joystick_diagnostic.c) with its [independent directional mapper](apps/diagnostics/main/crsf_joystick.c), also used by host parity tests. |
| `uart-loopback` | [Raw UART test](apps/diagnostics/main/uart_loopback_test.c) of exact byte patterns through the jumper. |
| `crsf-loopback` | [CRSF loopback test](apps/diagnostics/main/crsf_loopback_test.c) of six frame fixtures through the jumper. |
| `crsf-telemetry` | [Receive-only telemetry](apps/diagnostics/main/crsf_telemetry_test.c) with frame rates, UART events, and [telemetry supervision](apps/diagnostics/main/crsf_telemetry_supervision.c) for per-measurement age and link recovery. |

## Software tests

Run from `Firmware/UAV_Side` with CMake, Ninja, and a native GCC or Clang on PATH. The host project keeps assertions enabled in every build type, including Release. Its C tests run without ESP-IDF or FreeRTOS.

```powershell
cmake -S tests -B build/host-tests -G Ninja -D CMAKE_C_COMPILER=gcc -D CMAKE_BUILD_TYPE=Release
cmake --build build/host-tests
ctest --test-dir build/host-tests --output-on-failure
```

Expect six passing CTest entries. To see the individual cases and the final total of 27 from the CRSF executable, run `ctest --test-dir build/host-tests -R '^test_crsf$' -V`.

| Host test | Coverage |
| --- | --- |
| [test_controller_input](tests/test_controller_input.c) | Report parsing, field bounds, and malformed payload rejection. |
| [test_controller_integration](tests/test_controller_integration.c) | Link admission and recovery, packed channel mapping, buzzer state, fixed-low qualification output, and exhaustive mapper parity. |
| [test_crsf](tests/test_crsf.c) | Encoder, parser, telemetry decoders, stream resynchronization, and telemetry supervision. |
| [test_crsf_joystick](tests/test_crsf_joystick.c) | Non-arming joystick channel packing, link expiry, and recovery. |
| [test_input_calibration](tests/test_input_calibration.c) | Endpoints, dead-zone boundaries, asymmetric ranges, and invalid calibration. |
| [test_throttle_control](tests/test_throttle_control.c) | Release gating, zero-RT and idle-dwell protections, link loss, and recovery. |

### Controller integration fixture

The integration fixture and combined bench image parse each payload once with `controller_input_parse()`. The link module in [controller_link.c](main/controller_link.c) owns the accepted sample and its receiver arrival timestamp. It rejects stale, duplicate, and backward updates, and reports a discontinuity on the first update, a session change, or recovery after expiry. The caller filters incoming packets by transmitter MAC before passing them to the receiver control layer.

The axis mapper applies the validated calibration and inclusive +/-3000-count dead zone. The fixture exercises the same encoder as the combined firmware, checking the packed AETR frame, the supervised LB+RB request on AUX1, and the separate buzzer flag used by the GPIO47 driver. A parity test compares all 65,536 stick counts against the independent mapper used by the standalone joystick diagnostic. Both mappers call the same axis normalization function in `controller_axes.c` and retain their own channel mapping logic. [Axis mapper](main/controller_axes.c)

The cached-input case models successful USB status probes with an advancing `Link=` sequence and unchanged `Report=` and control values. A healthy stationary controller can produce the same trace. The bench display continues to show the cached values, while the host preview suppresses frames and clears the simulated request if independent input-freshness evidence is absent or revoked. The tests inject that evidence to exercise the proposed contract. The existing ESP-NOW payload carries no such evidence, and a successful `GET_STATUS` is insufficient.

#### Requirements before operational integration

Before integrating an operational application, verify the strict parser against recorded traffic, including reports with malformed unrelated fields. Preserve the single source, timestamp, session, and sequence admission decision that supplies the stick, throttle, and buzzer outputs.

Treat transport liveness and controller-input liveness as separate requirements. Measure the supported controller's report cadence with stationary sticks, held throttle, and a stalled reporting path. An expiry rule based only on the last changed report would also expire legitimate stationary input. A flight integration requires either a verified freshness signal from the input path or an explicit timeout policy for stationary commands.

Preserve the 250 ms radio expiry. Once it expires or input validity is lost, the host contract suppresses CRSF, clears both arming flags, and turns the buzzer flag off. A valid release on a healthy link instead sends a frame with low throttle and low AUX1. The fixture covers an unverified release, duplicate delivery, a packet processed from the backlog after expiry, and recovery with LB+RB already held. Only a verified release and new press at zero RT can start another arm request. Actual arming, disarming, and fallback behavior are flight-controller decisions.

Before any future operational integration, define how the freshness provider binds evidence to an accepted sample and revokes it between packets. Validate normal stationary commands, a frozen report path with responsive EP0, and USB recovery after a pending control transfer. Define how a delayed packet from a retired session is handled, because random session IDs carry no order. Then verify packet acceptance, the UART frame gap and Betaflight failsafe, valid-release disarming and held-chord recovery, and physical buzzer behavior with propulsion power physically disconnected. The combined diagnostic's physical buzzer is available for bench validation. Use the interlocked qualification build to gather the input and link evidence while actual throttle and AUX1 are fixed low. Once they are satisfied, the operational path can use the host-validated AETR map with supervised RT on throttle and the verified arm request on AUX1.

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

## Validation results

The hardware rows below record earlier isolated-bench runs.

| Validation | Recorded result |
| --- | --- |
| Phase 4B firmware builds | The main application and all six diagnostic images built successfully with the Phase 4A SDK configuration. |
| Phase 4B host software tests | All six CTest executables passed with assertions enabled, including 27 CRSF cases and exhaustive parity across 65,536 stick counts. |
| Raw UART hardware loopback | Passed on the physical ESP32-S3 at 115200 and 420000 baud. The current loopback source selects 420000. |
| CRSF hardware integration | All six synthetic frame loopback cases passed on the physical ESP32-S3. |
| Betaflight 4.5.1 telemetry | Receive-only reception and battery, attitude, and flight-mode decoding verified. A recorded run received 58,994 valid frames with zero detected CRC, length, header, or payload errors. |
| Telemetry link supervision | Physical interruption, stale measurements, and recovery verified. |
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
- The combined and qualification applications filter ESP-NOW by the configured sender MAC over an unencrypted link. ESP-NOW range and latency have not been characterized.

