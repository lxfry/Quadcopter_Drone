# Quadcopter Drone

Custom ESP32-S3 radio control system using an Xbox controller, ESP-NOW and CRSF.

![ESP32-S3](https://img.shields.io/badge/ESP32--S3-007ACC?style=flat)
![ESP-NOW](https://img.shields.io/badge/ESP--NOW-555555?style=flat)
![Embedded C](https://img.shields.io/badge/Embedded_C-555555?style=flat)
![Betaflight](https://img.shields.io/badge/Betaflight-555555?style=flat)

## Project Overview

This project was initiated on 5 November 2026 as a personal engineering challenge to develop a functional quadcopter before Christmas.

The main objective is to develop practical expertise in hardware electronics, embedded systems and wireless communication through the design and integration of a custom radio control system based on an Xbox controller and two ESP32-S3 microcontrollers communicating over ESP-NOW.

The project covers hardware selection, electronic reverse engineering, embedded firmware development, communication protocols and system integration. Commercial flight electronics are used for the first prototype, with the longer-term objective of developing custom UAV electronic hardware.

<table align="center">
  <tr>
    <td align="center" valign="top" width="50%">
      <img src="docs/images/assembled-quadcopter-with-propellers.png" width="100%" alt="Assembled quadcopter with orange propellers and an onboard ESP32-S3 receiver">
      <br>
      <sub>Assembled quadcopter with propellers, a strapped LiPo battery, and the onboard ESP32-S3 receiver.</sub>
    </td>
    <td align="center" valign="top" width="50%">
      <img src="docs/images/xbox-controller-esp32-transmitter-with-power-bank.png" width="100%" alt="Wired Xbox controller connected to an ESP32-S3 transmitter powered by a USB power bank">
      <br>
      <sub>Wired Xbox controller and breadboard-mounted ESP32-S3 transmitter powered by a USB power bank.</sub>
    </td>
  </tr>
  <tr>
    <td align="center" valign="top" width="50%">
      <img src="docs/images/quadcopter-frame.png" width="100%" alt="Carbon-fiber quadcopter frame with four mounted motors and the propellers removed">
      <br>
      <sub>Four brushless motors mounted on the carbon-fiber frame and wired to the 4-in-1 ESC.</sub>
    </td>
    <td align="center" valign="top" width="50%">
      <img src="docs/images/betaflight-workbench.png" width="100%" alt="Betaflight Configurator on the workbench beside the quadcopter and ESP32-S3 receiver">
      <br>
      <sub>Betaflight Configurator and the ESP32-S3 receiver on the workbench during integration testing.</sub>
    </td>
  </tr>
</table>

### Demonstration Videos

**Betaflight Receiver Channel Test**

https://github.com/user-attachments/assets/529b1fd1-d196-4b45-8d17-27360d929308

**Xbox-Controlled Quadcopter Bench Test**

https://github.com/user-attachments/assets/10603cbe-273a-44bb-a139-2f898e3e4add

**Initial Indoor Flight**

https://github.com/user-attachments/assets/6f5eba5d-9a27-45a8-a6ac-60817c9b9317


## System Architecture

### High-Level Architecture

```mermaid
flowchart LR
    subgraph Ground["Ground Control Station"]
        Xbox["Xbox Series Controller"]
        TX["ESP32-S3 RC Transmitter"]
        Xbox <-->|"USB / GIP"| TX
    end

    subgraph Airborne["Airborne System"]
        RX["ESP32-S3 RC Receiver"]
        FC["GEPRC GEP-F405-HD V3 Flight Controller"]
        ESC["GEPRC TAKER H60_BLS 4-in-1 ESC"]
        Motors["4 × BLDC Motors"]
        RX -->|"CRSF / UART"| FC
        FC -->|"DShot600"| ESC
        ESC -->|"Three-phase motor drive"| Motors
    end

    TX -->|"ESP-NOW / 2.4 GHz"| RX
```

### Hardware Configuration

| Subsystem | Manufacturer | Component |
| --- | --- | --- |
| Xbox controller | Microsoft | Xbox Series Wireless Controller, wired over USB (`045E:0B12`) |
| RC transmitter | Espressif | ESP32-S3-DevKitC-1-N32R16V |
| RC receiver | Espressif | ESP32-S3-DevKitC-1-N32R16V |
| Flight controller | GEPRC | GEP-F405-HD V3 (GP107136) |
| ESC | GEPRC | TAKER H60_BLS 60 A 4-in-1 (GP107137), listed target `B_X_30` |
| Motors | GEPRC | 4 × SPEEDX2 2207E (GP107296) |
| Propellers | GEMFAN | Vannystyle 5136-3 (WG000180) |
| Battery | GEPRC | Storm2.0 LiPo (GP108167, 150C) |
| Airframe | - | Mark4 5-inch carbon-fiber frame, 225 mm wheelbase |
| Buzzer | Same Sky | CPT-1368-80WT |

[Bill of materials](BOM.xlsx)

<p align="center">
  <img src="docs/images/flight-controller-stack.png" alt="GEPRC flight controller mounted above the 4-in-1 ESC with the motor leads soldered to the ESC" width="520">
  <br>
  <sub>GEPRC GEP-F405-HD V3 flight controller above the TAKER H60_BLS 4-in-1 ESC, with the motor leads soldered to the ESC.</sub>
</p>

### Communication Architecture

| Interface | Protocol | Purpose |
| --- | --- | --- |
| Xbox controller ↔ RC transmitter | USB / GIP | The controller sends buttons, triggers, and stick positions. The transmitter sends startup commands and exchanges USB status requests and replies. |
| RC transmitter → RC receiver | ESP-NOW / 2.4 GHz | Carries controller inputs and link supervision fields to the quadcopter. |
| RC receiver → flight controller | CRSF / UART | Sends packed RC channels to Betaflight. |
| Flight controller → ESC | DShot600 | Sends individual motor commands. Bidirectional DShot is disabled. |
| ESC → motors | Three-phase motor drive | The ESC switches each motor's three phase leads to produce torque. |

Stock BLHeli_S for the listed `B_X_30` target uses sensorless six-step (trapezoidal) commutation with back-EMF zero-crossing detection. [GEPRC ESC specifications](https://geprc.com/product/geprc-taker-h60_bls-60a-4in1-esc/) · [ESC board study](Reverse_Engineering/ESC/GEPRC_ESC_Technical_Notes.pdf) · [BLHeli_S target build](https://github.com/bitdump/BLHeli/blob/master/BLHeli_S%20SiLabs/Hex%20files/B_X_30_REV16_7.HEX) · [BLHeli_S motor-control source](https://github.com/bitdump/BLHeli/blob/master/BLHeli_S%20SiLabs/BLHeli_S.asm)

[Transmitter firmware](Firmware/XBOX-Controller_Side/README.md) · [Receiver firmware](Firmware/UAV_Side/README.md)

## System Characteristics and Performance

### General System Characteristics

| Characteristic | Value |
| --- | --- |
| Airframe class | 5-inch |
| Wheelbase | 225 mm |
| Battery configuration | 6S LiPo |
| Nominal battery voltage | 22.2 V |
| Maximum battery voltage (fully charged) | 25.2 V |
| Battery capacity | 1400 mAh |
| Nominal battery energy | 31.08 Wh |
| Motor KV rating | 1960 KV |
| Flight controller firmware | Betaflight 4.5.1 |

### RC Link Characteristics

The rates below are nominal firmware settings.

| Characteristic | Value |
| --- | --- |
| Wireless protocol | ESP-NOW |
| Operating frequency | 2.4 GHz |
| Wi-Fi channel | 1 |
| Nominal transmitter update rate | 20 Hz |
| Nominal CRSF output rate | 50 Hz |
| CRSF serial baud rate | 420,000 baud |
| CRSF channel capacity | 16 channels |
| CRSF channel resolution | 11 bits per channel |
| Ground station telemetry | Not implemented |

### Experimental Performance

| Characteristic | Result |
| --- | --- |
| Communication range | Not characterized |
| End-to-end latency | Not measured |
| Packet loss rate | Not measured |
| Flight endurance | Not measured |
| All-up weight | Not measured |

## Repository Structure

| Directory / File | Description |
| --- | --- |
| [Firmware/](Firmware/README.md) | ESP32-S3 transmitter and receiver firmware, including diagnostics and unit tests. |
| [Reverse_Engineering/](Reverse_Engineering/README.md) | Hardware analysis, reconstructed schematics and technical documentation of the ESC and flight controller. |
| [TEST/](TEST/) | Experimental projects covering Xbox controller characterization, USB communication and early firmware development. |
| [Report/](Report/README.md) | LaTeX engineering report covering the project methodology, component selection and development process. |
| [docs/](docs/) | Photographs, demonstration videos, datasheets, application notes and third-party technical references. |
| [BOM.xlsx](BOM.xlsx) | Complete hardware bill of materials. |
| [High_Level_Electrical_Architecture.drawio](High_Level_Electrical_Architecture.drawio) | Editable high-level electrical architecture. |

## Project Status & Roadmap

### Current Status

The first quadcopter prototype is fully assembled and has successfully demonstrated indoor flight using the custom Xbox-based radio control system.

| Milestone | Status |
| --- | --- |
| Hardware assembly and electrical integration | Completed |
| Xbox controller USB communication | Validated |
| ESP-NOW wireless communication | Demonstrated |
| CRSF integration with Betaflight | Demonstrated |
| Motor control | Demonstrated |
| CRSF telemetry reception through a diagnostic | Demonstrated |
| Initial indoor flight | Completed |
| Outdoor flight testing | Pending |

Detailed test results and known limitations are documented in the [transmitter firmware README](Firmware/XBOX-Controller_Side/README.md#validation-and-known-limitations) and the [receiver firmware README](Firmware/UAV_Side/README.md#validation-and-known-limitations).

### Development Roadmap

**Next development phase**

- Validate flight-control reliability and failsafe behavior.
- Conduct initial outdoor flight tests.
- Characterize wireless communication performance and flight endurance.
- Integrate telemetry feedback to the ground station.

**Long-term objectives**

- Improve hardware integration through dedicated custom PCBs.
- Develop a custom flight controller and ESC.
