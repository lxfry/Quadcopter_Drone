# Windows Xbox Controller Forwarder

These PowerShell scripts write binary reports to the ESP32-S3's native USB Serial/JTAG port. Wiring, console setup, and test steps are in the [integration README](../README.md#test-setup).

| Script | Report source | Dependencies | Serial writes |
| --- | --- | --- | --- |
| [`Send-XboxTestFrame.ps1`](Send-XboxTestFrame.ps1) | Fixed 48-byte report | PowerShell | One report after confirmation |
| [`Forward-XboxUsbReports.ps1`](Forward-XboxUsbReports.ps1) | Wired Xbox controller | PowerShell, TShark, USBPcap, and an initial connection to the loopback TCP viewer | Each captured payload beginning with `20 00` |

## Configuration

The live forwarder accepts these command-line parameters.

| Parameter | Default | Meaning |
| --- | --- | --- |
| `-UsbInterface` | `\\.\USBPcap1` | USBPcap capture interface |
| `-DeviceAddress` | Required | USB device address from 1 to 127 |
| `-ViewerPort` | `8765` | TCP viewer port from 1024 to 65535 on `127.0.0.1` |
| `-TsharkPath` | `C:\Program Files\Wireshark\tshark.exe` | Path to the TShark executable |

The fixed report sender declares no command-line parameters. Both scripts hard-code `COM4`, 115200 baud, and a 2000 ms serial write timeout. To use a different native USB port, edit the `SerialPort` constructor in the live forwarder or `$portName` in the fixed report sender. Update the live forwarder's `SENT COM4` label if you change its port.

## Fixed test report

The sender previews the destination port, expected values, and all 48 bytes in hexadecimal. If the trimmed response matches `send` case-insensitively, it opens the port, writes the report once, and closes the port. Any other response cancels the write.

The header is `20 00 01 2C`, with report sequence number 1 and a 44-byte payload. The nonzero payload fields are shown below. Offsets start at zero and the fields are little-endian.

| Byte offset | Bytes | Decoded value |
| --- | --- | --- |
| 4–5 | `10 00` | Button A pressed |
| 8–9 | `00 02` | Right trigger at 512 |
| 10–11 | `18 FC` | Left stick X at −1000 |

The remaining payload bytes are zero.

## Forward live controller input

TShark filters for USB interrupt IN transfers with `usb.capdata` at the configured USB device address. The script forwards the entire transfer payload as raw bytes if its first two bytes match `20 00`. These are the first two bytes of the Xbox Gaming Input Protocol (GIP) header.

- `0x20` is the GIP message type used for gamepad input reports, which carry button, trigger, and thumbstick states.
- `0x00` is the GIP flags byte for a single-packet, non-system message from the primary device with no acknowledgement requested.

See Microsoft's [GIP over USB Gamepad Input Report specification](https://learn.microsoft.com/en-us/openspecs/windows_protocols/ms-gipusb/ff8092de-b56e-4bbc-8e6e-71957afa9172).

The firmware expects `20 00 <sequence> 2C` and collects 44 bytes after that header. Microsoft's typical `20 00 <sequence> 0E` report passes the forwarder's prefix check, but its 14-byte payload length fails the firmware's header check. [Firmware report format](../ESP32_Firmware/README.md#report-format)

Capture starts after the first viewer connects. The viewer shows the relative capture time, USB endpoint, and payload bytes in hexadecimal. `SENT COM4` means the script completed the serial write. `VIEW` marks a payload displayed only in the viewer. Forwarding continues if the viewer disconnects after capture has started.
