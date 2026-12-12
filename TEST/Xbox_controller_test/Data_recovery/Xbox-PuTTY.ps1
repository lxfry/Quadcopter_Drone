[CmdletBinding(DefaultParameterSetName = 'XInput')]
param(
    [ValidateRange(1024, 65535)]
    [int]$Port = 8765,

    [Parameter(ParameterSetName = 'XInput')]
    [ValidateRange(0, 3)]
    [int]$Slot = 0,

    [Parameter(Mandatory, ParameterSetName = 'USB')]
    [string]$UsbInterface,

    [Parameter(Mandatory, ParameterSetName = 'USB')]
    [ValidateRange(1, 127)]
    [int]$DeviceAddress,

    [Parameter(ParameterSetName = 'USB')]
    [string]$TsharkPath = 'C:\Program Files\Wireshark\tshark.exe'
)

$ErrorActionPreference = 'Stop'
$usbMode = $PSCmdlet.ParameterSetName -eq 'USB'
if ($usbMode) {
    if (-not (Test-Path -LiteralPath $TsharkPath -PathType Leaf)) {
        throw "TShark not found at $TsharkPath. Install Wireshark with TShark and USBPcap, or pass -TsharkPath."
    }
} elseif (-not ('XboxPutty.XInput' -as [type])) {
    Add-Type -TypeDefinition @'
using System.Runtime.InteropServices;

namespace XboxPutty {
    [StructLayout(LayoutKind.Sequential)]
    public struct State {
        public uint Packet;
        public ushort Buttons;
        public byte LT, RT;
        public short LX, LY, RX, RY;
    }

    public static class XInput {
        [DllImport("xinput1_4.dll", ExactSpelling = true)]
        public static extern uint XInputGetState(uint slot, out State state);
    }
}
'@
}

$listener = [Net.Sockets.TcpListener]::new([Net.IPAddress]::Loopback, $Port)
$client = $null
$writer = $null

try {
    $listener.Start()
    Write-Host "In PuTTY select Raw, host 127.0.0.1, port $Port. Press Ctrl+C here to stop."
    while (-not $listener.Pending()) {
        Start-Sleep -Milliseconds 100
    }

    $client = $listener.AcceptTcpClient()
    $client.NoDelay = $true
    $client.SendTimeout = 2000
    $writer = [IO.StreamWriter]::new($client.GetStream(), [Text.Encoding]::ASCII)
    $writer.NewLine = "`r`n"
    $writer.AutoFlush = $true

    if ($usbMode) {
        $writer.WriteLine("USB IN | device $DeviceAddress | seconds, endpoint, payload (hex)")
        $filter = "usb.device_address == $DeviceAddress && usb.endpoint_address.direction == 1 && usb.transfer_type == 0x01 && usb.capdata"
        & $TsharkPath -n -l -i $UsbInterface -Y $filter -T fields -e frame.time_relative -e usb.endpoint_address -e usb.capdata |
            ForEach-Object { $writer.WriteLine(($_ -replace "`t", '  ')) }
        if ($LASTEXITCODE -ne 0) {
            throw "TShark stopped with exit code $LASTEXITCODE. See its output above."
        }
    } else {
        $writer.WriteLine("XInput slot $Slot | Windows-decoded controller state")
        $writer.WriteLine('Buttons are a hex bitmask. LT/RT: 0..255. Stick axes: -32768..32767.')
        $state = New-Object XboxPutty.State
        $lastPacket = $null
        $connected = $null
        $buffer = [byte[]]::new(256)

        while ($true) {
            if ($client.Client.Poll(0, [Net.Sockets.SelectMode]::SelectRead)) {
                if ($client.Available -eq 0) { break }
                # Ignore keystrokes from the terminal.
                $null = $client.Client.Receive($buffer)
            }

            $result = [XboxPutty.XInput]::XInputGetState([uint32]$Slot, [ref]$state)
            if ($result -eq 0) {
                if ($connected -ne $true) { $writer.WriteLine('Controller connected.') }
                $connected = $true
                if ($state.Packet -ne $lastPacket) {
                    $writer.WriteLine(('{0:HH:mm:ss.fff}  state={1}  buttons=0x{2:X4}  LT={3} RT={4}  LX={5} LY={6}  RX={7} RY={8}' -f
                        (Get-Date), $state.Packet, $state.Buttons, $state.LT, $state.RT,
                        $state.LX, $state.LY, $state.RX, $state.RY))
                    $lastPacket = $state.Packet
                }
                Start-Sleep -Milliseconds 8
            } elseif ($result -eq 1167) {
                if ($connected -ne $false) { $writer.WriteLine('Waiting for controller. Connect it or check the XInput slot.') }
                $connected = $false
                $lastPacket = $null
                Start-Sleep -Milliseconds 250
            } else {
                throw "XInputGetState returned error $result."
            }
        }
    }
} finally {
    if ($null -ne $client) { $client.Dispose() }
    $listener.Stop()
}
