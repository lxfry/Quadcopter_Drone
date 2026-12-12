# Quadcopter Drone

A personal electronics and embedded systems project to build a 5-inch, 6S quadcopter using off-the-shelf flight hardware and a wired Xbox controller. Two ESP32-S3 boards form the custom wireless link. The transmitter reads the controller over USB and sends its inputs over ESP-NOW to the onboard receiver.

**Current stage · Bench integration.** Controller inputs reach the receiver wirelessly, and a separate diagnostic build reads CRSF telemetry from Betaflight. Sending control inputs to the flight controller and validating the assembled aircraft are the next milestones.

| Xbox controller and transmitter | UAV receiver and serial monitor |
| :---: | :---: |
| <img src="Firmware/XBOX-Controller_Side/docs/images/controller-bench-test.jpeg" alt="Wired Xbox controller connected to the ESP32-S3 transmitter on the bench" width="360"> | <img src="Firmware/UAV_Side/docs/images/bench-setup.jpeg" alt="ESP32-S3 receiver on a breadboard with a buzzer and serial console" width="360"> |

## What works on the bench

| Milestone | Result |
| --- | --- |
| **Controller input** | Verified all 17 reported buttons on Windows. Decoded and displayed controller reports on an ESP32-S3 through both the [PC forwarding test](TEST/XBOX-controller_toPC_toESP32S3/README.md) and the [direct USB host test](TEST/XBOX-controller_toESP32/README.md). |
| **Wireless link** | Relayed buttons, triggers, and stick values between two ESP32-S3 boards. The receiver logs the values and activates a buzzer while **A** is pressed. [Firmware overview](Firmware/README.md) |
| **Flight-controller telemetry** | Validated receive-only CRSF with Betaflight 4.5.1, including battery, attitude, and flight-mode decoding. All 26 host tests and six hardware CRSF loopback cases passed. [UAV firmware and test results](Firmware/UAV_Side/README.md) |

## ESC reverse engineering

The GEPRC 4-in-1 ESC teardown informed a separate **Rev A** KiCad prototype. Its schematic, BOM, and early PCB placement are documented. Component placement, routing, firmware, and hardware validation remain open.

<img src="Reverse_Engineering/ESC/6S%20Four-in-One%20ESC/validation/ESC-placement-top.png" alt="KiCad rendering of the top side of the Rev A ESC placement study" width="330">

[Rev A design notes and KiCad project](Reverse_Engineering/ESC/6S%20Four-in-One%20ESC/DESIGN.md)

## Next milestones

1. Bench-test the outbound controller input path from the UAV ESP32-S3 to Betaflight.
2. Measure ESP-NOW range, latency, and packet loss. Define and test how the system responds when controller reports stop.
3. Assemble and validate the quadcopter with the selected commercial flight controller and ESC before the first flight.

## Project files

| Open | Contents |
| --- | --- |
| [Firmware](Firmware/README.md) | Build, flash, and bench procedures for both ESP32-S3 boards |
| [Tests](TEST/) | Windows controller checks, USB report capture, and ESP32-S3 diagnostic projects |
| [Development report](Report/LateX/) | Editable LaTeX report covering component selection, electrical architecture, and bench experiments |
| [Electrical architecture](High_Level_Electrical_Architecture.drawio) · [Bill of materials](UAV_BOM.xlsx) | Editable system diagram and parts list |
