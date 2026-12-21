# ESP32-S3 Xbox Controller Report Decoder

This ESP-IDF firmware reads binary Xbox controller reports from the ESP32-S3's native USB Serial/JTAG port. It assembles complete reports and prints the decoded buttons, triggers, and thumbstick axes to the serial console.

## Firmware configuration

The checked-in [`sdkconfig`](sdkconfig) was generated with ESP-IDF 6.1.0 and targets `esp32s3`. The primary console is UART0 at 115200 baud, with native USB Serial/JTAG configured as a secondary output console. See the [integration test setup](../README.md#test-setup) for build, flash, and console instructions.

## Firmware structure

The ESP-IDF project is named `esp32_controller`. Its main component builds `main.c` with the USB Serial/JTAG driver. [Project CMake file](CMakeLists.txt) · [Main component CMake file](main/CMakeLists.txt)

```mermaid
flowchart TD
    Start["app_main()<br/>Install USB Serial/JTAG driver with a 1,024-byte receive buffer"] --> Read["Read up to 64 bytes from native USB"]
    Read -->|No bytes after about 250 ms| Discard["Discard any partial report"]
    Discard --> Read
    Read -->|Bytes received| Append["Append the next byte to the report buffer"]
    Append --> Header{"Exactly four bytes buffered<br/>and header invalid?"}
    Header -->|Yes| Shift["Drop the first byte and keep the last three"]
    Header -->|No| Complete{"48 bytes collected?"}
    Complete -->|Yes| Decode["print_report()<br/>Decode the report sequence number, button mask, triggers, and sticks"]
    Decode --> Output["Print one summary line to the console"]
    Output --> Reset["Clear the report buffer count"]
    Shift --> Remaining{"More bytes in this USB read?"}
    Complete -->|No| Remaining
    Reset --> Remaining
    Remaining -->|Yes| Append
    Remaining -->|No| Read
```

`read_u16_le()` decodes unsigned fields, and `read_stick_axis()` reads signed stick coordinates. `Buttons=none` means all mapped bits are clear. [Firmware source](main/main.c)

## Report format

The decoder expects a 48-byte report consisting of a 4-byte header followed by a 44-byte payload. Byte offsets start at zero. Multi-byte fields are little-endian. For example, `0E 00` decodes to 14.

| Byte offset | Field | Interpretation |
| --- | --- | --- |
| `0` | Message type | Must be `0x20` |
| `1` | Flags | Must be `0x00` |
| `2` | Report sequence number | Printed in unsigned decimal as `Report=`. The decoder accepts any byte value. |
| `3` | Payload length | Must be `0x2C` (44 bytes) |
| `4–5` | Buttons | Unsigned 16-bit mask |
| `6–7` | Left trigger | Raw unsigned 16-bit value |
| `8–9` | Right trigger | Raw unsigned 16-bit value |
| `10–11` | Left stick X | Signed 16-bit value |
| `12–13` | Left stick Y | Signed 16-bit value |
| `14–15` | Right stick X | Signed 16-bit value |
| `16–17` | Right stick Y | Signed 16-bit value |
| `18–47` | Remaining payload | Collected and ignored |

Stick values are interpreted in the range −32,768 to 32,767. The decoder prints the inputs without calibration, scaling, or dead zones. This layout applies to the USB reports used in this test.

### Button masks

| Button | Mask |
| --- | --- |
| Menu | `0x0004` |
| View | `0x0008` |
| A | `0x0010` |
| B | `0x0020` |
| X | `0x0040` |
| Y | `0x0080` |
| D-pad Up | `0x0100` |
| D-pad Down | `0x0200` |
| D-pad Left | `0x0400` |
| D-pad Right | `0x0800` |
| LB | `0x1000` |
| RB | `0x2000` |
| Left stick press (`LClick`) | `0x4000` |
| Right stick press (`RClick`) | `0x8000` |

The decoder ignores bits 0 and 1. Multiple set bits produce a list such as `Buttons=A,LB`.

## Expected decoded output

For the fixed test report, the firmware is expected to print this line on the UART console. [Fixed test report procedure](../README.md#fixed-test-report)

```text
Report=1 | LT=0 RT=512 | L=(-1000,0) R=(0,0) | Buttons=A
```

## Diagnostic limits

Reception and printing run in the same task. The USB driver buffers incoming data while the task prints, so slow console output can delay processing. The decoder validates only three header bytes, so after byte loss, matching bytes inside a payload can be mistaken for a header. It has no checksum validation, sequence-gap detection, or link-loss indication.

The firmware prints only when a complete report arrives. During an idle period the most recent line remains visible in the terminal.
