"""Generate the Rev A schematic and BOM in this directory.

Pass --write to replace the generated files in this new-design project.
The pin maps below are transcribed from the vendor documents in DESIGN.md.
"""
import argparse
import csv
import json
import re
import uuid
from collections import defaultdict
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--write", action="store_true")
if not parser.parse_args().write:
    parser.error("Use --write to regenerate schematic and BOM files.")

folder = Path(__file__).resolve().parent
name = folder.name
kicad = Path("C:/Program Files/KiCad/10.0/share/kicad")
definitions = {}
bill = []
root_id = str(uuid.uuid5(uuid.NAMESPACE_URL, f"esc-rev-a/{name}"))
serial = defaultdict(int)
global_nets = {"PACK+", "BUS+", "GND", "5V", "3V3", "CUR", "CMD1", "CMD2", "CMD3", "CMD4"}

def q(value):
    return json.dumps(str(value), ensure_ascii=False)

def uid(key):
    return str(uuid.uuid5(uuid.UUID(root_id), key))

def pos(x, y):
    return f"{x * 1.27:.2f} {y * 1.27:.2f}"

def effects(size=1.27, align="", hide=False):
    justification = f"(justify {align})" if align else ""
    hidden = "(hide yes)" if hide else ""
    return f"(effects (font (size {size} {size})) {justification} {hidden})"

def prop(key, value, x, y, align="", hide=False, angle=0):
    return f'(property {q(key)} {q(value)} (at {pos(x,y)} {angle}) {effects(1.27,align,hide)})'

def line(coords):
    return f'(polyline (pts {" ".join(f"(xy {pos(*p)})" for p in coords)}) (stroke (width 0.254) (type default)) (fill (type none)))'

def box(x1, y1, x2, y2, filled=True):
    fill = "background" if filled else "none"
    return f'(rectangle (start {pos(x1,y1)}) (end {pos(x2,y2)}) (stroke (width 0.254) (type default)) (fill (type {fill})))'

def define(key, prefix, pins, shapes, footprint="", datasheet="", hide_pins=False):
    def pin_record(number, label, kind, x, y, angle, length):
        return f'(pin {kind} line (at {pos(x,y)} {angle}) (length {1.27 * length:.2f}) (name {q(label)} {effects(1.02)}) (number {q(number)} {effects(1.02)}))'
    visibility = "(pin_numbers (hide yes)) (pin_names (hide yes))" if hide_pins else "(pin_names (offset 0.508))"
    properties = " ".join((prop("Reference", prefix, 0, 0), prop("Value", key, 0, 0),
                           prop("Footprint", footprint, 0, 0, hide=True),
                           prop("Datasheet", datasheet, 0, 0, hide=True)))
    definition = f'''(symbol "{key}" {visibility} (in_bom yes) (on_board yes)
{properties}
(symbol "{key}_0_1" {" ".join(shapes)})
(symbol "{key}_1_1" {" ".join(pin_record(*pin) for pin in pins)}))'''
    definitions[key] = (definition, prefix, pins, footprint, datasheet)

def ic(key, left, right, footprint, datasheet, width=9):
    height = max(len(left), len(right)) + 1
    pins = []
    for side, entries in ((-1, left), (1, right)):
        for i, (n, label, kind) in enumerate(entries):
            pins.append((n, label, kind, side * (width + 3), height - 2 * (i + 1), 0 if side < 0 else 180, 3))
    define(key, "U", pins, [box(-width, height, width, -height)], footprint, datasheet)

def positioned_pins(spec, placements):
    return [(number, *spec[number], x, -y, angle, 3)
            for number, x, y, angle in placements]

def twopins(key, prefix, shape, vertical=False, names=("1", "2")):
    if vertical:
        pins = [(names[0], "", "passive", 0, 4, 270, 2), (names[1], "", "passive", 0, -4, 90, 2)]
    else:
        pins = [(names[0], "", "passive", -4, 0, 0, 2), (names[1], "", "passive", 4, 0, 180, 2)]
    define(key, prefix, pins, shape, hide_pins=True)

twopins("R", "R", [box(-2, .65, 2, -.65, False)])
twopins("RV", "R", [box(-.65, 2, .65, -2, False)], True)
cap = [line([(0,2),(0,.5)]), line([(-1.6,.5),(1.6,.5)]),
       line([(-1.6,-.5),(1.6,-.5)]), line([(0,-.5),(0,-2)])]
twopins("C", "C", cap, True)
twopins("CP", "C", cap + [line([(1.1,1.3),(2.1,1.3)]),line([(1.6,.8),(1.6,1.8)])], True)
twopins("L", "L", [line([(-2,0),(-1.6,1),(-1,1),(-.6,0),(-.2,1),(.4,1),(.8,0),(1.2,1),(1.7,1),(2,0)])])
diode = [line([(0,2),(0,.85)]), line([(-1,.85),(1,.85)]),
         line([(0,.85),(-.92,-.85),(.92,-.85),(0,.85)]), line([(0,-.85),(0,-2)])]
twopins("Schottky", "D", diode + [line([(-1,1.25),(-1,.85),(1,.85),(1,.45)])], True)
twopins("TVS", "D", diode + [line([(-1,.45),(-1,.85),(1,.85),(1,1.25)])], True)
define("Pad", "J", [(1,"","passive",-4,0,0,3)], [box(-1, .6, .6, -.6, False)], hide_pins=True)
define("PowerFlag", "#FLG", [(1,"","power_out",0,0,90,0)],
       [line([(0,0),(0,1.1),(-.65,1.7),(0,2.3),(.65,1.7),(0,1.1)])], hide_pins=True)

fc_contacts = {1:"GND",2:"BAT",3:"CMD1",4:"CMD2",5:"CMD3",6:"CMD4",7:"CUR",8:"NC"}
for key, order in (("Header4",(1,2,3,4)), ("Header8",(1,2,7,3,4,5,6,8))):
    height = len(order)+1
    pins = [(number, fc_contacts[number] if key=="Header8" else f"Pin {number}",
             "passive",9,height-2*i,180,3)
            for i,number in enumerate(order, 1)]
    define(key, "J", pins, [box(-6,height,6,-height)])

silabs = "https://www.silabs.com/documents/public/data-sheets/efm8bb51-datasheet.pdf"
ti = "https://www.ti.com/lit/ds/symlink/"
mcu_labels = ["P0.1","P0.0","GND","VDD","RSTb/C2CK","P2.0/C2D","P1.6","P1.5","P1.4","P1.3",
              "P1.2","GND","P1.1","P1.0","P0.7","P0.6","P0.5","P0.4","P0.3","P0.2","EP/GND"]
mcu = {i: (n, "power_in" if i in (3,4,12,21) else "bidirectional") for i,n in enumerate(mcu_labels,1)}
mcu_pins = [
    (4,0,-23,270), (3,-6,23,90), (12,0,23,90), (21,6,23,90),
    *((pin,-15,y-84,0) for pin,y in zip((5,6,16,1,2,18,17,19,20),(66,68,76,88,91,94,97,100,102))),
    *((pin,15,69+2*i-84,180) for i,pin in enumerate((15,7,8,9,10,11,13,14))),
]
define("EFM8BB51F16G-C-QFN20R", "U", positioned_pins(mcu,mcu_pins), [box(-12,20,12,-20)],
       "Package_DFN_QFN:SiliconLabs_QFN-20-1EP_3x3mm_P0.5mm_EP1.8x1.8mm", silabs)

drv = {i: (n,"input") for i,n in enumerate(
    ["CPH","VM","VDRAIN","VCP","GHA","SHA","GLA","SLA","SLB","GLB","SHB","GHB","GHC","SHC","GLC","SLC",
     "nFAULT","MODE","IDRIVE","VDS","NC","ENABLE","INHA","INLA","INHB","INLB","INHC","INLC",
     "DVDD","GND","VGLS","CPL","EP/GND"],1)}
for i in (2,30,33): drv[i] = (drv[i][0],"power_in")
for i in (1,4,32): drv[i] = (drv[i][0],"passive")
for i in (5,7,10,12,13,15): drv[i] = (drv[i][0],"output")
for i in (29,31): drv[i] = (drv[i][0],"power_out")
drv[17] = ("nFAULT","open_collector")
drv[21] = ("NC","no_connect")
for i in (8,9,16): drv[i] = (drv[i][0],"passive")
driver_pins = [
    *((pin,-23,69+2*i-84,0) for i,pin in enumerate((17,23,24,25,26,27,28,22))),
    (21,-23,10,0),
    *((pin,27,y-84,180) for pin,y in zip((5,6,7,8,12,11,10,9,13,14,15,16),
                                        (70,72,74,76,80,82,84,86,90,92,94,96))),
    *((pin,x-190,-19,270) for pin,x in zip((2,3,4,1,32,29,31),(171,177,183,193,201,206,209))),
    *((pin,x-190,19,90) for pin,x in zip((18,19,20,30,33),(173,181,194,203,208))),
]
define("DRV8350HRTVT", "U", positioned_pins(drv,driver_pins), [box(-20,16,24,-16)],
       "ESC_RevA:TI_RTV0032E", ti+"drv8350.pdf")

ic("LMR16020PDDAR", [(2,"VIN","power_in"),(3,"EN","input"),(4,"RT/SYNC","input"),(7,"GND","power_in"),(9,"EP/GND","power_in")],
   [(1,"BOOT","passive"),(8,"SW","output"),(5,"FB","input"),(6,"PGOOD","open_collector")],
   "Package_SO:SOIC-8-1EP_3.9x4.9mm_P1.27mm_EP2.95x4.9mm_Mask2.34x2.34mm", ti+"lmr16020.pdf")
ic("TPS7A2033PDBVR", [(1,"IN","power_in"),(3,"EN","input"),(2,"GND","power_in")],
   [(5,"OUT","power_out"),(4,"NC","no_connect")], "Package_TO_SOT_SMD:SOT-23-5", ti+"tps7a20.pdf")
ic("INA293A2IDBVR", [(5,"VS","power_in"),(3,"IN+","input"),(4,"IN-","input"),(2,"GND","power_in")],
   [(1,"OUT","output")], "Package_TO_SOT_SMD:SOT-23-5", ti+"ina293.pdf")

# Use the KiCad CSD18540Q5B base artwork, including the three coincident source pads.
fet_source = (kicad / "symbols/Transistor_FET.kicad_sym").read_text(encoding="utf-8")
fet_base = "Q_NMOS_SSSGD_AvalancheRated"
fet_graphics = re.search(r'^\t\t\(symbol "' + fet_base + r'_0_1"\n.*?^\t\t\)', fet_source, re.M | re.S)[0]
fet_graphics = fet_graphics.replace(fet_base+"_0_1","CSD18540Q5B_0_1")
define("CSD18540Q5B", "Q", [(i,"S","passive",2,-4,90,2) for i in (1,2,3)]
       + [(4,"G","input",-4,0,0,2),(5,"D","passive",2,4,270,2)],
       [], "Package_TO_SOT_SMD:TDSON-8-1", ti+"csd18540q5b.pdf", True)
d,p,a,f,u = definitions["CSD18540Q5B"]
d = re.sub(r'\(symbol "CSD18540Q5B_0_1"\s*\)', lambda _: fet_graphics, d)
definitions["CSD18540Q5B"] = (d,p,a,f,u)

r0603 = "Resistor_SMD:R_0603_1608Metric"
r0805 = "Resistor_SMD:R_0805_2012Metric"
c0603 = "Capacitor_SMD:C_0603_1608Metric"
c0805 = "Capacitor_SMD:C_0805_2012Metric"
c1210 = "Capacitor_SMD:C_1210_3225Metric"
part_sources = {
    "EFM8BB51F16G-C-QFN20R":"https://www.mouser.co.uk/en/ProductDetail/Silicon-Labs/EFM8BB51F16G-C-QFN20R?qs=7D1LtPJG0i1YtOF8%2FGpTRw%3D%3D",
    "DRV8350HRTVT":"https://www.mouser.com/en/ProductDetail/Texas-Instruments/DRV8350HRTVT?qs=lc2O%252BfHJPVZ7TWQGLawIxw%3D%3D",
    "CSD18540Q5B":"https://au.mouser.com/ProductDetail/Texas-Instruments/CSD18540Q5B?qs=NRIcxvoDUteMaKTIEMaARQ%3D%3D",
    "LMR16020PDDAR":"https://no.mouser.com/en/ProductDetail/Texas-Instruments/LMR16020PDDAR?qs=n%252BTO0c4TDSaKqavIlhUCIA%3D%3D",
    "TPS7A2033PDBVR":"https://www.mouser.sg/en/ProductDetail/Texas-Instruments/TPS7A2033PDBVR?qs=hd1VzrDQEGjk%2FOBnRfKB4A%3D%3D",
    "EEU-FR1J470":"https://www.mouser.com/en/ProductDetail/Panasonic-Industry/EEU-FR1J470?qs=55qYoNY87qig2bEvRxFSGg%3D%3D",
    "INA293A2IDBVR":"https://www.mouser.com/es/ProductDetail/Texas-Instruments/INA293A2IDBVR?qs=xZ%2FP%252Ba9zWqZxMy8ftzYiIg%3D%3D",
    "SM08B-GHS-TB(LF)(SN)":"https://www.mouser.com/en/ProductDetail/JST-Commercial/SM08B-GHS-TBLFSN?qs=cdbOS8ANM9A1Hx7ztP%2FXhw%3D%3D",
    "744314101":"https://www.mouser.com/en/ProductDetail/Wurth-Elektronik/744314101?qs=rS3zZhy2AQNBQs6qJaP9sA%3D%3D",
    "EEU-FR1H471":"https://www.mouser.de/de/ProductDetail/Panasonic-Industry/EEU-FR1H471?qs=Uw8ySfEHS7JTqHno%252BakBKA%3D%3D",
    "CSS2H-5930R-L200F":"https://www.mouser.com/en/ProductDetail/Bourns/CSS2H-5930R-L200F?qs=u16ybLDytRajXDJbfMY5tA%3D%3D",
    "GRM32DC72A475KE01L":"https://www.mouser.com/en/ProductDetail/Murata-Electronics/GRM32DC72A475KE01L?qs=za8iMbgu%2F7jqLIy9Wy%252BG%2Fg%3D%3D",
}
cap_parts = {
    "100n 100V":(c0603,"GRM188R72A104KA35D"),
    "47n 100V":(c0805,"GRM21BR72A473KA01L"),
    "100n 16V":(c0603,"GRM188R71C104KA01D"),
    "1u 16V":(c0805,"GRM21BR71C105KA01L"),
    "4.7u 100V":(c1210,"GRM32DC72A475KE01L"),
    "47u 16V":(c1210,"GRM32ER61C476ME15L"),
    "4.7u 16V":(c0805,"GRM21BR71C475KA73L"),
    "220p 50V":(c0603,"GRM1885C1H221JA01D"),
    "10n 50V":(c0603,"GRM188R71H103KA01D"),
}
res_parts = {
    "1k":"1KL", "2.2k":"2K2L", "10k":"10KL", "12k":"12KL", "18k":"18KL", "41.2k":"41K2L",
    "100k":"100KL", "17.8k":"17K8L", "180k":"180KL", "360k":"360KL",
    "4.7R":"4R7L", "100R":"100RL",
}
def sourcing(mpn):
    return part_sources.get(mpn, f"https://www.mouser.com/en/c/?q={mpn}" if mpn else "")

class Sheet:
    def __init__(self, base, title, page, paper="A4"):
        self.base = base
        self.title = title
        self.page = page
        self.paper = paper
        self.path = f"/{root_id}" if page == 1 else f"/{root_id}/{uid(base+'-link')}"
        self.items = []
        self.used = set()
        self.index = 0

    def item_id(self):
        self.index += 1
        return uid(f"{self.base}/{self.index}")

    def emit(self, expression):
        self.items.append(expression)

    def text(self, message, x, y, size=1.5):
        self.emit(f'(text {q(message)} (at {pos(x,y)} 0) {effects(size,"left")} (uuid "{self.item_id()}"))')

    def wire(self, a, b):
        if a != b:
            self.emit(f'(wire (pts (xy {pos(*a)}) (xy {pos(*b)})) (stroke (width 0) (type default)) (uuid "{self.item_id()}"))')

    def wire_path(self, *points):
        for start, end in zip(points, points[1:]):
            self.wire(start, end)

    def junction(self, x, y):
        self.emit(f'(junction (at {pos(x,y)}) (diameter 0) (color 0 0 0 0) (uuid "{self.item_id()}"))')

    def tag(self, net, point, direction=0):
        at = f"(at {pos(*point)} {direction})"
        if net in global_nets:
            align = "left" if direction in (0,90) else "right"
            self.emit(f'(global_label {q(net)} (shape passive) {at} {effects(1.05,align)} (uuid "{self.item_id()}"))')
        else:
            align = "left bottom" if direction == 0 else "right bottom"
            self.emit(f'(label {q(net)} {at} {effects(1.05,align)} (uuid "{self.item_id()}"))')

    def terminal(self, pin_point, net, angle):
        x,y = pin_point
        if net is None:
            self.emit(f'(no_connect (at {pos(x,y)}) (uuid "{self.item_id()}"))')
            return
        if net is False:
            return
        if angle == 0:
            end = (x-8,y)
            rotation = 0 if net not in global_nets else 180
        elif angle == 180:
            end = (x+8,y)
            rotation = 0
        elif angle == 270:
            end = (x,y-3)
            rotation = 0 if net not in global_nets else 90
        else:
            end = (x,y+3)
            rotation = 0 if net not in global_nets else 270
        self.wire(pin_point, end)
        self.tag(net, end, rotation)

    def symbol(self, key, value, x, y, mapping, mpn="", footprint=None, label_pos=None, rotation=0):
        d,prefix,pins,fp,source = definitions[key]
        fp = fp if footprint is None else footprint
        expected = {str(n) for n, *_ in pins}
        terminals = {str(k): v for k,v in mapping.items()}
        assert expected == terminals.keys(), (key, expected ^ terminals.keys())
        serial[prefix] += 1
        ref = f"{prefix}{serial[prefix]:03d}"
        self.used.add(key)
        if label_pos:
            lx,ly,align = label_pos
        elif prefix == "U" or key.startswith("Header"):
            lx,ly,align = x, y - max(p[4] for p in pins) - 6, ""
        elif key in ("C","CP","RV","TVS","Schottky"):
            lx,ly,align = x+2.5,y-1,"left"
        elif key == "CSD18540Q5B":
            lx,ly,align = x+4,y-1,"left"
        else:
            lx,ly,align = x,y-3,""
        fields = [
            prop("Reference", ref, lx, ly, align, prefix.startswith("#"), rotation % 180),
            prop("Value", value, lx, ly+1.6, align, prefix.startswith("#"), rotation % 180),
            prop("Footprint", fp, x, y, hide=True),
            prop("Datasheet", source, x, y, hide=True),
            prop("MPN", mpn, x, y, hide=True),
            prop("Supplier", sourcing(mpn), x, y, hide=True),
        ]
        physical = "no" if prefix.startswith("#") else "yes"
        self.emit(f'''(symbol (lib_id "ESC_RevA:{key}") (at {pos(x,y)} {rotation}) (unit 1)
(in_bom {physical}) (on_board {physical}) (dnp no) (uuid "{self.item_id()}")
{" ".join(fields)}
{" ".join(f'(pin "{n}" (uuid "{self.item_id()}"))' for n,*_ in pins)}
(instances (project {q(name)} (path "{self.path}" (reference "{ref}") (unit 1)))))''')
        seen = {}
        for n,_,_,dx,dy,angle,_ in pins:
            offset = {0:(dx,-dy), 90:(-dy,-dx), 180:(-dx,dy), 270:(dy,dx)}[rotation]
            point = (x+offset[0],y+offset[1])
            net = terminals[str(n)]
            if point in seen:
                assert net == seen[point]
            else:
                self.terminal(point, net, (angle + rotation) % 360)
                seen[point] = net
        if physical == "yes":
            bill.append((ref, self.title, value, mpn, fp, sourcing(mpn)))
        return ref

    def r(self, value, x, y, a, b, vertical=False, power=False):
        size = "0805" if power else "0603"
        return self.symbol("RV" if vertical else "R",value,x,y,{1:a,2:b},f"RC{size}FR-07{res_parts[value]}",r0805 if power else r0603)

    def c(self, value, x, y, a, b, rotation=0, label_pos=None):
        fp,mpn = cap_parts[value]
        return self.symbol("C",value,x,y,{1:a,2:b},mpn,fp,label_pos,rotation)

    def flag(self, x, y, net):
        self.symbol("PowerFlag","PWR_FLAG",x,y,{1:False})
        self.wire((x,y),(x+6,y))
        self.tag(net,(x+6,y))

    def port(self, name, point, direction=0, kind="passive"):
        align = "left" if direction in (0,90) else "right"
        self.emit(f'(hierarchical_label {q(name)} (shape {kind}) (at {pos(*point)} {direction}) '
                  f'{effects(1.05,align)} (uuid "{self.item_id()}"))')

    def link(self, other, x, y, width, height, pins):
        fields = []
        for port_name, px, py, direction, kind in pins:
            align = "left" if direction in (180,270) else "right"
            fields.append(f'(pin {q(port_name)} {kind} (at {pos(px,py)} {direction}) '
                          f'{effects(1.27,align)} (uuid "{uid(other.base+"/port/"+port_name)}"))')
        self.emit(f'''(sheet (at {pos(x,y)}) (size {pos(width,height)})
(stroke (width 0.254) (type default)) (fill (color 0 0 0 0)) (uuid "{uid(other.base+'-link')}")
(property "Sheetname" {q(other.title)} (at {pos(x+width/2,y+height/2)} 0) {effects(1.7)})
{prop("Sheetfile",other.base+".kicad_sch",x,y+height+1,hide=True)}
{chr(10).join(fields)}
(instances (project {q(name)} (path "/{root_id}" (page "{other.page}")))))''')

    def save(self):
        fragments = []
        for key in sorted(self.used):
            d = definitions[key][0]
            fragments.append(d.replace(f'(symbol "{key}"', f'(symbol "ESC_RevA:{key}"', 1))
        sheet_id = root_id if self.page == 1 else uid(self.base+"-document")
        root_instances = '(sheet_instances (path "/" (page "1")))' if self.page == 1 else ""
        (folder / f"{self.base}.kicad_sch").write_text(f'''(kicad_sch (version 20250610) (generator "eeschema")
(uuid "{sheet_id}") (paper "{self.paper}")
(title_block (title {q(self.title)}) (rev "A") (comment 1 "6S sensorless ESC | prototype schematic"))
(lib_symbols {" ".join(fragments)})
{chr(10).join(self.items)}
{root_instances}
)
''', encoding="utf-8")

root = Sheet(name,"6S four-in-one sensorless ESC",1,"A2")
root.text("6S FOUR-IN-ONE ESC",20,17,3.8)
root.text("Rev A | 25.2 V fully charged | four independent sensorless three-phase channels",20,24,1.65)
root.text("Prototype | firmware, transient and thermal validation pending",20,29)

power = Sheet("power","Battery input, rails and current sense",2,"A3")
power.text("BATTERY INPUT AND PROTECTION",20,18,2.3)
root.symbol("Pad","PACK+ wire pad",26,43,{1:False},footprint="TestPoint:TestPoint_Pad_D4.0mm",
            label_pos=(26,37,""),rotation=180)
root.symbol("Pad","PACK- wire pad",26,53,{1:False},footprint="TestPoint:TestPoint_Pad_D4.0mm",
            label_pos=(26,56,""),rotation=180)
root.link(power,90,35,67,26,[
    ("PACK+",90,43,180,"input"), ("GND",90,53,180,"passive"),
    ("BUS+",157,43,0,"output"), ("3V3",157,50,0,"output"), ("CUR",157,57,0,"output"),
])
root.wire_path((30,43),(47,43),(90,43))
root.junction(47,43)
root.wire_path((30,53),(64,53),(90,53))
root.junction(64,53)
power.port("PACK+",(30,33),180,"input")
power.port("GND",(30,57),180)

power.symbol("PowerFlag","PWR_FLAG",43,26,{1:False})
power.symbol("PowerFlag","PWR_FLAG",52,57,{1:False})
power.symbol("R","0.2 mOhm shunt",76,33,{1:False,2:False},"CSS2H-5930R-L200F","ESC_RevA:CSS2H-5930R")
power.symbol("PowerFlag","PWR_FLAG",94,26,{1:False})
power.symbol("TVS","SMCJ28A",109,44,{1:False,2:False},"SMCJ28A","Diode_SMD:D_SMC")
for x in (132,155):
    power.symbol("CP","470u 50V",x,44,{1:False,2:False},"EEU-FR1H471","Capacitor_THT:CP_Radial_D12.5mm_P5.00mm")

# PACK+ reaches the protected bus through the shunt; the TVS and bulk capacitors share its return.
power.wire_path((30,33),(43,33),(58,33),(72,33))
power.wire((43,26),(43,33))
power.wire((58,26),(58,33))
power.tag("PACK+",(58,26))
power.wire_path((80,33),(94,33),(109,33),(132,33),(155,33),(176,33))
power.wire((94,26),(94,33))
power.port("BUS+",(176,33),0,"output")
power.wire_path((30,57),(52,57),(109,57),(132,57),(155,57),(176,57))
power.tag("GND",(176,57))
for x in (109,132,155):
    power.wire((x,33),(x,40))
    power.wire((x,48),(x,57))
    power.junction(x,33)
    power.junction(x,57)
for x,y in ((43,33),(58,33),(94,33),(52,57)):
    power.junction(x,y)

power.text("Use keyed external battery wiring and an external harness fuse.",20,64)
power.text("Kelvin pickup at the two shunt pads. TVS limits brief pulses only.",20,70)

power.text("5 V BUCK | TI FIGURE 22",20,85,2.3)
power.symbol("LMR16020PDDAR","LMR16020PDDAR",94,113,
             {1:False,2:False,3:False,4:False,5:False,6:None,7:False,8:False,9:False},"LMR16020PDDAR")
power.r("41.2k",72,125,False,False,True)
for x in (32,46):
    power.c("4.7u 100V",x,121,False,False)
power.c("100n 100V",60,121,False,False)
power.c("100n 16V",126,101,False,False)
power.symbol("Schottky","B560C-13-F",140,124,{1:False,2:False},"B560C-13-F","Diode_SMD:D_SMC")
power.symbol("L","10uH",152,111,{1:False,2:False},"744314101","Inductor_SMD:L_Wuerth_HCI-7050",
             label_pos=(152,106,""))
power.symbol("PowerFlag","PWR_FLAG",195,105,{1:False})
power.c("47u 16V",169,124,False,False)
power.c("47u 16V",185,124,False,False)
power.r("100k",209,121,False,False,True)
power.r("17.8k",209,140,False,False,True)

# VIN, EN and the three input bypass capacitors share a short rail.
power.wire_path((22,109),(32,109),(46,109),(60,109),(74,109),(82,109))
power.tag("BUS+",(22,109),180)
for x in (32,46,60):
    power.wire((x,109),(x,117))
    power.wire((x,125),(x,137))
    power.junction(x,109)
power.wire_path((74,109),(74,111),(82,111))
power.junction(74,109)

# The timing resistor and both IC ground pins join the input return.
power.wire_path((82,113),(72,113),(72,121))
power.tag("BUCK_RT",(72,113))
power.wire((72,129),(72,137))
power.wire_path((82,115),(80,115),(80,117),(80,137))
power.wire((82,117),(80,117))
power.junction(80,117)
power.wire_path((22,137),(32,137),(46,137),(60,137),(72,137),(80,137))
power.tag("GND",(22,137),180)
for x in (32,46,60,72):
    power.junction(x,137)

# The bootstrap capacitor returns to SW, which feeds the catch diode and inductor.
power.wire_path((106,109),(113,109),(113,94),(126,94),(126,97))
power.tag("BUCK_BOOT",(113,94))
power.wire_path((106,111),(126,111),(140,111),(148,111))
power.wire((126,105),(126,111))
power.wire((140,111),(140,120))
power.tag("BUCK_SW",(129,111))
for x in (126,140):
    power.junction(x,111)

# Bring the 5 V rail out past the filter bank and sense it at the divider.
power.wire_path((156,111),(169,111),(185,111),(195,111),(209,111),(221,111))
power.wire((221,111),(221,103))
power.tag("5V",(221,103))
power.wire((195,105),(195,111))
power.wire((209,111),(209,117))
for x in (169,185):
    power.wire((x,111),(x,120))
    power.wire((x,128),(x,137))
power.wire((140,128),(140,137))
power.wire_path((132,137),(140,137),(169,137),(185,137))
power.tag("GND",(132,137),180)
for x in (169,185,195,209,221):
    power.junction(x,111)
for x in (140,169):
    power.junction(x,137)
power.wire_path((209,125),(209,130),(209,136))
power.wire_path((106,113),(120,113),(120,146),(201,146),(201,130),(209,130))
power.tag("BUCK_FB",(150,146))
power.junction(209,130)
power.wire_path((209,144),(209,149),(225,149),(225,137))

power.text("3.3 V LOGIC LDO",235,85,2.3)
power.symbol("TPS7A2033PDBVR","TPS7A2033PDBVR",271,113,
             {1:False,2:False,3:False,4:None,5:False},"TPS7A2033PDBVR")
power.c("4.7u 16V",234,124,False,False)
power.c("4.7u 16V",303,124,False,False)

# The buck output feeds IN and EN. Both LDO capacitors share its ground return.
power.wire_path((221,111),(234,111),(248,111),(259,111))
power.wire_path((248,111),(248,113),(259,113))
power.wire((234,111),(234,120))
power.wire_path((283,111),(303,111),(317,111))
power.port("3V3",(317,111),0,"output")
power.wire((303,111),(303,120))
power.wire_path((259,115),(253,115),(253,137))
power.wire_path((225,137),(234,137),(253,137),(303,137))
power.tag("GND",(225,137),180)
for x in (234,303):
    power.wire((x,128),(x,137))
for x,y in ((234,111),(248,111),(303,111),(234,137),(253,137)):
    power.junction(x,y)

power.text("UNIDIRECTIONAL PACK CURRENT | 10 mV/A NOMINAL",20,158,2.3)
power.symbol("INA293A2IDBVR","INA293A2IDBVR",95,179,
             {1:False,2:False,3:False,4:False,5:False},"INA293A2IDBVR")
power.c("100n 16V",39,185,False,False)
power.r("1k",128,176,False,False)
power.c("10n 50V",157,185,False,False)

# Power bypass and telemetry output filter use the amplifier's ground return.
power.wire_path((28,170),(39,170),(68,170),(68,176),(83,176))
power.tag("3V3",(28,170),180)
power.wire((39,170),(39,181))
for y,net in ((178,"PACK+"),(180,"BUS+")):
    power.wire((59,y),(83,y))
    power.tag(net,(59,y),180)
power.wire_path((83,182),(73,182),(73,196))
power.wire((107,176),(124,176))
power.tag("CUR_RAW",(110,176))
power.wire_path((132,176),(157,176),(176,176))
power.port("CUR",(176,176),0,"output")
power.wire((157,176),(157,181))
power.wire_path((28,196),(39,196),(73,196),(157,196))
power.tag("GND",(28,196),180)
for x in (39,157):
    power.wire((x,189),(x,196))
for x,y in ((39,170),(157,176),(39,196),(73,196)):
    power.junction(x,y)

root.symbol("Header8","SM08B-GHS-TB(LF)(SN)",26,75,{pin:None if pin==8 else False for pin in fc_contacts},
            "SM08B-GHS-TB(LF)(SN)","Connector_JST:JST_GH_SM08B-GHS-TB_1x08-1MP_P1.25mm_Horizontal",
            label_pos=(26,86,""))
root.text("FLIGHT CONTROLLER",20,64,1.9)
root.text("BAT: raw 6S pack voltage",20,92,1.35)
root.text("NC: reserved for a future revision",20,95,1.35)
root.wire((35,68),(64,68))
root.junction(64,68)
root.wire_path((35,70),(47,70),(47,43))
root.wire_path((157,43),(170,43),(170,63),(80,63))
root.wire_path((157,50),(183,50),(183,88),(148,88))
root.wire_path((157,57),(165,57),(165,72),(151,72),(35,72))
root.wire((151,72),(151,69))
root.tag("CUR",(151,69))
root.junction(151,72)

children = [power]
motor_rows = (104,154,204,254)
interconnect = ("GH_A","GL_A","GH_B","GL_B","GH_C","GL_C",
                "EMF_A","EMF_B","EMF_C","HALF_BUS")
for motor,row in enumerate(motor_rows,1):
    control = Sheet(f"motor-{motor}-control",f"Motor {motor} controller and gate driver",3+(motor-1)*2,"A3")
    bridge = Sheet(f"motor-{motor}-bridge",f"Motor {motor} inverter and phase feedback",4+(motor-1)*2,"A3")

    # Actual hierarchy pins carry each gate, phase sense and feedback wire on page 1.
    control_ports = [("CMD",162,row+5,180,"input"), ("3V3",162,row+13,180,"input"),
                     ("BUS+",180,row+27,270,"input"), ("GND",195,row+27,270,"passive")]
    bridge_ports = [("BUS+",305,row+27,270,"input"), ("GND",320,row+27,270,"passive")]
    for i,port_name in enumerate(interconnect):
        y = row+4+2*i
        outward = port_name.startswith("G") and port_name != "GND"
        control_ports.append((port_name,219,y,0,"output" if outward else "input"))
        bridge_ports.append((port_name,286,y,180,"input" if outward else "output"))
        root.wire((219,y),(286,y))
    for phase,y,sense_x in zip("ABC",(row+7,row+14,row+21),(177,191,205)):
        bridge_ports.append((f"PH_{phase}",345,y,0,"bidirectional"))
        control_ports.append((f"SENSE_{phase}",sense_x,row,90,"input"))
    root.link(control,162,row,57,27,control_ports)
    root.link(bridge,286,row,59,27,bridge_ports)
    root.text(f"MOTOR {motor} PHASE PADS",391,row-1,1.8)

    command_x = (138,131,124,117)[motor-1]
    command_y = 72+2*motor
    root.wire_path((35,command_y),(command_x,command_y),(command_x,row+5),(162,row+5))
    root.wire((148,row+13),(162,row+13))
    root.junction(148,row+13)
    root.wire_path((80,row+32),(180,row+32),(305,row+32),(305,row+27))
    root.wire((180,row+27),(180,row+32))
    root.junction(180,row+32)
    root.wire_path((64,row+36),(195,row+36),(320,row+36),(320,row+27))
    root.wire((195,row+27),(195,row+36))
    root.junction(195,row+36)
    control.text(f"MOTOR {motor} | CONTROL AND GATE DRIVE",20,15,2.4)
    for endpoint in ("PWM_AH","PWM_AL","PWM_BH","PWM_BL","PWM_CH","PWM_CL","ARM","FAULT_N"):
        global_nets.add(f"M{motor}_{endpoint}")
    def m(endpoint): return f"M{motor}_{endpoint}"
    control.symbol("EFM8BB51F16G-C-QFN20R","EFM8BB51F16G-C-QFN20R",86,84,
        {pin:None if pin in (19,20) else False for pin in mcu},
        "EFM8BB51F16G-C-QFN20R",label_pos=(86,84.6,""))
    control.c("100n 16V",100,45,False,False)
    control.c("1u 16V",119,45,False,False)
    control.r("10k",62,53,False,False,True)
    control.r("100R",42,76,False,False)
    control.wire((24,76),(38,76))
    control.port("CMD",(24,76),180,"input")
    control.r("100k",52,84,False,False,True)
    control.symbol("Header4","C2 PROGRAM",37,65,{1:"3V3",2:"GND",3:False,4:False},
                   "61300411121","Connector_PinHeader_2.54mm:PinHeader_1x04_P2.54mm_Vertical",
                   label_pos=(37,55,""))

    # MCU bypass and ground pins.
    control.wire_path((76,35),(86,35),(100,35),(119,35))
    control.port("3V3",(76,35),180,"input")
    control.wire((86,35),(86,61))
    control.wire_path((100,55),(119,55),(125,55))
    control.tag("GND",(125,55))
    for x in (100,119):
        control.wire((x,35),(x,41))
        control.wire((x,49),(x,55))
    for x,y in ((86,35),(100,35),(119,55)):
        control.junction(x,y)
    control.wire_path((75,113),(80,113),(86,113),(92,113))
    control.tag("GND",(75,113),180)
    for x in (80,86,92):
        control.wire((x,107),(x,113))
    for x in (80,86):
        control.junction(x,113)

    # C2 connector, reset bias, command input and feedback ports.
    control.wire_path((46,66),(62,66),(71,66))
    control.wire((46,68),(71,68))
    control.tag("RESET_C2CK",(47,66))
    control.tag("C2D",(48,68))
    control.wire((62,57),(62,66))
    control.wire((62,49),(62,46))
    control.tag("3V3",(62,46),90)
    control.junction(62,66)
    control.wire_path((46,76),(52,76),(71,76))
    control.tag("CMD_IN",(56,76))
    control.wire((52,76),(52,80))
    control.wire_path((52,88),(52,93),(46,93))
    control.tag("GND",(46,93),180)
    control.junction(52,76)
    for y,endpoint in ((88,"EMF_A"),(91,"EMF_B"),(94,"EMF_C"),(97,"HALF_BUS")):
        control.wire((67,y),(71,y))
        control.port(endpoint,(67,y),180,"input")

    control.symbol("DRV8350HRTVT","DRV8350HRTVT",190,84,
        {pin:None if pin == 21 else False for pin in drv},
        "DRV8350HRTVT",label_pos=(190,80,""))
    control.r("1k",138,96,False,False,True)
    control.r("10k",138,56,False,False,True)
    control.r("18k",181,115,False,False,True)
    control.r("18k",194,115,False,False,True)
    control.c("47n 100V",197,46,False,False,90,(197,41,""))
    control.c("1u 16V",183,54,False,False,180,(188.5,50,""))
    control.c("1u 16V",226,56,False,False,90,(226,52,""))
    control.c("1u 16V",226,64,False,False,90,(226,60,""))
    control.c("100n 100V",234,34,False,False)
    for x in (249,264,279,294):
        control.c("4.7u 100V",x,34,False,False)
    control.symbol("CP","47u 63V",309,34,{1:False,2:False},
                   "EEU-FR1J470","Capacitor_THT:CP_Radial_D6.3mm_P2.50mm")

    # Each control signal runs straight between its MCU and driver pins.
    controls = ("FAULT_N","PWM_AH","PWM_AL","PWM_BH","PWM_BL","PWM_CH","PWM_CL","ARM")
    for i,endpoint in enumerate(controls):
        y = 69+2*i
        branch = ((138,y),) if endpoint in ("FAULT_N","ARM") else ()
        control.wire_path((101,y),(112,y),*branch,(167,y))
        control.wire((112,y),(112,y-1))
        control.tag(m(endpoint),(112,y-1))
        control.junction(112,y)
    control.wire((138,60),(138,69))
    control.wire((138,52),(138,49))
    control.tag("3V3",(138,49),90)
    control.wire((138,83),(138,92))
    control.wire((138,100),(138,105))
    control.tag("GND",(138,105),270)
    control.junction(138,69)
    control.junction(138,83)

    # VM reservoir, charge pump and driver regulator bypass.
    bulk = (234,249,264,279,294,309)
    control.wire_path((158,23),(171,23),*((x,23) for x in bulk))
    control.port("BUS+",(158,23),180,"input")
    control.wire_path((171,23),(171,45),(171,65))
    control.wire_path((171,45),(177,45),(183,45),(183,50))
    control.wire((177,45),(177,65))
    control.wire((183,58),(183,65))
    control.tag("VCP",(183,61))
    control.wire_path((225,44),*((x,44) for x in bulk))
    control.tag("GND",(225,44),180)
    for x in bulk:
        control.wire((x,23),(x,30))
        control.wire((x,38),(x,44))
    for x in bulk[:-1]:
        control.junction(x,23)
        control.junction(x,44)
    for x,y in ((171,23),(171,45),(177,45)):
        control.junction(x,y)
    control.wire((193,46),(193,65))
    control.wire((201,46),(201,65))
    control.tag("CPH",(193,60))
    control.tag("CPL",(201,60))
    for x,y,net in ((206,56,"DRV_DVDD"),(209,64,"VGLS")):
        control.wire_path((x,65),(x,y),(222,y))
        control.tag(net,(210,y))
        control.wire((230,y),(244,y))
    control.wire_path((244,56),(244,64),(251,64))
    control.tag("GND",(251,64))
    control.junction(244,64)

    # Low-side source references and configuration straps share a wired return.
    for y,endpoint in ((70,"GH_A"),(72,"PH_A"),(74,"GL_A"),(80,"GH_B"),(82,"PH_B"),
                       (84,"GL_B"),(90,"GH_C"),(92,"PH_C"),(94,"GL_C")):
        control.wire((217,y),(228,y))
        port_name = endpoint.replace("PH_","SENSE_")
        control.port(port_name,(228,y),0,"input" if endpoint.startswith("PH_") else "output")
    for y in (76,86,96):
        control.wire((217,y),(247,y))
    control.wire_path((247,76),(247,86),(247,96),(247,125))
    control.junction(247,86)
    control.junction(247,96)
    control.wire_path((167,125),(173,125),(181,125),(194,125),(203,125),(208,125),(247,125))
    control.port("GND",(167,125),180)
    for x in (173,203,208):
        control.wire((x,103),(x,125))
    for x,net in ((181,"IDRIVE"),(194,"VDS_CFG")):
        control.wire((x,103),(x,111))
        control.tag(net,(x,108))
        control.wire((x,119),(x,125))
    for x in (173,181,194,203,208):
        control.junction(x,125)

    control.text("Reset defaults: ARM is held low while MCU pins are weakly pulled up.",20,134)
    control.text("C2 header pin 1 is target 3.3 V reference. Use target-powered IO.",20,140)
    control.text("6x PWM | 100 mA source / 200 mA sink | 0.10 V nominal VDS trip",160,134)
    control.text("Route VDRAIN, SHx and SLx as local Kelvin pickups at bridge pads.",160,140)

    bridge.text(f"MOTOR {motor} | THREE HALF-BRIDGES AND BACK-EMF",20,15,2.4)
    bridge.text("Phase A/B/C pads are local to this motor. CSD18540Q5B source pads 1-3 are tied together.",20,22)
    phase_columns = (57,153,249)
    for phase,x in zip("ABC",phase_columns):
        bridge.text(f"PHASE {phase}",x-30,31,2)
        for z,side,drive in ((55,"H",f"GH_{phase}"),(92,"L",f"GL_{phase}")):
            bridge.symbol("CSD18540Q5B","CSD18540Q5B",x,z,
                          {1:False,2:False,3:False,4:False,5:False},"CSD18540Q5B")
            bridge.r("4.7R",x-20,z,False,False,power=True)
            bridge.wire((x-32,z),(x-24,z))
            bridge.port(drive,(x-32,z),180,"input")
            bridge.r("100k",x-12,z+12,False,False,True)
            bridge.wire_path((x-16,z),(x-12,z),(x-4,z))
            bridge.tag(f"GATE_{phase}{side}",(x-15,z))
            bridge.wire((x-12,z),(x-12,z+8))
            bridge.wire((x-12,z+16),(x+2,z+16))
            bridge.junction(x-12,z)
        bridge.wire((x+2,42),(x+2,51))
        bridge.wire_path((x+2,59),(x+2,71),(x+2,76),(x+2,88))
        bridge.wire_path((x+2,96),(x+2,108),(x+2,121))
        for y in (71,76,108):
            bridge.junction(x+2,y)
        bridge.wire_path((x+2,76),(x+27,76),(x+46,76))
        bridge.port(f"PH_{phase}",(x+46,76),0,"bidirectional")

        phase_index = "ABC".index(phase)
        pad_y = row+7+7*phase_index
        root.symbol("Pad",f"M{motor} phase {phase} wire pad",395,pad_y,{1:False},
                    footprint="TestPoint:TestPoint_Pad_D4.0mm")
        tap_x, sense_x = 384-9*phase_index, 177+14*phase_index
        sense_y = row-11+3*phase_index
        root.wire_path((345,pad_y),(tap_x,pad_y),(391,pad_y))
        root.wire_path((tap_x,pad_y),(tap_x,sense_y),(sense_x,sense_y),(sense_x,row))
        root.junction(tap_x,pad_y)
        bridge.r("180k",x+27,87,False,False,True,power=True)
        bridge.r("12k",x+27,110,False,False,True)
        bridge.c("220p 50V",x+44,110,False,False)
        bridge.wire((x+27,76),(x+27,83))
        bridge.junction(x+27,76)
        bridge.wire_path((x+27,91),(x+27,98),(x+27,106))
        bridge.wire_path((x+27,98),(x+44,98),(x+53,98))
        bridge.wire((x+44,98),(x+44,106))
        bridge.port(f"EMF_{phase}",(x+53,98),0,"output")
        bridge.wire((x+27,114),(x+27,121))
        bridge.wire((x+44,114),(x+44,121))
        for dx in (27,44):
            bridge.junction(x+dx,98)

    # The three bridges share continuous bus and ground rails.
    bridge.wire_path((22,42),*((x+2,42) for x in phase_columns))
    bridge.port("BUS+",(22,42),180,"input")
    for x in phase_columns[:-1]:
        bridge.junction(x+2,42)
    returns = [(x+dx,121) for x in phase_columns for dx in (2,27,44)]
    bridge.wire_path((22,121),*returns)
    bridge.port("GND",(22,121),180)
    for point in returns[:-1]:
        bridge.junction(*point)

    bridge.text("SCALED HALF-BUS REFERENCE",20,146,2)
    bridge.r("360k",42,160,"BUS+",False,power=True)
    bridge.r("12k",60,172,False,False,True)
    bridge.c("220p 50V",78,172,False,False)
    bridge.wire_path((46,160),(60,160),(78,160),(92,160))
    bridge.port("HALF_BUS",(92,160),0,"output")
    bridge.wire_path((51,182),(60,182),(78,182))
    bridge.tag("GND",(51,182),180)
    for x in (60,78):
        bridge.wire((x,160),(x,168))
        bridge.wire((x,176),(x,182))
        bridge.junction(x,160)
    bridge.junction(60,182)
    bridge.text("ADC scale: phase / 16; bus / 31. Firmware computes the exact half-phase threshold.",102,172)
    children.extend((control,bridge))

# Three physical supply/return trunks feed the four channel rows.
root.wire_path((64,53),(64,68),(64,94),*((64,row+36) for row in motor_rows))
root.wire_path((80,63),(80,94),*((80,row+32) for row in motor_rows))
root.wire_path((148,88),(148,94),*((148,row+13) for row in motor_rows))
for x, label_x, net, direction in ((64,55,"GND",180),(80,88,"BUS+",0),(148,155,"3V3",0)):
    root.wire((x,94),(label_x,94))
    root.tag(net,(label_x,94),direction)
    root.junction(x,94)
for row in motor_rows[:-1]:
    root.junction(64,row+36)
    root.junction(80,row+32)

for sheet in (root,*children):
    sheet.save()

lib_text = "\n".join(d[0] for _,d in sorted(definitions.items()))
(folder / "ESC_RevA.kicad_sym").write_text(f'(kicad_symbol_lib (version 20231120) (generator "kicad_symbol_editor")\n{lib_text}\n)\n', encoding="utf-8")
(folder / "sym-lib-table").write_text('(sym_lib_table (version 7)\n(lib (name "ESC_RevA") (type "KiCad") (uri "${KIPRJMOD}/ESC_RevA.kicad_sym") (options "") (descr "6S ESC Rev A"))\n)\n', encoding="utf-8")
project = folder / f"{name}.kicad_pro"
if not project.exists():
    settings = json.loads((kicad/"template/kicad.kicad_pro").read_text(encoding="utf-8"))
    settings["meta"]["filename"] = project.name
    project.write_text(json.dumps(settings, indent=2)+"\n", encoding="utf-8")

with (folder/"BOM.csv").open("w",encoding="utf-8",newline="") as stream:
    writer = csv.writer(stream)
    writer.writerow(("Reference","Sheet","Value","Manufacturer part number","Footprint","Mouser listing or part search"))
    writer.writerows(bill)
