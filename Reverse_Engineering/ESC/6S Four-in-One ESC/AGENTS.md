# 6S Four-in-One ESC schematic requirements

Apply these requirements when creating or revising the KiCad 10 schematic for this project. The current Rev A drawing is the reference for page layout and signal flow. [Design notes](DESIGN.md) · [Editable project](6S%20Four-in-One%20ESC.kicad_pro) · [Rendered schematic](validation/schematic.pdf)

## Root schematic and external connections

- Make page 1 a wired system schematic. Show the power block and separate controller/gate-driver and inverter/phase-feedback blocks for Motors 1–4. Use actual hierarchical sheet pins and wires so the power, command, gate-drive, and feedback paths can be traced on the root sheet.
- Align J001 (PACK+), J002 (battery negative), and J003 (flight-controller connector) in one vertical column at the far left, to the left of the BUS+ and GND trunks.
- Show all 12 motor phase pads on page 1. Group them by motor and label each group A, B, and C. Wire each pad to its inverter output and show the branch back to the corresponding driver sense input.
- Use an eight-position JST GH connector for J003. Match the physical pin order below when selecting the symbol, footprint, and harness.

| Pin | Signal | Requirement |
| --- | --- | --- |
| 1 | GND | Ground shared with the flight controller. |
| 2 | BAT | Raw PACK+ direct from the 6S battery, upstream of the current-sense shunt. Use a flight controller with a VBAT input rated for a fully charged standard 6S pack at 25.2 V. |
| 3 | CMD1 | Command to Motor 1. |
| 4 | CMD2 | Command to Motor 2. |
| 5 | CMD3 | Command to Motor 3. |
| 6 | CMD4 | Command to Motor 4. |
| 7 | CUR | Analog pack-current output. This measurement excludes flight-controller supply current because BAT branches off upstream of the shunt. |
| 8 | NC | Explicit no-connect marker. Keep it unwired and reserve it for a future telemetry revision. |

## Child-sheet drawing conventions

- Wire components directly within each functional circuit. Use labels at sheet boundaries or where additional wiring would make the drawing harder to follow. Use junction dots for connected branches and a consistent left-to-right signal flow.
- **Power and current sense.** Draw the battery input, shunt, TVS, and bulk capacitors as one circuit. Draw the full 5 V buck with its input and output capacitors, catch diode, inductor, bootstrap capacitor, and feedback divider visibly wired. Wire the 5 V output directly to the 3.3 V LDO input and show both LDO bypass capacitors. Wire the current-sense amplifier, its supply bypass capacitor, and output RC filter through to CUR.
- **Controller and gate driver.** Wire PWM, enable, and fault directly between the MCU and driver. Draw the programming header, reset bias, decoupling, charge pump, and configuration resistors with visible connections. Keep one physical four-pin C2 header per MCU for programming, debugging, and recovery.
- **Inverter and phase feedback.** Draw three aligned half-bridges per motor with shared BUS+ and GND rails. Wire each series gate resistor and gate-to-source pull-down to its MOSFET. Connect each phase node directly to its back-EMF divider and filter. Use the same layout for all four motors.

## Design and verification

- Design around a 6S LiPo input. Verify device pinouts and application circuits against manufacturer datasheets. Prefer orderable Mouser parts and record exact manufacturer part numbers, footprints, and sourcing links in the BOM.
- Review the rendered pages for readability, run KiCad ERC, and check the exported netlist against the intended connections. For a visual redraw, compare pin-to-net connections before and after. For a functional change, verify the intended differences and check for unintended ones.
