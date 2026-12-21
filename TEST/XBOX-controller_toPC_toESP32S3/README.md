# Xbox Controller to PC to ESP32-S3

This intermediate diagnostic test checks whether an ESP32-S3 can decode wired Xbox controller reports forwarded by a Windows PC. Its scope is USB report capture, forwarding, and decoder diagnostics. The firmware does not control a UAV.

## Communication architecture

![Xbox controller, Windows PC, and ESP32-S3 communication architecture](docs/images/XBOX_toPC_toESP32.png)

```mermaid
flowchart LR
    Xbox["Wired Xbox controller"]

    subgraph PC["Windows PC"]
        Capture["USBPcap and TShark"]
        Forwarder["PowerShell live forwarder"]
        Sender["PowerShell fixed report sender"]
        Raw["PuTTY Raw viewer<br/>127.0.0.1:8765"]
        Serial["PuTTY Serial console<br/>COM3 at 115200 baud"]
    end

    subgraph Board["ESP32-S3 board"]
        NativeUSB["Native USB Serial/JTAG"]
        Decoder["ESP32-S3 report decoder"]
        Bridge["USB-to-UART bridge"]
    end

    Xbox -->|"USB interrupt IN transfers"| Capture
    Capture -->|"Captured payloads"| Forwarder
    Forwarder -->|"Hexadecimal capture lines over TCP"| Raw
    Forwarder -->|"Binary reports over USB (COM4)"| NativeUSB
    Sender -->|"One fixed report over USB (COM4)"| NativeUSB
    NativeUSB --> Decoder
    Decoder -->|"Decoded output over UART0"| Bridge
    Bridge -->|"USB serial output"| Serial
```

The two PowerShell scripts use the native USB port one at a time. The PuTTY Raw viewer is used only for live capture.

## Project structure

- The [ESP32 firmware README](ESP32_Firmware/README.md) covers the ESP-IDF configuration, USB receiver, report format, and decoder.
- The [PC forwarder README](PC_Forwarder/README.md) covers the PowerShell scripts and their settings.

## Test setup

1. Connect both ESP32-S3 ports to the Windows PC with USB data cables. Check the assigned ports in Windows Device Manager. The diagram and commands use these example assignments.

   | Board connection | Example port | Purpose |
   | --- | --- | --- |
   | USB-to-UART | `COM3` | Flash the firmware and read decoded output at 115200 baud |
   | Native USB Serial/JTAG | `COM4` | Send binary reports from the PC scripts to the firmware |

2. From an ESP-IDF terminal in `ESP32_Firmware`, build and flash the firmware. Substitute your USB-to-UART port for `COM3` as needed.

   ```powershell
   idf.py build
   idf.py -p COM3 flash
   ```

3. Open the USB-to-UART port in PuTTY **Serial** mode at 115200 baud or run `idf.py -p COM3 monitor` from the ESP-IDF terminal. Use one console application at a time.
4. Keep the native USB port free for the script you plan to run. If it differs from `COM4`, update the corresponding [serial settings](PC_Forwarder/README.md#configuration).

## Integration checks

Run the fixed test report first to check the native USB input and decoder before adding live USB capture. The execution policy option in both commands applies to the PowerShell process started by that command.

### Fixed test report

1. Make sure the live forwarder is stopped and the UART console is open. From the integration test folder (`TEST/XBOX-controller_toPC_toESP32S3`), launch the fixed report sender.

   ```powershell
   powershell.exe -NoProfile -ExecutionPolicy Bypass -File ".\PC_Forwarder\Send-XboxTestFrame.ps1"
   ```

2. Type `send` at the prompt to transmit one report. Compare the UART console line with the [expected decoded output](ESP32_Firmware/README.md#expected-decoded-output).

A matching line verifies reception and decoding for this fixed input. This check can run without an Xbox controller connected.

### Live controller input

1. Install TShark and USBPcap, then connect the Xbox controller to the Windows PC with a USB data cable. In Wireshark, click the gear beside the USBPcap interface and look for the controller under **Attached USB Devices**. An entry such as `[20] Xbox Controller` gives a device address of `20`. Close the dialog without starting a capture. Recheck the address after reconnecting the controller or changing its USB port.
2. From the integration test folder (`TEST/XBOX-controller_toPC_toESP32S3`), launch the forwarder with the controller's address and capture interface. Use `-TsharkPath` if TShark is installed outside the script's default Wireshark location.

   ```powershell
   powershell.exe -NoProfile -ExecutionPolicy Bypass -File ".\PC_Forwarder\Forward-XboxUsbReports.ps1" -DeviceAddress 20 -UsbInterface "\\.\USBPcap1"
   ```

3. Open a separate PuTTY session in **Raw** mode at `127.0.0.1:8765` to start capture. If you passed `-ViewerPort`, use that port in PuTTY. The Raw viewer shows captured bytes. The UART console shows decoded reports.
4. Press and release A, then squeeze and slowly release both triggers. Find a forwarded 48-byte report with header `20 00 <sequence> 2C`. Match its report sequence number to `Report=` in the UART console. The viewer shows the third byte in hexadecimal, so `8A` corresponds to `Report=138`. For a fully released report, bytes at offsets 6 through 9 should read `00 00 00 00`, and the matching UART line should show `LT=0 RT=0`.
5. Press `Ctrl+C` in PowerShell to stop capture and release the native USB port.

## Troubleshooting

- **Stale CMake configuration after moving or copying the project.** From an ESP-IDF terminal in `ESP32_Firmware`, run the following commands. `fullclean` clears the generated build directory, including the CMake cache, and preserves `sdkconfig`. If you configured a custom build directory, use the same `-B <directory>` for both commands. [ESP-IDF fullclean documentation](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-guides/tools/idf-py.html#delete-the-entire-build-contents-fullclean)

  ```powershell
  idf.py fullclean
  idf.py build
  ```

- **Serial port missing, busy, or access denied.** Verify the native USB port in Device Manager and check the port configured in the script. Close any other script or terminal using that port.
- **Raw viewer stays blank when you press A.** Check the controller address and USBPcap interface. If the interface is missing, check that USBPcap is installed. If USBPcap reports a permissions error, retry from a PowerShell session opened as administrator.
- **No decoded line.** Verify that the firmware is flashed and running, the two USB cables are connected to the expected ports, and the UART terminal is open at 115200 baud. If the fixed test report works, check the header and length of the live reports. The forwarder accepts a broader range of payloads than the decoder. [Live input filter](PC_Forwarder/README.md#forward-live-controller-input)
- **Unexpected decoded values.** Compare the captured bytes and the UART line for the same report sequence number. The last visible UART line can belong to an earlier report. [Firmware report format](ESP32_Firmware/README.md#report-format)

## Recorded observations

In an earlier bench test, printing one line per button made the UART console fall behind. The current decoder prints one summary line per complete report. The repository has no paired capture and UART logs confirming the final trigger release or the fixed test report output.
