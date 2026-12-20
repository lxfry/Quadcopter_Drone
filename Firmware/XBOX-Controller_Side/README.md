# Xbox Controller Transmitter Firmware

## Overview

The ESP32-S3 reads a wired Xbox controller over USB and sends button, trigger, and stick reports over ESP-NOW to the [UAV receiver firmware](../UAV_Side/README.md). USB status probes gate transmission, and each message carries a link session ID and update sequence for receiver-side supervision.

![Wired Xbox controller connected to the ESP32-S3 transmitter on a breadboard, with a USB power bank](docs/images/xbox-controller-transmitter.png)

*The ESP32-S3 transmitter is shown with the wired Xbox controller and USB power bank.*

## Technical Specifications

| Parameter | Value |
| --- | --- |
| Transmitter | ESP32-S3, 160 MHz CPU, FreeRTOS at 100 Hz |
| Supported controller | Xbox Series, VID `0x045E`, PID `0x0B12` |
| USB Host | Interface `0`, alternate setting `0`, IN `0x82`, OUT `0x02`, control endpoint `0` |
| Wireless | ESP-NOW over 2.4 GHz Wi-Fi, station mode, channel `1` by default |
| Nominal update rate | 20 Hz (50 ms minimum between USB status probe starts) |
| USB supervision timing | 10 ms capture event wait, 100 ms status probe deadline |
| Serial console | UART0, 115200 baud |
| Software dependencies | ESP-IDF 6.1.0 and Espressif USB Host 1.6.1, as recorded in [`dependencies.lock`](dependencies.lock). USB Host 1.6.1 requires ESP-IDF 5.5.3 or later. |

## Software Architecture

```mermaid
flowchart LR
    Controller["Wired Xbox controller"] -->|"USB input reports"| USB["xbox_usb<br/>Capture and supervision"]
    USB -->|"Raw report"| Decode["xbox_report<br/>Validate and decode"]
    Decode -->|"Decoded report"| USB
    USB -->|"Synchronous callback after a valid status probe"| App["main<br/>Application coordination"]
    App -->|"Report, session, and sequence"| Format["controller_message<br/>Serialize the payload"]
    Format -->|"Payload and byte count"| App
    App -->|"Submit payload"| Radio["espnow_tx"]
    Radio -->|"ESP-NOW"| Receiver["UAV receiver"]
```

At startup, `main` initializes the radio, prints the local configuration, and starts the USB host task. The host task handles enumeration, and a separate USB client task processes transfers and invokes the application callback. Call `xbox_usb_start()` once at startup with a non-null callback. The report pointer is valid for the duration of that callback.

## Hardware Setup

- ESP32-S3 board with access to its native USB host interface.
- A supported wired Xbox controller and a USB data cable or host adapter.
- A USB host connection that supplies the controller's VBUS power.
- An ESP-NOW receiver running the [UAV receiver firmware](../UAV_Side/README.md).

Connect the controller to the native USB host port. Use the transmitter's serial connection to read the startup banner and verify that the controller is detected.

## Firmware Structure

```text
XBOX-Controller_Side/
|-- CMakeLists.txt
|-- sdkconfig
|-- dependencies.lock
|-- main/
|   |-- CMakeLists.txt
|   |-- idf_component.yml
|   |-- main.c
|   |-- xbox_usb.c / xbox_usb.h
|   |-- xbox_report.c / xbox_report.h
|   |-- controller_message.c / controller_message.h
|   `-- espnow_tx.c / espnow_tx.h
`-- tests/
    |-- CMakeLists.txt
    |-- test_xbox_report.c
    |-- test_controller_message.c
    `-- test_controller_integration.c
```

| Module | Responsibility |
| --- | --- |
| [`main.c`](main/main.c) | Starts ESP-NOW and USB capture, prints the startup banner, and coordinates formatting and submission of each supervised report. |
| [`xbox_usb.c`](main/xbox_usb.c), [`xbox_usb.h`](main/xbox_usb.h) | Handles controller discovery, startup, transfers, supervision, cleanup, and link sessions. |
| [`xbox_report.c`](main/xbox_report.c), [`xbox_report.h`](main/xbox_report.h) | Validates and decodes input reports and defines the shared button masks. |
| [`controller_message.c`](main/controller_message.c), [`controller_message.h`](main/controller_message.h) | Maps button bits to names and serializes the payload and link fields. |
| [`espnow_tx.c`](main/espnow_tx.c), [`espnow_tx.h`](main/espnow_tx.h) | Configures Wi-Fi, registers the receiver peer, reads the transmitter's station MAC, and submits payloads to ESP-NOW. |

## Configuration

| Setting | Location and default |
| --- | --- |
| Receiver MAC | Set `receiver_mac` in [`main/espnow_tx.c`](main/espnow_tx.c) to the receiver's station MAC. The default is `E8:F6:0A:A8:D5:68`. |
| Wi-Fi channel | Set `ESPNOW_CHANNEL` in [`main/espnow_tx.c`](main/espnow_tx.c). The default is `1`. Both boards must use the same channel. |
| Controller identification | `XBOX_USB_VENDOR_ID` and `XBOX_USB_PRODUCT_ID` in [`main/xbox_usb.c`](main/xbox_usb.c). Other controller variants may also require changes to endpoints, startup commands, or the input report layout. |
| USB timing | `XBOX_USB_CAPTURE_EVENT_WAIT_MS`, `XBOX_USB_PROBE_PERIOD_MS`, and `XBOX_USB_PROBE_DEADLINE_MS` in [`main/xbox_usb.c`](main/xbox_usb.c). |
| Verbose report logging | Set `XBOX_TX_LOG_REPORTS` to `1` in [`main/main.c`](main/main.c) and rebuild to log each successful payload submission. The default is `0`. Warnings and errors remain enabled. |

The transmitter station MAC shown in the startup banner must match the sender filter set in [the main UAV receiver application](../UAV_Side/main/main.c). Wi-Fi power saving is disabled to reduce controller update latency. The USB client logs readiness after initialization, then logs device identification and active-controller disconnects.

## USB and ESP-NOW Protocols

### GIP startup

The client queues the first IN read before sending these Game Input Protocol (GIP) commands over OUT. It checks each OUT transfer's completion status before proceeding. The fourth byte of the four-byte GIP header gives the payload length.

| Step | Bytes sent | Purpose |
| --- | --- | --- |
| 1 | `05 20 00 01 00` | Power on the controller. [Microsoft GIP USB power command](https://learn.microsoft.com/en-us/openspecs/windows_protocols/ms-gipusb/8eaad00e-97e6-4ae0-86fa-471131649d70) |
| 2 | `0A 20 01 03 00 01 14` | Turn on the controller LED. [Microsoft GIP USB LED command](https://learn.microsoft.com/en-us/openspecs/windows_protocols/ms-gipusb/ec312389-2e05-4915-85ed-0e8fe9c3d33b) |
| 3 | `06 20 02 02 01 00` | Signal authentication complete. |

### Xbox input report

The transmitter accepts exactly 48 bytes with header `20 00 <sequence> 2C`. The decoder reads the zero-based offsets below.

| Offset | Field | Encoding |
| --- | --- | --- |
| 2 | Controller report sequence | Unsigned byte |
| 4-5 | Buttons | Little-endian unsigned 16-bit mask |
| 6-7, 8-9 | Left and right triggers | Little-endian unsigned 16-bit values |
| 10-11, 12-13 | Left stick X and Y | Little-endian signed 16-bit two's complement |
| 14-15, 16-17 | Right stick X and Y | Little-endian signed 16-bit two's complement |

### Supervision and link sessions

The USB client caches the latest valid report and reuses the 64-byte IN transfer buffer. Once controller startup finishes and a valid report is cached, it issues `GET_STATUS` on endpoint 0 using a separate control transfer. A successful two-byte reply processed before the 100 ms deadline allows one update. A failed, late, or incorrectly sized reply stops capture. On cleanup, the client halts and flushes pending IN and OUT endpoints and waits for pending callbacks before freeing transfers and releasing the interface.

A capture starts with a new link session and an update sequence of zero. The sequence increments before each supervised update. LB and RB together form the arm request (mask `0x3000`). Releasing either after both were held regenerates the session and resets the update sequence, so the receiver can detect a release between updates.

### ESP-NOW payload

Each datagram contains two ASCII lines with the exact separators shown below.

```text
Report=12 | LT=0 RT=0 | L=(0,0) R=(0,0) | Buttons=A,LB
Link=0123abcd:00000001
```

| Field | Encoding |
| --- | --- |
| `Report` | USB controller report sequence as unsigned decimal |
| `LT`, `RT` | Raw trigger values as unsigned decimal. The receiver accepts 0-1023. |
| `L`, `R` | Raw signed decimal stick pairs `(X,Y)`, without normalization or dead zones |
| `Buttons` | Comma-separated names ordered as `A,B,X,Y,Menu,View,Up,Down,Left,Right,LB,RB,LClick,RClick`. The value is `none` when no supported button is pressed. |
| `Link` | Session ID and update sequence, each eight lowercase hexadecimal digits, separated by a colon |

Each line ends with LF (`\n`). The transmitted length includes both line endings and excludes the terminating C null byte.

## Build and Flash

From this directory, open an ESP-IDF terminal. The project uses the existing root [`sdkconfig`](sdkconfig), which selects `esp32s3`.

```sh
idf.py build
idf.py -p PORT flash monitor
```

Replace `PORT` with the transmitter's serial port, for example `COM5`. Exit the serial monitor with `Ctrl+]`.

## Unit Tests

The [native C99 suite](tests/CMakeLists.txt) runs without ESP32 hardware, ESP-IDF, or FreeRTOS. Release builds keep assertions enabled.

| Executable | Coverage |
| --- | --- |
| [`test_xbox_report`](tests/test_xbox_report.c) | Report validation, little-endian decoding, button masks, and analog boundaries. |
| [`test_controller_message`](tests/test_controller_message.c) | Exact payload bytes and length, button order, hexadecimal fields, and buffer errors. |
| [`test_controller_integration`](tests/test_controller_integration.c) | Decode and format round trips through the existing [UAV receiver parser](../UAV_Side/main/controller_input.c), including numeric boundaries and invalid inputs. |

With CMake 3.22 or later, Ninja, and native GCC on your PATH, run the following from this directory. Use `clang` in place of `gcc` if needed.

```sh
cmake -S tests -B build/host-tests -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=gcc
cmake --build build/host-tests --config Release
ctest --test-dir build/host-tests -C Release --output-on-failure --verbose
```

Release verification passed for **3 executables, 11 test cases, and 133,232 fixtures**.

## Validation and Known Limitations

**Confirmed**

- The main firmware built successfully, was flashed onto the ESP32-S3, and operated normally with the wired Xbox controller and quadcopter.
- Firmware builds were verified with the installed locked dependencies.

**Outstanding and known limitations**

- Comprehensive failure-condition testing and a fresh dependency download from the component registry remain unverified.
- **USB input freshness.** A successful status probe confirms that the USB control endpoint responded. Cached input has no age limit. If input reports stall while probes keep succeeding, the transmitter can continue sending the last controls with new link sequence numbers.
- **Pending transfers.** The probe deadline is evaluated when completion is processed. A transfer that stays pending can suppress updates and delay cleanup.
- **Wireless security and delivery.** The ESP-NOW peer is unencrypted. `ESP-NOW queued` confirms local submission only. Link-loss handling is documented on the [UAV receiver side](../UAV_Side/README.md#software-architecture).
