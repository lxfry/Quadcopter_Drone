# Quadcopter Drone

> [!WARNING]
> **Work in progress.** The Xbox controller successfully drove a motor on the bench with a LiPo connected. The complete quadcopter is still under development and has yet to fly.

A personal electronics and embedded systems project to build a 5-inch, 6S quadcopter using off-the-shelf flight hardware, a wired Xbox controller, and a custom wireless link.

## Current build · Airframe and bench integration

The carbon-fiber frame has all four motors mounted, with their leads soldered to the 4-in-1 ESC. The Betaflight flight controller is mounted above the ESC. For bench testing, the UAV-side ESP32-S3 is still on a separate breadboard, wired to the flight controller for CRSF communication. The airframe is shown with the propellers off.

The latest powered test exercised the full control path from the wired Xbox controller, across the ESP-NOW link, through the ESP32-S3 receiver and Betaflight to a motor. With the LiPo connected, the Xbox right trigger spun the motor. The firmware currently keeps roll, pitch, and yaw centered.

| Airframe and motors | Flight controller and 4-in-1 ESC |
| :---: | :---: |
| <img src="Documentation/bench-integration/quadcopter-frame.png" alt="Carbon-fiber quadcopter frame with four mounted motors, no propellers, and the exposed ESC" width="360"> | <img src="Documentation/bench-integration/flight-controller-stack.png" alt="Close-up of the flight controller mounted above the ESC, with soldered motor and battery leads visible" width="360"> |
| Four motors mounted on the frame, with their wiring secured along the arms. | Flight-controller stack with the motor leads soldered to the ESC. |

| Betaflight and firmware workbench | Receiver wired to the airframe |
| :---: | :---: |
| <img src="Documentation/bench-integration/betaflight-workbench.png" alt="Betaflight Configurator open beside the ESP32-S3 breadboard and the quadcopter on the workbench" width="360"> | <img src="Documentation/bench-integration/receiver-to-airframe.png" alt="Breadboard-mounted ESP32-S3 receiver connected by jumper wires to the quadcopter flight controller" width="360"> |
| Betaflight Configurator on the laptop, with the ESP32-S3 firmware open on the monitor. | The breadboard receiver sits beside the quadcopter during integration testing. |

## Bench setup

The diagram shows how controller inputs travel to the flight controller.

```mermaid
flowchart LR
    xbox["Xbox controller"] -->|USB| transmitter["ESP32-S3 transmitter"]
    transmitter -->|ESP-NOW| receiver["ESP32-S3 receiver"]
    receiver -->|CRSF| betaflight["Betaflight flight controller"]
```

| Xbox controller and transmitter | UAV receiver and serial monitor |
| :---: | :---: |
| <img src="Firmware/XBOX-Controller_Side/docs/images/controller-bench-test.jpeg" alt="Wired Xbox controller connected to the ESP32-S3 transmitter on the bench" width="360"> | <img src="Firmware/UAV_Side/docs/images/bench-setup.jpeg" alt="ESP32-S3 receiver on a breadboard with a buzzer and serial console" width="360"> |

## Firmware

**Current version · v1.1.3**

| Version | Change |
| --- | --- |
| **v1.1.2** | The receiver sends the Xbox right trigger (**RT**) to Betaflight as **AUX5** at 50 Hz while reports are fresh. A separate USB-only bench build holds the last valid value for display with propulsion power disconnected. |
| **v1.1.3** | With supervision enabled, the transmitter sends periodic ESP-NOW updates even when inputs are stationary, provided the controller still responds to USB status checks. The matching receiver maps **RT** to AETR throttle and **LB + RB** to an arming request on **AUX1**. Roll, pitch, and yaw remain centered, and Betaflight decides whether to arm. Releasing either shoulder button clears the request and lowers throttle. After 250 ms without a fresh accepted update, the receiver clears the request and stops sending CRSF frames. |

The v1.1.3 release offered separate event-driven and supervised transmitter builds. In the current source, a standard `idf.py build` in `Firmware/XBOX-Controller_Side` builds the single, supervised transmitter. See the [transmitter README](Firmware/XBOX-Controller_Side/README.md#build-and-run) for transmitter setup and the [UAV firmware README](Firmware/UAV_Side/README.md#build-and-flash) for receiver build options and bench procedures.

## Test results

| Milestone | Result |
| --- | --- |
| **Controller input** | Verified all 17 buttons and full travel on both triggers in the [Windows controller test](TEST/Xbox_controller_test/Fonctionnal_test/Summary.txt). Decoded and displayed reports on an ESP32-S3 through both the [PC forwarding test](TEST/XBOX-controller_toPC_toESP32S3/README.md) and the [direct USB host test](TEST/XBOX-controller_toESP32/README.md). |
| **Wireless link** | Relayed buttons, triggers, and stick values between two ESP32-S3 boards. The receiver logged the values and activated a buzzer while **A** was pressed. [ESP-NOW bench test](Firmware/UAV_Side/README.md#esp-now-bench-test) |
| **Powered motor control** | Used the Xbox right trigger (**RT**) to spin a motor through Betaflight on the bench with the LiPo connected. |
| **UART and CRSF hardware diagnostics** | Raw UART loopback passed at 115200 and 420000 baud, and all six CRSF loopback cases passed. The receive-only Betaflight 4.5.1 diagnostic decoded battery, attitude, and flight-mode telemetry and verified recovery after a physical interruption. [Recorded hardware results](Firmware/UAV_Side/README.md#validated-functionality) |
| **Host software** | All 27 CRSF tests passed, including RC channel frame encoding. The supervised throttle tests also passed, covering arming and release, stale or out-of-order reports, and link recovery. [Host test sources](Firmware/UAV_Side/tests/) |

## Next milestones

1. Implement flight-controller mappings for the remaining Xbox buttons and sticks.
2. Refactor the transmitter and receiver firmware to make the code easier to read and maintain.

## Project files

| Open | Contents |
| --- | --- |
| [UAV firmware](Firmware/UAV_Side/README.md) · [Xbox transmitter firmware](Firmware/XBOX-Controller_Side/README.md) | Build, flash, and bench procedures for both ESP32-S3 boards |
| [Tests](TEST/) | Windows controller checks, USB report capture, and ESP32-S3 diagnostic projects |
| [Development report](Report/LateX/) | Editable LaTeX report covering component selection, electrical architecture, and bench experiments |
| [Electrical architecture](High_Level_Electrical_Architecture.drawio) · [Bill of materials](BOM.xlsx) | Editable system diagram and parts list |
