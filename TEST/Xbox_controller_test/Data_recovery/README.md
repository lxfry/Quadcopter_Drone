# Xbox-PuTTY — Viewing Xbox controller input on Windows

## What the script does

[Xbox-PuTTY.ps1](Xbox-PuTTY.ps1) reads Xbox controller input on a Windows PC and streams it as text to PuTTY. By default, the script listens on `127.0.0.1:8765`, an address accessible only from the same PC. PuTTY connects in **Raw** mode and displays the text it receives. To use a different port, pass `-Port` to the script and enter the same port in PuTTY.

The script has two modes. The default mode shows button, trigger, and stick values as Windows interprets them. The optional USB capture mode shows incoming USB payload bytes in hexadecimal.

## Default mode — View buttons, triggers, and sticks

1. Connect the Xbox controller directly to the PC with a USB data cable.
2. Open PowerShell in the folder containing `Xbox-PuTTY.ps1` and run the following command.

   ```powershell
   powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File ".\Xbox-PuTTY.ps1"
   ```

3. Leave PowerShell open. In PuTTY, set the connection type to **Raw**, the host to `127.0.0.1`, and the port to `8765`. Click **Open**. This is a local TCP connection, so there is no COM port or baud rate to enter.
4. Press a button, squeeze a trigger, or move a stick. To stop the script, press **Ctrl+C** in PowerShell.

Once PuTTY connects, the script polls the selected Windows XInput slot. It prints the initial state when it detects a controller and another line whenever the XInput packet number changes.

Holding **A** and fully pressing the left trigger produces a line like this.

```text
14:32:18.204  state=37  buttons=0x1000  LT=255 RT=0  LX=0 LY=0  RX=0 RY=0
```

- `state` is the XInput packet number, which changes when the controller state changes.
- `buttons` is a hexadecimal bitmask that combines all held buttons.
- `LT` and `RT` are the left and right triggers, from 0 to 255.
- `LX`, `LY`, `RX`, and `RY` are the horizontal and vertical axes of the left and right sticks, from -32768 to 32767.

The script checks XInput slot 0 by default. If it keeps waiting for a controller, check that Windows detects it. If multiple controllers are connected, try adding `-Slot 1`, `-Slot 2`, or `-Slot 3` to the command.

### XInput button masks

Each pressed digital button sets its bit in `buttons`. For example, `0x1100` means **A** (`0x1000`) and **LB** (`0x0100`) are both held. `0x0000` means no digital button bits are set. [Microsoft Learn — `XINPUT_GAMEPAD.wButtons`](https://learn.microsoft.com/en-us/windows/win32/api/xinput/ns-xinput-xinput_gamepad#members)

| Button | Hex mask |
| --- | --- |
| D-pad Up | `0x0001` |
| D-pad Down | `0x0002` |
| D-pad Left | `0x0004` |
| D-pad Right | `0x0008` |
| Start (Menu) | `0x0010` |
| Back (View) | `0x0020` |
| Left stick press (LS) | `0x0040` |
| Right stick press (RS) | `0x0080` |
| Left bumper (LB) | `0x0100` |
| Right bumper (RB) | `0x0200` |
| A | `0x1000` |
| B | `0x2000` |
| X | `0x4000` |
| Y | `0x8000` |

Microsoft reserves the remaining bits. The Xbox/Guide and Share buttons have no documented mask in `wButtons`. Trigger positions appear in the separate `LT` and `RT` fields.

## Optional mode — View USB payload bytes

This mode streams incoming interrupt transfers for the selected USB device when TShark exposes the payload in `usb.capdata`. The XInput button masks above apply to default mode only. [Wireshark USB field reference](https://www.wireshark.org/docs/dfref/u/usb.html)

1. Install the capture tools once.

   - Download the [Wireshark Windows installer](https://www.wireshark.org/download.html).
   - Keep Wireshark and TShark selected. After the Npcap page in the main Wireshark wizard, select **Install USBPcap**. Npcap is for network capture and is optional for this USB test.
   - Finish the installation and restart Windows after installing USBPcap.
   - If TShark is installed outside `C:\Program Files\Wireshark`, use its actual path in the interface-listing command below and pass it to the script with `-TsharkPath`.

2. Find which USBPcap interface your controller is connected to.

   - Plug the Xbox controller directly into the PC with a USB data cable.
   - In Wireshark, click the gear beside **USBPcap1** on the welcome screen. Under **Attached USB Devices**, look for **Xbox Controller**. If it is absent, check **USBPcap2** and any other USBPcap interfaces.
   - Note the interface name shown at the top of that window. In our test it was `USBPcap1`.
   - In PowerShell, run the following command to list the full interface names.

     ```powershell
     & "C:\Program Files\Wireshark\tshark.exe" -D
     ```

   - Copy the full name beside the matching USBPcap entry, such as `\\.\USBPcap1`. Use that name in `-UsbInterface`. In our test, passing the list number selected a network adapter even though USBPcap1 was listed at that number.

3. Find the controller’s USB device address in the same Wireshark window.

   - Read the number in square brackets next to **Xbox Controller** under **Attached USB Devices**. In our test, the entry was `[6] Xbox Controller`, so we used `-DeviceAddress 6`. This number is separate from the interface name and from any list number shown by TShark.
   - Close the Wireshark dialog without starting a capture. Leave the controller plugged in. If you unplug it or move it to another USB port, check the interface and address again before running the script.

4. Start the script in USB capture mode.

   - If the default script is still running, press **Ctrl+C** in PowerShell and close the old PuTTY window.
   - Open PowerShell in the folder containing `Xbox-PuTTY.ps1`. Run the command below, using the full interface name and device address you just found. The values shown are the pair that worked in our test.

     ```powershell
     powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File ".\Xbox-PuTTY.ps1" -UsbInterface "\\.\USBPcap1" -DeviceAddress 6
     ```

5. Open PuTTY and verify the capture.

   - Leave PowerShell running. In PuTTY, select **Raw**, enter `127.0.0.1` as the host and `8765` as the port, then click **Open**.
   - The script starts TShark after PuTTY connects. PuTTY displays a `USB IN` header with the device address before the first matching packet arrives. Check the TShark output in PowerShell for capture errors.
   - Press and release **A** a few times with the sticks and triggers still. Each capture line shows seconds since capture started, the USB endpoint, and the incoming payload in hex. In our test the endpoint was `0x82`. In a payload starting with `20`, count from that first byte. The fifth byte went from `10` with **A** pressed to `00` when released. Shorter lines starting with `03` or `0D` can appear while the controller sits idle.
   - If PowerShell says it is capturing on a network adapter, stop the script and check the full USBPcap interface name. If PuTTY only shows the header, check the controller address again. If PuTTY says **Connection refused**, check that the script is still running and that PuTTY is using `127.0.0.1` and port `8765`.
   - To stop the capture, press **Ctrl+C** in PowerShell.

Both modes display a live stream. To save it, enable session logging in PuTTY before opening the connection. The script accepts one PuTTY connection per run. If you close PuTTY, stop the script if it is still running and start it again before reconnecting.
