# Quadcopter Controller Link Firmware

The quadcopter firmware consists of two ESP32-S3 projects. The transmitter reads a wired Xbox Series controller over USB and sends input over ESP-NOW. The UAV receiver validates the reports and converts them to CRSF RC channels for the flight controller over UART.

```mermaid
flowchart LR
    Controller["Wired Xbox controller"] -->|"USB"| Transmitter["ESP32-S3<br/>Transmitter"]
    Transmitter -->|"ESP-NOW"| Receiver["ESP32-S3<br/>UAV receiver"]
    Receiver -->|"CRSF over UART"| FlightController["Flight controller"]
```

## Firmware projects

| Project | Role |
| --- | --- |
| [Xbox Controller Transmitter](XBOX-Controller_Side/README.md) | Reads buttons, triggers, and sticks over USB Host. A successful USB status probe allows the latest valid report to be sent with a session ID and update sequence, nominally at 20 Hz. |
| [UAV Receiver](UAV_Side/README.md) | Filters reports by sender MAC and checks their contents, session, sequence, and age. Outputs packed CRSF channels at a nominal 50 Hz and drives the buzzer when button A is pressed. |

### Xbox controller transmitter

![Wired Xbox controller, ESP32-S3 transmitter on a breadboard, and USB power bank](XBOX-Controller_Side/docs/images/xbox-controller-transmitter.png)

### UAV receiver

![ESP32-S3 receiver with its red LED lit beside the quadcopter battery strap](UAV_Side/docs/images/receiver-location.png)

## Hardware and setup

1. Use two ESP32-S3 boards and a supported wired Xbox Series controller (USB VID/PID `045E:0B12`). The transmitter needs a native USB Host connection that supplies power to the controller. Both projects record ESP-IDF 6.1.0.
2. Set the transmitter's destination to the receiver's station MAC in [the transmitter radio configuration](XBOX-Controller_Side/main/espnow_tx.c). Set the receiver's sender filter to the transmitter's station MAC in [the receiver entry point](UAV_Side/main/main.c). Both boards use Wi-Fi channel 1 by default.
3. Build and flash each project from its own directory. Follow the [receiver build and hardware isolation instructions](UAV_Side/README.md#build-and-flash) and the [transmitter build instructions](XBOX-Controller_Side/README.md#build-and-flash). Both serial consoles run at 115200 baud.

## Diagnostics and host tests

The receiver has four diagnostic profiles for inspecting Xbox input, verifying UART loopback, reading CRSF telemetry, and checking receiver behavior with throttle and auxiliary outputs held low. See the [receiver diagnostic profiles](UAV_Side/README.md#diagnostic-applications).

Both projects provide native CMake/CTest suites that run without ESP32 hardware or ESP-IDF. The transmitter tests cover USB report decoding, payload formatting, and compatibility with the receiver parser. The receiver tests cover report validation, link handling, channel mapping, throttle supervision, and CRSF encoding and decoding. See the [transmitter tests](XBOX-Controller_Side/README.md#unit-tests) and [receiver tests](UAV_Side/README.md#host-side-tests).

## Link behavior and validation limits

The receiver stops sending CRSF frames and silences the buzzer after 250 ms without a fresh accepted radio report. The flight controller determines its own failsafe response. The timeout measures radio report freshness. Successful USB status probes can keep cached controller input circulating even if new USB input reports stop.

The ESP-NOW peer is unencrypted, and successful local submission does not confirm delivery. End-to-end USB input freshness, radio range and latency, flight-controller failsafe behavior, and flight qualification remain open validation items in the project documentation. See [transmitter validation](XBOX-Controller_Side/README.md#validation-and-known-limitations) and [receiver validation](UAV_Side/README.md#validation-and-known-limitations).
