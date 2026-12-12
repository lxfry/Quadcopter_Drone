# 6S Four-in-One ESC | Rev A

**Status:** electrically connected KiCad 10 prototype schematic for four sensorless three-phase motors. The design accepts a 6S LiPo pack with a 25.2 V full-charge voltage. The engineering starting window is 18–25.2 V at the battery terminals. The lower edge is a design input for review, and firmware must apply an appropriate pack-dependent undervoltage policy.

[Open KiCad](6S%20Four-in-One%20ESC.kicad_pro) · [Schematic PDF](validation/schematic.pdf) · [BOM](BOM.csv) · [ERC](validation/ERC.rpt) · [Exported netlist](validation/netlist.xml) · [Connectivity checks](validation/netlist-check.txt)

[Project schematic requirements](AGENTS.md)

## Design decisions

The photographed GEPRC board provides the four-channel architectural reference. Its board wiring and passive values remain unknown. This design retains the EFM8BB51 family and selects a different gate driver and MOSFET. The original connector, board dimensions, firmware target and advertised current rating do not carry over to Rev A.

| Function | Rev A selection | Design rationale |
| --- | --- | --- |
| MCU, one per motor | Silicon Labs EFM8BB51F16G-C-QFN20R | 16 KB flash, C2 programming, port crossbar, PWM resources and ADC channels for phase sensing. Uses 3.3 V and the datasheet 100 nF plus 1 µF local bypass pair. |
| Gate drive, one per motor | TI DRV8350HRTVT | 6x PWM mode allows a phase to float for sensorless commutation. Built-in charge pump, low-side drive supply, undervoltage lockout, VDS monitoring and fault output. |
| Switches | TI CSD18540Q5B, 24 total | 60 V drain rating gives more transient margin than the 30 V QN3109M6N candidate. The published maximum on-resistance is 2.2 mΩ at 10 V under the datasheet test conditions. Layout, losses and temperature determine usable current. |
| Auxiliary power | TI LMR16020PDDAR and TPS7A2033PDBVR | Discrete buck power stage regulates the battery bus to nominal 5 V, followed by a fixed 3.3 V LDO for the four MCUs and current-sense amplifier. Gate-driver VM and drain reference come directly from the protected bus. |
| Input current telemetry | Bourns CSS2H-5930R-L200F and TI INA293A2IDBVR | The 0.2 mΩ shunt and 50 V/V amplifier produce a nominal 10 mV/A. Separate PCB pickup routes are required at both shunt terminals. |
| Flight controller | JST GH eight-position header | Shared ground, direct pack-voltage feed, four 3.3 V commands, analog current telemetry, and one reserved unwired position. |

[GEPRC ESC technical notes](../GEPRC_ESC_Technical_Notes.pdf) · [Silicon Labs MCU datasheet](https://www.silabs.com/documents/public/data-sheets/efm8bb51-datasheet.pdf) · [Original Fortior driver datasheet](https://datasheet.lcsc.com/datasheet/pdf/c997ad73c96978c51e3956a1eb913532.pdf?productCode=C97683) · [Original uPI MOSFET candidate](https://www.upi-semi.com/upisemi/products/mosfet/low-voltage-power-mosfet-40v/qn3109m6n/)

## Battery input and regulator stages

- PACK+ enters at a wire pad and reaches BUS+ through the 0.2 mΩ shunt. PACK− is GND. An SMCJ28A and two 470 µF, 50 V electrolytics connect across BUS+ and GND. The 28 V TVS has a 45.4 V maximum specified clamp at its rated pulse current. Harness inductance, local overshoot, pulse duration, repetition and regenerative energy determine the actual stress. The TVS is a transient suppressor. An externally fused, keyed battery harness is part of this design's input arrangement. Reverse insertion and sustained regeneration protection are system-level requirements.
- The LMR16020 uses a 41.2 kΩ timing resistor for approximately 600 kHz, a 0.75 V feedback reference with 100 kΩ and 17.8 kΩ to set about 4.96 V, a 10 µH inductor, and a 60 V/5 A B560C Schottky catch diode. A 100 nF bootstrap capacitor connects BOOT to SW. Two nominal 47 µF MLCCs filter the output. The 100 V input MLCCs bypass the converter locally. EN is tied to VIN and PGOOD is intentionally open. Check loop/load behavior with real capacitance under bias and confirm buck SW-node peak voltage in the actual layout.
- The TPS7A2033 has EN tied to the 5 V input and 4.7 µF nominal ceramic capacitors on both sides. The 300 mA device rating is an upper component limit. Check dissipation and load on the assembled board. For example, 150 mA from 5 V to 3.3 V would dissipate approximately 0.25 W in the LDO.
- The INA293 uses the 3.3 V rail and senses PACK+ and BUS+ at the shunt. A 1 kΩ/10 nF filter feeds CUR. At 100 A the nominal output would be 1.0 V and the shunt would dissipate 2.0 W. Those are transfer and loss examples. The telemetry path is unidirectional and saturates near the amplifier's output limits. It does not provide a calibrated trip threshold or report reverse current.

[TI buck datasheet, Figure 22 and §8.2](https://www.ti.com/lit/ds/symlink/lmr16020.pdf#page=19) · [TI 5 V buck evaluation board](https://www.ti.com/tool/LMR16020PEVM) · [TI LDO datasheet](https://www.ti.com/lit/ds/symlink/tps7a20.pdf) · [TI INA293 datasheet](https://www.ti.com/lit/ds/symlink/ina293.pdf) · [Bourns shunt datasheet](https://www.bourns.com/docs/product-datasheets/css2h-5930.pdf) · [TVS clamp specification](https://www.digikey.com/en/products/detail/littelfuse-inc/SMCJ28A/762398)

## Motor channel operation

Each channel has six CSD18540Q5B switches arranged into three half-bridges. The high-side drains connect to BUS+. Each high-side source and low-side drain form a motor phase, and each low-side source returns to GND. Series gate resistors start at 4.7 Ω, with 100 kΩ gate-to-source resistors for static turn-off. These are engineering starting values for this design. Tune during double-pulse and low-power motor testing.

DRV8350 MODE is strapped to GND for 6x PWM. The 18 kΩ IDRIVE strap selects 100 mA source and 200 mA sink, and the 18 kΩ VDS strap selects a nominal 0.10 V fault threshold. This VDS threshold is neither a precise phase-current limit nor a board rating. The hardware variant retries a VDS fault automatically. Firmware must take ENABLE low on a fault and require an explicit rearm policy. Verify resulting timing and both clamp margins. Note the distinct CPH–CPL 47 nF pump capacitor, VCP–VDRAIN 1 µF reservoir, VGLS and DVDD bypass capacitors, and local VM high-frequency and bulk capacitors. No FD6288-style bootstrap networks are used with this driver.

Each phase is attenuated by 180 kΩ/12 kΩ, with a 220 pF ADC filter. The gain is 1/16, giving 1.575 V for a 25.2 V phase and 2.84 V for a 45.4 V excursion before tolerances. The input filter's nominal RC time constant is about 2.48 µs. Firmware must set an ADC reference and acquisition time compatible with this source impedance, sample the floating phase after commutation blanking, and verify clamp/injection behavior during switching and while VDD is ramping. The bus ADC divider is 360 kΩ/12 kΩ, or 1/31. A nominal half-bus crossing expressed in phase ADC units is the sampled bus ADC code multiplied by 31/32.

[TI DRV8350 datasheet, Table 1 and §§8.3, 9.2](https://www.ti.com/lit/ds/symlink/drv8350.pdf) · [TI 60 V MOSFET datasheet](https://www.ti.com/lit/ds/symlink/csd18540q5b.pdf)

### Controller assignment, repeated for each motor

| EFM8 physical pin | Port | Role |
| --- | --- | --- |
| 7, 8 | P1.6, P1.5 | A high-side and low-side command |
| 9, 10 | P1.4, P1.3 | B high-side and low-side command |
| 11, 13 | P1.2, P1.1 | C high-side and low-side command |
| 14, 15 | P1.0, P0.7 | Driver ENABLE and active-low fault |
| 16 | P0.6 | Flight-controller command after 100 Ω series resistance |
| 1, 2, 18 | P0.1, P0.0, P0.4 | Phase A, B and C ADC inputs |
| 17 | P0.5 | Scaled battery bus ADC input |
| 5, 6 | RSTb/C2CK, P2.0/C2D | C2 programming and reset |

The root sheet shows the two battery pads, the twelve motor phase pads, and the flight-controller connector. J003 carries GND, BAT, CMD1, CMD2, CMD3, CMD4, CUR and NC on pins 1–8. BAT connects to PACK+ on the battery side of the shunt and can supply up to 25.2 V from a fully charged standard 6S pack. Use a matching harness and a flight controller with a 6S-rated VBAT input. Because this branch is upstream of the shunt, CUR excludes the flight controller's supply current. Pin 8 is left unwired and reserved for a future telemetry revision. The root wiring connects the power, controller and inverter sheets through hierarchical pins. Each C2 header is 3.3 V target reference, GND, C2CK and C2D on pins 1–4. The battery input is by separate solder pads. The board requires firmware written or ported for these assignments. At reset, an external 1 kΩ resistor holds driver ENABLE low against the MCU's weak pull-up. Firmware should initialize all commands low before arming, verify the enable wake-up interval, configure the hardware PWM crossbar or timer mapping, and implement watchdog, command timeout and fault handling. Sensorless startup needs alignment and a controlled open-loop ramp before handing off to back-EMF timing. The original product's firmware image has not been validated with this pinout.

## Procurement and subsequent engineering checks

The BOM keeps the installed KiCad assignments and adds procurement audit fields, including quantity per board by MPN, a Mouser France lookup, indexed stock evidence, datasheet references where available, and candidate alternates. The 14 battery and motor wire pads are PCB features outside the purchase list. The procurement columns are specific to this review. Running the schematic generator with --write recreates the base BOM, so preserve those columns before regenerating.

### Schematic and procurement review, 5 December 2026

| Pages | Checks and findings |
| --- | --- |
| Root, page 1 | J003 has eight positions. The netlist routes BAT to PACK+, leaves pin 8 explicitly open, and has four distinct command paths. J001, J002 and the twelve phase pads are PCB features. Their copper capacity and geometry require layout review. |
| Battery, rails and current sense, page 2 | TI's buck example supports the 41.2 kΩ timing resistor for 600 kHz. The nominal peak inductor current at 25.2 V input, 5 V output, 600 kHz and 2 A output is about 2.33 A before tolerances. Würth gives 1.8 A typical for 10% inductance loss and 4 A typical for 30% loss. Check the actual auxiliary load and inductor margin before claiming full buck output. The shunt footprint omits the recommended shaped Kelvin pad layout. |
| Four controller/driver pages | Checked the four sets of component assignments and programming headers. For the hardware DRV8350 variant, 18 kΩ to ground selects 100 mA source / 200 mA sink on IDRIVE and a nominal 0.10 V threshold on VDS. Check the local QFN land geometry and stencil before assembly. |
| Four inverter/feedback pages | Checked all 24 MOSFET assignments and exported terminal-to-footprint pad mappings. The MOSFET footprint groups the connected drain terminals on pad 5. Confirm the copper and solder-mask geometry against the TI package drawing before layout release. |

The indexed sources showed stock on Mouser France for 12 of 34 specified part numbers and on other Mouser storefronts for five. Two snapshots showed zero stock, two parts were flagged obsolete, and 13 had insufficient stock evidence. Counts are for unique MPNs. Some indexed evidence is months old, and delivery to a French address was not verified. The CSV retains the evidence age and source where available. Confirm cut-tape quantities, regional restrictions and shipment at checkout.

- C009 and C010 use an obsolete 4.7 µF MLCC. The BOM proposes TDK C2012X7R1C475K125AB with matching nominal rating and package. Confirm effective capacitance under bias.
- C012 uses a 10 nF MLCC reported obsolete. The BOM proposes KEMET C0603C103K5RACTU with matching nominal rating and package. Live stock remains to be confirmed.
- C024, C040, C056 and C072 use an EEU-FR1J470 for which the French snapshot reported zero. The taped EEU-FR1J470H matches the physical and electrical series. Stock evidence for this alternate conflicts.
- J003's exact JST header showed zero in the indexed US result. France availability remains open. The drawing retains the specified eight-position JST GH interface.
- R001's Bourns footprint remains a layout hold. Use the manufacturer pad drawing and define where the two sense traces pick up the voltage before releasing the PCB.

 The local gate-driver land pattern follows TI RTV0032E. The Bourns shunt land is provisional and must be replaced or reviewed against the manufacturer's shaped Kelvin layout. Footprint links and pad numbers passed the exported-netlist check. Vendor package geometry, stencil apertures, connector orientation and copper clearances require a separate PCB review.

[MCU at Mouser](https://www.mouser.co.uk/en/ProductDetail/Silicon-Labs/EFM8BB51F16G-C-QFN20R?qs=7D1LtPJG0i1YtOF8%2FGpTRw%3D%3D) · [Gate driver at Mouser](https://www.mouser.com/en/ProductDetail/Texas-Instruments/DRV8350HRTVT?qs=lc2O%252BfHJPVZ7TWQGLawIxw%3D%3D) · [MOSFET at Mouser](https://au.mouser.com/ProductDetail/Texas-Instruments/CSD18540Q5B?qs=NRIcxvoDUteMaKTIEMaARQ%3D%3D) · [Inductor at Mouser](https://www.mouser.com/en/ProductDetail/Wurth-Elektronik/744314101?qs=rS3zZhy2AQNBQs6qJaP9sA%3D%3D) · [Current-sense amplifier at Mouser](https://www.mouser.com/es/ProductDetail/Texas-Instruments/INA293A2IDBVR?qs=xZ%2FP%252Ba9zWqZxMy8ftzYiIg%3D%3D)

KiCad 10.0.8 reported **0 ERC errors and 0 warnings** under the saved project settings. The ERC report lists four ignored checks, including footprint-filter matching. The design contains ten sheets, 246 BOM references and 163 connected nets. Fifteen intentionally open terminals are the buck PGOOD, LDO NC, J003 pin 8, four driver NCs and eight unused MCU pins. The extracted netlist independently confirmed each bridge's gate drive, source, phase and drain paths, the regulator stages and the FC interface.

The hardware still needs a routed PCB with short commutation loops, Kelvin drain/source pickups, local bus and driver capacitors, continuous return paths, and a thermally sized copper/via structure. Current capability depends on stackup, FET temperature, solder joints, wiring, airflow and load duty cycle. After footprint and layout review, verify 5 V/3.3 V with the gates disabled, then verify low-energy switching, transient waveforms, fault shutdown, and thermal behavior with a motor and a controlled bench setup. No PCB, firmware, physical prototype or 60 A operating result was produced at this schematic stage.

## PCB mechanical placement study

The editable [PCB placement study](6S%20Four-in-One%20ESC.kicad_pcb) uses the GEPRC-published 42 × 45.7 mm envelope and four 4 mm non-plated holes on 30.5 × 30.5 mm centres. KiCad coordinates for the hole centres are 84.75 and 115.25 mm on each axis. The GEPRC grommets reduce the mounting opening to about 3 mm. Grommets and fasteners are outside the 3D assembly. [GEPRC mechanical specification](https://geprc.com/product/geprc-taker-h60_bls-60a-4in1-esc/)

BAT+ and BAT− are at one short edge, opposite the flight-controller connector. The twelve phase pads are on the perimeter, with the original motor quadrants retained. Confirm cable bend radii and grommet clearance in the frame. The board file has six copper layers and uses a nominal 1.6 mm board thickness for the mechanical study. Copper weights, dielectric thicknesses, laminate, current-carrying plane allocation and thermal construction require a fabrication stackup and electrical review.

The study places 138 schematic footprints inside the outline, 67 on the front and 71 on the back. The remaining 108 are parked to the right of the outline and listed in the [staged reference list](validation/placement-staged.txt). These include power-stage parts, so none of the four motor channels is released. The current footprint set has about 3,885 mm² of combined rectangular courtyard bounds in the packing check, versus 3,839 mm² of raw area on both faces before holes, keepouts and routing. Courtyard bounds are a placement estimate. The checked placement leaves room to evaluate revised packaging choices.

The [STEP placement preview](validation/ESC-placement.step) and [front](validation/ESC-placement-top.png) and [back](validation/ESC-placement-bottom.png) renders include only footprints currently inside the board outline. Package models are from KiCad. The driver, MCU and buck use generic package models where the exact corresponding STEP is unavailable. The shunt uses a scaled resistor model as a mechanical placeholder. Confirm package heights, termination geometry, harness access and the clearance to the flight controller with vendor mechanical models before releasing the assembly.

The [DRC report](validation/DRC-placement.rpt) is the placement baseline. KiCad flagged zero schematic parity issues, 55 placement or artwork violations, and 499 unrouted connections. Copper routing remains open. To proceed within the envelope, revise packaging first. Candidates include moving the two 470 µF bulk capacitors to the battery lead assembly, selecting lower-profile four-pin C2 connectors, and reviewing smaller packages for suitable signal passives. Resolve the shunt land pattern before routing PACK+ through the shunt. Keep the four driver-to-bridge gate loops short and use separate Kelvin sense routes. Size battery and phase copper and vias against the actual stackup, current and temperature requirements.
