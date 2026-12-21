# Xbox Controller to ESP32-S3 USB Host Test

## Introduction

This standalone bench test checks whether the ESP32-S3 can enumerate a wired Xbox controller, receive its input reports directly through native USB Host, and decode them for a serial console. In the [earlier PC forwarding test](../XBOX-controller_toPC_toESP32S3/README.md), Windows captured and forwarded the reports. Here, the PC connects only for programming and serial diagnostics. The firmware's scope is input decoding and logging.

## Hardware setup

| Hardware | Connection and use |
| --- | --- |
| ESP32-S3-DevKitC-1 N32R16V | Native USB hosts the controller. The separate USB-to-UART connector links UART0 to the PC and powers the board in this setup. |
| Microsoft Xbox wireless controller | Operated in wired mode using a USB-C data cable and a host adapter on the board's native USB connector. |
| Windows PC with PuTTY | Connected to the board's USB-to-UART port with a USB data cable for flashing and serial diagnostics. |
| Modified USB adapter and soldered jumper | Supplies the controller's USB VBUS from the board's 5 V header. USB provides the shared ground. The adapter model was not recorded. |

![Bench setup with the wired Xbox controller, ESP32-S3 board, and Windows PC](docs/images/XBOX_toESP32.png)

Native USB uses GPIO19 for D− and GPIO20 for D+. The USB-to-UART connector serves the serial bridge. [Espressif DevKitC-1 schematic](https://dl.espressif.com/dl/schematics/SCH_ESP32-S3-DevKitC-1_V1.1_20220413.pdf)

### Historical VBUS arrangement

The bench notes identify the diode in the board's native USB power path as the reason the board could not supply VBUS to the controller through that port. The bench bypassed that path with a soldered jumper from the board's 5 V header directly to the host adapter's VBUS contact. The jumper supplies power independently of the firmware.

> [!WARNING]
> With power disconnected, verify the adapter pinout and solder joint. The jumper must go to VBUS (5 V). Keep it clear of D+, D−, and GPIO pins. For this bench setup, power the board through its USB-to-UART connection and reserve the modified native USB connection for the controller. Connecting that modified port to another powered USB host can backfeed the host's supply.

## Communication architecture

```mermaid
flowchart LR
    Xbox["Wired Xbox controller"]
    subgraph Board["ESP32-S3-DevKitC-1"]
        Native["Native USB Host"]
        Decode["Report decoder"]
        UART["UART0"]
        Bridge["USB-to-UART bridge"]
    end
    PC["Windows PC<br/>PuTTY serial console"]
    Native -->|"Startup commands (0x02 OUT)"| Xbox
    Xbox -->|"Input reports (0x82 IN)"| Native
    Native --> Decode --> UART --> Bridge
    Bridge -->|"USB serial at 115200 baud"| PC
```

## Firmware architecture

`app_main()` starts `usb_host_task()`. After installing the USB Host library and registering an asynchronous client, the host task starts `usb_client_task()`. The two application tasks then run concurrently. Device and transfer callbacks run inside `usb_host_client_handle_events()` in the client task. [Firmware source](main/main.c) · [ESP-USB Host guide](https://docs.espressif.com/projects/esp-usb/en/latest/esp32s3/usb_host.html)

| Function | Responsibility |
| --- | --- |
| `app_main()` | Starts the USB Host task. |
| `usb_host_task()` | Initializes the built-in USB PHY and host library, registers the client, starts its task, and services library events such as enumeration. |
| `usb_client_task()` | Handles client events, opens enumerated devices, checks their descriptors, and closes each device handle after use. |
| `usb_client_event_cb()` | Saves a newly enumerated device address or flags removal of the active controller. |
| `read_xbox_packets()` | Claims the interface, manages startup and report transfers, validates reports, and cleans up on exit. |
| `xbox_transfer_done()` | Clears the pending flag for a completed IN or OUT transfer. |
| `print_report()` | Decodes a validated report and prints one summary line. |

The client requires VID `0x045E` and PID `0x0B12`. It claims interface `0`, alternate setting `0`, and uses endpoint `0x82` for controller-to-host IN transfers and `0x02` for host-to-controller OUT transfers. It allocates a reusable 64-byte transfer buffer for each direction and queues a 64-byte IN request before sending any startup command. The three OUT commands are submitted in order and each uses the same transfer object after its previous transfer has completed.

```mermaid
flowchart TD
    Start["app_main() starts USB Host task"]
    subgraph Host["USB Host task"]
        Init["Install host library and initialize USB PHY"]
        Register["Register async client and start client task"]
        Library["Service USB library events including enumeration"]
        Init --> Register --> Library
        Library --> Library
    end

    subgraph Client["USB client task including callbacks"]
        Wait["Handle client events<br/>NEW_DEV callback saves device address"]
        Address{"New device address?"}
        Open["Open device and read descriptor"]
        Match{"VID and PID match?"}
        Claim{"Claim interface 0, alternate setting 0"}
        Queue["Allocate transfers and submit first IN request"]
        Send["Submit next OUT startup command if available"]
        Pump["Handle client events<br/>Transfer callback clears pending flag<br/>DEV_GONE callback flags active device removal"]
        Stop{"Disconnected or transfer error?"}
        Input{"IN transfer complete?"}
        Valid{"48 bytes and matching header?"}
        Print["Decode and print one UART line"]
        Resubmit["Resubmit IN transfer"]
        Clean["Halt and flush pending endpoints<br/>Drain callbacks, free transfers, release interface"]
        Close["Close device handle"]

        Wait --> Address
        Address -->|No| Wait
        Address -->|Yes| Open
        Open -->|Open failed| Wait
        Open --> Match
        Match -->|Yes| Claim
        Match -->|No or descriptor error| Close
        Claim -->|Success| Queue
        Claim -->|Failure| Close
        Queue -->|Success| Send
        Queue -->|Allocation or submit error| Clean
        Send -->|Submit error| Clean
        Send -->|Otherwise| Pump
        Pump --> Stop
        Stop -->|Yes| Clean
        Stop -->|No| Input
        Input -->|No| Send
        Input -->|Yes| Valid
        Valid -->|Yes| Print --> Resubmit
        Valid -->|No| Resubmit
        Resubmit -->|Success| Send
        Resubmit -->|Submit error| Clean
        Clean --> Close --> Wait
    end

    Start --> Init
    Register --> Wait
    Library -.->|"Enumerated device event"| Wait
```

## Controller report format

The decoder accepts a completed IN transfer only when it contains exactly **48 bytes**, with a 4-byte header `20 00 <sequence> 2C` followed by a 44-byte payload. Offsets are zero-based. Multi-byte values are little-endian.

| Byte offset | Field | Interpretation |
| --- | --- | --- |
| 0 | Report type | Must be `0x20` |
| 1 | Flags | Must be `0x00` |
| 2 | Report sequence number | Printed as an unsigned decimal after `Report=`. Any byte value is accepted. |
| 3 | Payload length | Must be `0x2C` (44 bytes) |
| 4–5 | Buttons | Unsigned 16-bit mask |
| 6–7 | Left trigger | Raw unsigned 16-bit value, printed as `LT` |
| 8–9 | Right trigger | Raw unsigned 16-bit value, printed as `RT` |
| 10–11 | Left stick X | Signed 16-bit value |
| 12–13 | Left stick Y | Signed 16-bit value |
| 14–15 | Right stick X | Signed 16-bit value |
| 16–17 | Right stick Y | Signed 16-bit value |
| 18–47 | Remaining payload | Ignored by the decoder |

The reported sequence number comes directly from the header. The firmware keeps no running report count or sequence-gap check. Stick coordinates use two's-complement values from −32,768 to 32,767 and print as `L=(X,Y)` and `R=(X,Y)`.

### Button masks

| Button | Mask | Console label |
| --- | --- | --- |
| Menu | `0x0004` | `Menu` |
| View | `0x0008` | `View` |
| A | `0x0010` | `A` |
| B | `0x0020` | `B` |
| X | `0x0040` | `X` |
| Y | `0x0080` | `Y` |
| D-pad Up | `0x0100` | `Up` |
| D-pad Down | `0x0200` | `Down` |
| D-pad Left | `0x0400` | `Left` |
| D-pad Right | `0x0800` | `Right` |
| Left bumper | `0x1000` | `LB` |
| Right bumper | `0x2000` | `RB` |
| Left stick press | `0x4000` | `LClick` |
| Right stick press | `0x8000` | `RClick` |

Bits 0 and 1 are ignored. Pressed buttons are listed with commas, and `Buttons=none` means all mapped bits are clear.

## Build and flash

Use an ESP-IDF **6.1.0** environment with the ESP32-S3 toolchain. The checked-in configuration targets `esp32s3`, uses a 2 MB flash setting, disables PSRAM, and sets the primary console to UART0 at 115200 baud. The manifest declares `espressif/usb`, and the lock resolves it to **1.6.1**. Keep the checked-in configuration and lock file for reproducibility. If the component is missing locally, ESP-IDF downloads it from the registry during configuration. [SDK configuration](sdkconfig) · [Component manifest](main/idf_component.yml) · [Dependency lock](dependencies.lock) · [Espressif USB 1.6.1](https://components.espressif.com/components/espressif/usb/versions/1.6.1/readme?language=en)

Connect the PC to the board's USB-to-UART port. Check its COM port in Windows Device Manager and close PuTTY if it has that port open. Run these commands from this test folder in an ESP-IDF terminal. [ESP-IDF command reference](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-guides/tools/idf-py.html)

```powershell
idf.py build
idf.py -p COM3 flash
```

`COM3` is an example. In PuTTY, select **Serial** and open the same USB-to-UART port at **115200 baud, 8 data bits, no parity, 1 stop bit, and no flow control**.

## Test procedure

1. Set up the board and controller as described under [Hardware setup](#hardware-setup). Leave the controller disconnected while opening the PuTTY serial console. Reset the board if you need to see the startup log.
2. Wait for `USB client ready. Plug in the controller.` Connect the controller to native USB and confirm that the console logs `VID=0x045E PID=0x0B12`.
3. Press and release mapped buttons while watching `Buttons`. Move each stick and watch `L=(X,Y)` and `R=(X,Y)`. Squeeze and release each trigger and check `LT` and `RT`. For slow releases, record whether a new report shows that trigger returning to zero.
4. Save the PuTTY log if recording results. For a separate reconnect check, unplug and reconnect the controller and record whether enumeration and decoded lines resume.

## Test results

![Recorded PuTTY output showing the left trigger returning to zero and the decoded button field clearing](docs/images/XBOX_toESP32_Results.png)

- **Observed in the capture.** The left trigger reaches `LT=1023` and returns to `LT=0` at `Report=193`. The button field changes from `A,B,RB` to `none`. Both stick pairs are printed with signed coordinates, and their values stay constant in this excerpt. `RT` stays at zero.
- **Bench test notes.** The firmware was built and flashed, native USB Host initialized, the controller enumerated, and input reports were received. The notes also record checks of buttons, sticks, and triggers.
- **Coverage still unverified from the capture.** The image confirms those specific left-trigger and button changes. Full button and axis coverage, right-trigger response, repeatable slow release, and recovery after reconnection require separate evidence.

The [LaTeX report section](../../Report/LateX/main.tex#L789) records the same left-trigger and button observations and identifies slow-release repeatability and reconnection as open checks.

## Limitations

- Controller identification, interface, endpoints, and the 48-byte format are fixed. Compatibility is limited to devices and reports that match those assumptions. For example, Microsoft's typical gamepad report uses a 14-byte payload, which this decoder would skip. [Microsoft GIP Gamepad Input Report specification](https://learn.microsoft.com/en-us/openspecs/windows_protocols/ms-gipusb/ff8092de-b56e-4bbc-8e6e-71957afa9172)
- No deadzone or normalization is applied. Small stick offsets can appear at rest.
- Earlier bench tests intermittently left a nonzero value on the console after slow trigger release. The recorded return to zero confirms one release. Repeatability remains open.
- Device removal triggers a cleanup path in the code. Reliable capture after unplugging and reconnecting remains unverified.
