"""Generates the Pico Paint carrier board: footprints, schematic, PCB, project.

Single-sided board for home etching (toner transfer). All copper is on B.Cu,
all parts are through-hole on the top side, and there are no vias.

Run with KiCad 10's bundled Python, then run export.py:

    "C:\\Program Files\\KiCad\\10.0\\bin\\python.exe" hardware/pcb/tools/generate.py

The module dimensions below come from the LCDwiki MSP4021 outline drawing
(the same 61.74 x 108.04 mm board). Check them against your module
(see hardware/pcb/README.md) and regenerate before etching.
"""

import copy
import json
import os
import sys
import uuid

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from sexpr import Sym, dump, find, first, parse  # noqa: E402

import pcbnew  # noqa: E402  (KiCad's Python)

KICAD = os.environ.get("KICAD10_ROOT", r"C:\Program Files\KiCad\10.0")
SHARE = os.path.join(KICAD, "share", "kicad")
PROJ = os.path.dirname(HERE)
NAME = "pico-paint-pcb"
LIB = "pico_paint"
PRETTY = os.path.join(PROJ, LIB + ".pretty")

# ---------------------------------------------------------------------------
# Display module mechanics (front view, header edge at the top), from the
# LCDwiki MSP4021 outline drawing.
# ---------------------------------------------------------------------------
MODULE_W = 61.74     # module PCB width
MODULE_H = 108.04    # module PCB height
HOLE_INSET_X = 3.42  # mounting-hole centres from the long (side) edges
HOLE_INSET_Y = 3.00  # mounting-hole centres from the short (header / far) edges
HOLE_DRILL = 3.2     # carrier hole for M3 (or M2.5) standoffs
HDR_Y = 2.0          # header pin row: distance from the header edge
HDR_DX = 0.0         # header centre offset from the board centre (+ = right)

OX, OY = 100.0, 50.0  # board origin on the KiCad page

# The carrier is as wide as the module and shares its two header-side holes,
# but stops just below the parts: the module's other two holes are not used.
# Two holes at the carrier's bottom corners are for fixing it to the case.
BOARD_W = MODULE_W

# ---------------------------------------------------------------------------
# Toner-transfer design rules
# ---------------------------------------------------------------------------
SIG_W = 0.7          # signal track width
PWR_W = 1.2          # power track width
BAT_W = 1.0          # battery path (squeezed past the switch pads)
CLEARANCE = 0.5
ZONE_CLEARANCE = 0.8

# Pico 2 W: USB at the left edge; pin 1 is the bottom-left pad.
PICO_X0 = 3.6                 # x of pins 1 and 40
PICO_YB = 44.78               # y of the bottom row (pins 1..20)
PICO_YT = PICO_YB - 17.78     # y of the top row (pins 40..21)
# Below the Pico: T_CLK, then the GND and 3V3 runs, then one row of power parts.
TCLK_Y = PICO_YB + 2.72
GND_Y = PICO_YB + 4.72
V33_Y = PICO_YB + 7.22
PARTS_Y = PICO_YB + 10.22     # D1, J3, J2 and the wire hole
BOARD_H = PARTS_Y + 9.0
# Header legs removed before soldering: frees routing channels.
PICO_CUT = {2, 5, 17, 30, 32, 33, 34, 35}
PICO_GND = ["3", "8", "13", "18", "23", "28", "38"]


def uid(*parts):
    return str(uuid.uuid5(uuid.NAMESPACE_URL, "pico-paint-pcb/" + "/".join(map(str, parts))))


def pico_pin_xy(pin):
    """Board coordinates of a Pico pad (footprint rotated 90 degrees)."""
    if pin <= 20:
        return (PICO_X0 + (pin - 1) * 2.54, PICO_YB)
    return (PICO_X0 + (40 - pin) * 2.54, PICO_YT)


def sock(pin):
    """Board coordinates of display-socket pin (1 = VCC, rightmost)."""
    return (MODULE_W / 2 + HDR_DX + (7.5 - pin) * 2.54, HDR_Y)


# ---------------------------------------------------------------------------
# Netlist: one table drives both the schematic labels and the PCB pads.
# ---------------------------------------------------------------------------
NC = None
PICO_NETS = {
    1: NC, 2: NC, 3: "GND", 4: NC, 5: NC, 6: NC, 7: NC, 8: "GND", 9: NC,
    10: "T_IRQ", 11: "T_OUT", 12: NC, 13: "GND", 14: NC, 15: "T_DIN", 16: "T_CS",
    17: NC, 18: "GND", 19: "T_CLK", 20: NC,
    21: "LCD_CS", 22: "LCD_RST", 23: "GND", 24: "LCD_DC", 25: "LCD_MOSI", 26: NC,
    27: NC, 28: "GND", 29: "LCD_SCK", 30: NC, 31: "BL_PWM", 32: NC, 33: NC,
    34: NC, 35: NC, 36: "+3V3", 37: NC, 38: "GND", 39: "VSYS", 40: NC,
}
DISPLAY_PINS = ["VCC", "GND", "CS", "RESET", "D/C", "SDI", "SCK", "LED", "SDO",
                "T_CLK", "T_CS", "T_DIN", "T_DO", "T_IRQ"]
J1_NETS = {1: "+3V3", 2: "GND", 3: "LCD_CS", 4: "LCD_RST", 5: "LCD_DC", 6: "LCD_MOSI",
           7: "LCD_SCK", 8: "BL", 9: NC, 10: "T_CLK", 11: "T_CS", 12: "T_DIN",
           13: "T_OUT", 14: "T_IRQ"}

# ref: (value, symbol, footprint name, pcb (x, y, rot), schematic (x, y), {pin: net})
PARTS = {
    "U1": ("Pico 2 W + 2x 1x20 female socket 8.5mm", "MCU_Module:RaspberryPi_Pico_W", "RPi_Pico2W_Carrier_TT",
           (PICO_X0, PICO_YB, 90), (95.25, 101.6), PICO_NETS),
    "J1": ("1x14 female socket 8.5mm + 1x14 stacking header", "Connector_Generic:Conn_01x14", "Socket_1x14_P2.54_TT",
           (*sock(1), 270), (215.9, 91.44), J1_NETS),
    "R1": ("1k", "Device:R", "R_Axial_P7.62_TT", (26.46, PICO_YT - 6.38, 90), (175.26, 139.7),
           {1: "BL_PWM", 2: "BL"}),
    "R2": ("10k", "Device:R", "R_Axial_P7.62_TT", (29.60, PICO_YT - 6.38, 90), (190.5, 139.7),
           {1: "GND", 2: "BL"}),
    "C1": ("100uF 10V, max 8mm tall", "Device:C_Polarized", "CP_Radial_D6.3_P2.50_TT",
           (59.5, PICO_YT - 10.0, 180), (228.6, 139.7), {1: "+3V3", 2: "GND"}),
    "C2": ("100nF", "Device:C", "C_Disc_P2.50_TT", (59.5, PICO_YT - 4.0, 180), (243.84, 139.7),
           {1: "+3V3", 2: "GND"}),
    # Off-board parts on wires: the 18650 holder (cell charged outside the
    # device) and an external power switch.
    "J2": ("18650 holder (+, -)", "Connector_Generic:Conn_01x02", "WirePads_1x02_P4.8_TT",
           (34.06, PARTS_Y, 0), (30.48, 68.58), {1: "BAT", 2: "GND"}),
    "J3": ("Power switch", "Connector_Generic:Conn_01x02", "WirePads_1x02_P4.8_TT",
           (24.46, PARTS_Y, 0), (30.48, 101.6), {1: "BAT_SW", 2: "BAT"}),
    "D1": ("1N5817", "Device:D_Schottky", "D_DO-41_P10.16_TT", (9.5, PARTS_Y, 0),
           (30.48, 132.08), {1: "VSYS", 2: "BAT_SW"}),
}
# H1/H2 line up with the module's header-side holes (standoffs to the
# display); H3/H4 are at the carrier's own bottom corners (case mounts).
MODULE_HOLES = [(HOLE_INSET_X, HOLE_INSET_Y), (MODULE_W - HOLE_INSET_X, HOLE_INSET_Y),
                (HOLE_INSET_X, MODULE_H - HOLE_INSET_Y), (MODULE_W - HOLE_INSET_X, MODULE_H - HOLE_INSET_Y)]
for i, (hx, hy, value) in enumerate([(*MODULE_HOLES[0], "M3 standoff"), (*MODULE_HOLES[1], "M3 standoff"),
                                     (HOLE_INSET_X, BOARD_H - HOLE_INSET_Y, "M3 case mount"),
                                     (BOARD_W - HOLE_INSET_X, BOARD_H - HOLE_INSET_Y, "M3 case mount")],
                                    start=1):
    PARTS[f"H{i}"] = (value, "Mechanical:MountingHole", "MountingHole_3.2_TT",
                      (hx, hy, 0), (139.7 + 12.7 * i, 182.88), {})
# Pass-through for the battery and switch wires when the holder sits on the
# copper side of the board.
WIRE_HOLE = (47.0, PARTS_Y + 1.0)
PARTS["H5"] = ("battery wires", "Mechanical:MountingHole", "WireHole_3.5_NPTH",
               (*WIRE_HOLE, 0), (139.7 + 12.7 * 5, 182.88), {})


def footprint_of(ref):
    return PARTS[ref][2]


# ---------------------------------------------------------------------------
# Routing (all on B.Cu). Each entry: net, width, polyline in board mm.
# ---------------------------------------------------------------------------
def p(pin):
    return pico_pin_xy(pin)


def touch_route(pin, level, channel_x, sock_pin):
    """Bottom-row Pico pin -> under the Pico -> up through the cut-leg channel."""
    px, py = p(pin)
    sx, sy = sock(sock_pin)
    turn = 8.0
    dx = abs(channel_x - sx)
    return [(px, py), (px, level), (channel_x, level), (channel_x, turn),
            (sx, turn - dx), (sx, sy)]


def display_route(pin, sock_pin, knee_y):
    px, py = p(pin)
    sx, sy = sock(sock_pin)
    shift = px - sx
    return [(px, py), (px, knee_y), (sx, knee_y - shift), (sx, sy)]


def build_routes():
    s1, s2 = sock(1), sock(2)
    r = []
    # Touch controller (SPI1): IRQ, MISO, MOSI, CS, CLK.
    level = [PICO_YB - 3.18 - 2.0 * i for i in range(5)]  # horizontals between the rows
    r.append(("T_IRQ", SIG_W, touch_route(10, level[0], 16.2, 14)))
    r.append(("T_OUT", SIG_W, touch_route(11, level[1], 18.2, 13)))
    r.append(("T_DIN", SIG_W, touch_route(15, level[2], 20.2, 12)))
    r.append(("T_CS", SIG_W, touch_route(16, level[3], 22.2, 11)))
    # GP14 sits at the antenna end, next to the footprint's antenna keep-out
    # between the rows. Leave it downwards and come back up through pin 17's
    # cut-leg position, just left of the keep-out.
    clk = touch_route(19, level[4], 24.2, 10)
    gp13_x = p(17)[0]
    r.append(("T_CLK", SIG_W, [clk[0], (clk[0][0], TCLK_Y), (gp13_x, TCLK_Y), (gp13_x, level[4])]
              + clk[2:]))
    # Display (SPI0).
    sck = sock(7)
    r.append(("LCD_SCK", SIG_W, [p(29), (p(29)[0], PICO_YT - 2.5), (sck[0], PICO_YT - 3.1), sck]))
    knee = PICO_YT - 6.0
    r.append(("LCD_MOSI", SIG_W, display_route(25, 6, knee)))
    r.append(("LCD_DC", SIG_W, display_route(24, 5, knee)))
    r.append(("LCD_RST", SIG_W, display_route(22, 4, knee)))
    r.append(("LCD_CS", SIG_W, display_route(21, 3, knee)))
    # Backlight: GP26 -> R1 -> LED, R2 pull-down.
    r1 = PARTS["R1"][3]
    r2 = PARTS["R2"][3]
    r1_top = (r1[0], r1[1] - 7.62)
    r2_top = (r2[0], r2[1] - 7.62)
    r.append(("BL_PWM", SIG_W, [p(31), (r1[0], r1[1])]))
    r.append(("BL", SIG_W, [r1_top, r2_top, sock(8)]))
    # Display power: GND and 3V3 run around the antenna end of the Pico.
    c1, c2 = PARTS["C1"][3], PARTS["C2"][3]
    r.append(("GND", PWR_W, [p(13), (p(13)[0], GND_Y), (57.0, GND_Y), (57.0, c2[1]),
                             (57.0, c1[1]), (57.0, 15.5), (51.0, 9.5), (s2[0], 9.5), s2]))
    r.append(("+3V3", PWR_W, [p(36), (p(36)[0], V33_Y), (59.5, V33_Y), (59.5, c2[1]),
                              (59.5, c1[1]), (59.5, 13.0), (53.5, 7.0), (s1[0], 7.0), s1]))
    # Power path: battery -> external switch -> D1 -> VSYS. D1 also stops USB
    # (VBUS -> VSYS inside the Pico) from back-feeding the cell.
    j2, j3 = PARTS["J2"][3], PARTS["J3"][3]
    d1 = PARTS["D1"][3]
    r.append(("VSYS", PWR_W, [p(39), (p(39)[0], d1[1] - 1.5), (p(39)[0] + 1.5, d1[1]),
                              (d1[0], d1[1])]))
    r.append(("BAT_SW", PWR_W, [(d1[0] + 10.16, d1[1]), (j3[0], j3[1])]))
    r.append(("BAT", PWR_W, [(j3[0] + 4.8, j3[1]), (j2[0], j2[1])]))
    return r


# ---------------------------------------------------------------------------
# Footprints: library footprints with enlarged pads for hand etching/drilling.
# ---------------------------------------------------------------------------
def lib_fp(lib, name):
    path = os.path.join(SHARE, "footprints", lib + ".pretty", name + ".kicad_mod")
    return parse(open(path, encoding="utf-8").read())[0]


def set_pad(node, shape, size, drill):
    node[3] = Sym(shape)
    keep = []
    for child in node:
        if isinstance(child, list) and child and child[0] in ("primitives", "options", "chamfer_ratio",
                                                              "chamfer", "roundrect_rratio"):
            continue
        keep.append(child)
    node[:] = keep
    first(node, "size")[1:] = [size[0], size[1]]
    d = first(node, "drill")
    d[1:] = [drill]
    if shape == "roundrect":
        idx = node.index(d) + 1
        node.insert(idx, [Sym("roundrect_rratio"), 0.15])
    return node


def silk_line(x1, y1, x2, y2, key, layer="F.SilkS", width=0.15):
    return [Sym("fp_line"), [Sym("start"), x1, y1], [Sym("end"), x2, y2],
            [Sym("stroke"), [Sym("width"), width], [Sym("type"), Sym("solid")]],
            [Sym("layer"), layer], [Sym("uuid"), uid("fp", key)]]


def fp_text(text, x, y, key, layer="F.Fab", size=0.8):
    return [Sym("fp_text"), Sym("user"), text, [Sym("at"), x, y, 90],
            [Sym("unlocked"), Sym("yes")], [Sym("layer"), layer], [Sym("uuid"), uid("fptext", key)],
            [Sym("effects"), [Sym("font"), [Sym("size"), size, size], [Sym("thickness"), 0.12]]]]


def make_fp(lib, src, name, pad_fn, descr, extra=None):
    fp = lib_fp(lib, src)
    fp[1] = name
    out = []
    for node in fp:
        if isinstance(node, list) and node:
            if node[0] == "pad":
                node = pad_fn(node)
                if node is None:
                    continue
            elif node[0] == "descr":
                node = [node[0], descr]
            elif node[0] == "property" and node[1] == "Value":
                node[2] = name
        out.append(node)
    if extra:
        extra(out)
    with open(os.path.join(PRETTY, name + ".kicad_mod"), "w", encoding="utf-8", newline="\n") as f:
        f.write(dump(out) + "\n")


def build_footprints():
    os.makedirs(PRETTY, exist_ok=True)
    for old in os.listdir(PRETTY):  # drop footprints that are no longer generated
        if old.endswith(".kicad_mod"):
            os.remove(os.path.join(PRETTY, old))

    def pico_pad(node):
        num = int(node[1])
        if num in PICO_CUT:
            # Keep the pad number (so the board matches the schematic) as a
            # tiny dot on the top copper layer, which a single-sided board
            # never etches: no hole and nothing in the B.Cu track channel.
            return [Sym("pad"), node[1], Sym("smd"), Sym("circle"), first(node, "at"),
                    [Sym("size"), 0.3, 0.3], [Sym("layers"), "F.Cu"], [Sym("uuid"), uid("cutpad", num)]]
        return set_pad(node, "roundrect" if num == 1 else "oval", (2.4, 1.9), 1.0)

    def pico_extra(fp):
        # 3D view: show the Pico plugged into 8.5 mm female sockets (the stack the case is built for).
        for n in fp:
            if isinstance(n, list) and n and n[0] == "model":
                show = n[1].endswith("RaspberryPi_Pico_PinSockets_H8.50mm.step")
                n[:] = [c for c in n if not (isinstance(c, list) and c and c[0] == "hide")]
                if not show:
                    n.insert(2, [Sym("hide"), Sym("yes")])
        idx = next(i for i, n in enumerate(fp) if isinstance(n, list) and n and n[0] == "attr") + 1
        fp.insert(idx, [Sym("jumper_pad_groups"), PICO_GND])
        for num in sorted(PICO_CUT):
            x, y = (0.0, (num - 1) * 2.54) if num <= 20 else (17.78, (40 - num) * 2.54)
            fp.append(silk_line(x - 0.7, y - 0.7, x + 0.7, y + 0.7, f"cut{num}a"))
            fp.append(silk_line(x - 0.7, y + 0.7, x + 0.7, y - 0.7, f"cut{num}b"))
            fp.append(fp_text("CUT", x + (1.8 if num <= 20 else -1.8), y, f"cut{num}"))

    make_fp("Module", "RaspberryPi_Pico_Common_THT", "RPi_Pico2W_Carrier_TT", pico_pad,
            "Raspberry Pi Pico 2 W on 2.54 mm male headers, toner-transfer pads. Header legs marked "
            "X/CUT are removed so tracks can pass; GND pads are internally connected.", pico_extra)

    def inline_pad(node):
        return set_pad(node, "roundrect" if node[1] == "1" else "oval", (2.4, 1.9), 1.0)

    make_fp("Connector_PinSocket_2.54mm", "PinSocket_1x14_P2.54mm_Vertical", "Socket_1x14_P2.54_TT",
            inline_pad, "1x14 2.54 mm female socket for the display header, toner-transfer pads")
    make_fp("Connector_Wire", "SolderWire-0.5sqmm_1x02_P4.8mm_D0.9mm_OD2.3mm", "WirePads_1x02_P4.8_TT",
            lambda n: set_pad(n, "roundrect" if n[1] == "1" else "circle", (2.8, 2.8), 1.1),
            "Two solder pads for wires up to 0.5 mm2, toner-transfer pads",
            # The pads stand for real parts (holder, switch), so keep them in the BOM.
            lambda fp: [n.remove(Sym("exclude_from_bom")) for n in fp
                        if isinstance(n, list) and n and n[0] == "attr" and "exclude_from_bom" in n])
    make_fp("Resistor_THT", "R_Axial_DIN0207_L6.3mm_D2.5mm_P7.62mm_Horizontal", "R_Axial_P7.62_TT",
            lambda n: set_pad(n, "circle", (2.0, 2.0), 0.8), "Axial 0207 resistor, 7.62 mm pitch, toner-transfer pads")
    make_fp("Diode_THT", "D_DO-41_SOD81_P10.16mm_Horizontal", "D_DO-41_P10.16_TT",
            lambda n: set_pad(n, "roundrect" if n[1] == "1" else "circle", (2.4, 2.4), 1.1),
            "DO-41 diode, 10.16 mm pitch, toner-transfer pads")
    make_fp("Capacitor_THT", "CP_Radial_D6.3mm_P2.50mm", "CP_Radial_D6.3_P2.50_TT",
            lambda n: set_pad(n, "roundrect" if n[1] == "1" else "circle", (1.9, 1.9), 0.8),
            "Radial electrolytic 6.3 mm, 2.5 mm pitch, toner-transfer pads")
    make_fp("Capacitor_THT", "C_Disc_D3.0mm_W1.6mm_P2.50mm", "C_Disc_P2.50_TT",
            lambda n: set_pad(n, "circle", (1.9, 1.9), 0.8), "Ceramic disc, 2.5 mm pitch, toner-transfer pads")

    def hole_pad(node):
        node[1] = ""
        return set_pad(node, "circle", (5.0, 5.0), HOLE_DRILL)

    make_fp("MountingHole", "MountingHole_3.2mm_M3_Pad", "MountingHole_3.2_TT", hole_pad,
            "M3 mounting hole with a copper ring that centres the drill; not connected")
    make_fp("MountingHole", "MountingHole_3.2mm_M3", "WireHole_3.5_NPTH",
            lambda n: set_pad(n, "circle", (3.5, 3.5), 3.5),
            "3.5 mm unplated hole for wires; the ground-fill clearance ring marks it on the print")


# ---------------------------------------------------------------------------
# Schematic
# ---------------------------------------------------------------------------
_SYMLIB_CACHE = {}


def lib_symbol(lib_id):
    lib, name = lib_id.split(":")
    if lib not in _SYMLIB_CACHE:
        path = os.path.join(SHARE, "symbols", lib + ".kicad_sym")
        root = parse(open(path, encoding="utf-8").read())[0]
        _SYMLIB_CACHE[lib] = {s[1]: s for s in find(root, "symbol")}
    syms = _SYMLIB_CACHE[lib]
    sym = copy.deepcopy(syms[name])
    ext = first(sym, "extends")
    if ext:
        base = copy.deepcopy(syms[ext[1]])
        derived = {pp[1]: pp for pp in find(sym, "property")}
        flat = [Sym("symbol"), lib_id]
        seen = set()
        for node in base[2:]:
            if isinstance(node, list) and node and node[0] == "property" and node[1] in derived:
                node = derived[node[1]]
                seen.add(node[1])
            elif isinstance(node, list) and node and node[0] == "symbol":
                node = [node[0], node[1].replace(ext[1], name, 1)] + node[2:]
            flat.append(node)
        for key, prop in derived.items():
            if key not in seen:
                flat.insert(2, prop)
        return flat
    sym[1] = lib_id
    return sym


def symbol_pins(lib_sym):
    pins = {}
    for sub in find(lib_sym, "symbol"):
        for pin in find(sub, "pin"):
            at = first(pin, "at")
            pins[str(first(pin, "number")[1])] = (first(pin, "name")[1], float(at[1]), float(at[2]),
                                                  float(at[3]))
    return pins


def eff(justify=None, hide=False):
    e = [Sym("effects"), [Sym("font"), [Sym("size"), 1.27, 1.27]]]
    if justify:
        e.append([Sym("justify")] + [Sym(j) for j in justify.split()])
    return e


def prop(name, value, x, y, hide=False, justify=None):
    node = [Sym("property"), name, value, [Sym("at"), x, y, 0]]
    if hide:
        node.append([Sym("hide"), Sym("yes")])
    node.append(eff(justify))
    return node


ROOT_UUID = uid("root")


def place_symbol(ref, value, lib_id, footprint, x, y, lib_sym):
    pins = symbol_pins(lib_sym)
    node = [Sym("symbol"), [Sym("lib_id"), lib_id], [Sym("at"), x, y, 0], [Sym("unit"), 1],
            [Sym("exclude_from_sim"), Sym("no")], [Sym("in_bom"), Sym("no" if ref[0] in "#H" else "yes")],
            [Sym("on_board"), Sym("yes" if not ref.startswith("#") else "no")], [Sym("dnp"), Sym("no")],
            [Sym("uuid"), uid("sym", ref)],
            prop("Reference", ref, x + 2.54, y - 1.27, hide=ref.startswith("#"), justify="left"),
            prop("Value", value, x + 2.54, y + 1.27, justify="left"),
            prop("Footprint", footprint, x, y, hide=True),
            prop("Datasheet", "", x, y, hide=True),
            prop("Description", "", x, y, hide=True)]
    for num in pins:
        node.append([Sym("pin"), num, [Sym("uuid"), uid("pin", ref, num)]])
    node.append([Sym("instances"), [Sym("project"), NAME,
                                    [Sym("path"), "/" + ROOT_UUID, [Sym("reference"), ref], [Sym("unit"), 1]]]])
    return node, pins


def label(net, x, y, pin_angle):
    angle = (pin_angle + 180) % 360
    just = "left bottom" if angle in (0, 90) else "right bottom"
    return [Sym("label"), net, [Sym("at"), round(x, 4), round(y, 4), angle], eff(just),
            [Sym("uuid"), uid("label", net, x, y)]]


def no_connect(x, y):
    return [Sym("no_connect"), [Sym("at"), round(x, 4), round(y, 4)], [Sym("uuid"), uid("nc", x, y)]]


def note(text, x, y, size=1.27):
    return [Sym("text"), text, [Sym("exclude_from_sim"), Sym("no")], [Sym("at"), x, y, 0],
            [Sym("effects"), [Sym("font"), [Sym("size"), size, size]], [Sym("justify"), Sym("left"), Sym("top")]],
            [Sym("uuid"), uid("text", text[:40])]]


def unconnected_net(ref, pin_name, num):
    return f"unconnected-({ref}-{pin_name}-Pad{num})" if pin_name else f"unconnected-({ref}-Pad{num})"


def build_schematic():
    lib_syms = {}
    items = []
    pad_nets = {}  # (ref, pad) -> net name used on the PCB
    for ref, (value, lib_id, fp_name, _pcb, (sx, sy), nets) in PARTS.items():
        if lib_id not in lib_syms:
            lib_syms[lib_id] = lib_symbol(lib_id)
        node, pins = place_symbol(ref, value, lib_id, f"{LIB}:{fp_name}", sx, sy, lib_syms[lib_id])
        items.append(node)
        placed = set()
        for num, (pin_name, px, py, pa) in pins.items():
            x, y = sx + px, sy - py
            net = nets.get(int(num))
            pad_nets[(ref, num)] = "/" + net if net else unconnected_net(ref, pin_name, num)
            if (x, y) in placed:
                continue
            placed.add((x, y))
            items.append(label(net, x, y, pa) if net else no_connect(x, y))

    flag = "power:PWR_FLAG"
    lib_syms[flag] = lib_symbol(flag)
    node, _pins = place_symbol("#FLG01", "PWR_FLAG", flag, "", 25.4, 147.32, lib_syms[flag])
    items.append(node)
    items.append(label("VSYS", 25.4, 147.32, 90))

    items.append(note(
        "Pico Paint carrier v2 - single-sided, toner transfer.\n"
        "Firmware pin map: build with -DPAINT_PIN_MAP_PCB=1 (include/config.h).\n"
        "Display SPI0: SCK GP22, MOSI GP19, CS GP16, D/C GP18, RESET GP17, LED GP26 (PWM via R1).\n"
        "Touch SPI1: CLK GP14, MOSI GP11, MISO GP8, CS GP12, IRQ GP7.\n"
        "Pins marked no-connect at 1, 2, 5, 17, 30, 32-35: header legs are cut so tracks can pass.",
        20.32, 17.78))
    items.append(note(
        "Battery: one 18650 Li-ion cell in a holder on wires (J2), charged outside\n"
        "the device. External power switch on wires (J3). D1 joins the battery to\n"
        "VSYS and stops USB (VBUS -> VSYS inside the Pico) from charging the cell.\n"
        "No over-discharge protection on the board: use protected cells or add a\n"
        "1S protection board at the holder.", 20.32, 165.1))

    sch = [Sym("kicad_sch"), [Sym("version"), 20250610], [Sym("generator"), "eeschema"],
           [Sym("generator_version"), "10.0"], [Sym("uuid"), ROOT_UUID], [Sym("paper"), "A4"],
           [Sym("title_block"), [Sym("title"), "Pico Paint carrier board"], [Sym("date"), "2026-11-30"],
            [Sym("rev"), "2"], [Sym("comment"), 1, "Single-sided THT board for toner transfer"]],
           [Sym("lib_symbols")] + list(lib_syms.values())]
    sch += items
    sch.append([Sym("sheet_instances"), [Sym("path"), "/", [Sym("page"), "1"]]])
    sch.append([Sym("embedded_fonts"), Sym("no")])
    with open(os.path.join(PROJ, NAME + ".kicad_sch"), "w", encoding="utf-8", newline="\n") as f:
        f.write(dump(sch) + "\n")
    return pad_nets


# ---------------------------------------------------------------------------
# Board
# ---------------------------------------------------------------------------
def P(x, y):
    return pcbnew.VECTOR2I(pcbnew.FromMM(OX + x), pcbnew.FromMM(OY + y))


def mm(v):
    return pcbnew.FromMM(v)


def add_line(board, layer, a, b, width=0.15):
    s = pcbnew.PCB_SHAPE(board)
    s.SetShape(pcbnew.SHAPE_T_SEGMENT)
    s.SetStart(P(*a))
    s.SetEnd(P(*b))
    s.SetLayer(layer)
    s.SetWidth(mm(width))
    board.Add(s)


def add_circle(board, layer, c, r, width=0.15):
    s = pcbnew.PCB_SHAPE(board)
    s.SetShape(pcbnew.SHAPE_T_CIRCLE)
    s.SetStart(P(*c))
    s.SetEnd(P(c[0] + r, c[1]))
    s.SetLayer(layer)
    s.SetWidth(mm(width))
    board.Add(s)


def add_rect(board, layer, a, b, width=0.15):
    for p1, p2 in [((a[0], a[1]), (b[0], a[1])), ((b[0], a[1]), (b[0], b[1])),
                   ((b[0], b[1]), (a[0], b[1])), ((a[0], b[1]), (a[0], a[1]))]:
        add_line(board, layer, p1, p2, width)


def add_text(board, layer, text, x, y, size=1.0, angle=0, mirrored=False, thickness=None,
             justify="center"):
    t = pcbnew.PCB_TEXT(board)
    t.SetText(text)
    t.SetPosition(P(x, y))
    t.SetLayer(layer)
    t.SetTextSize(pcbnew.VECTOR2I(mm(size), mm(size)))
    t.SetTextThickness(mm(thickness if thickness else max(0.12, size * 0.15)))
    t.SetTextAngleDegrees(angle)
    if mirrored:
        t.SetMirrored(True)
    t.SetHorizJustify({"left": pcbnew.GR_TEXT_H_ALIGN_LEFT, "right": pcbnew.GR_TEXT_H_ALIGN_RIGHT,
                       "center": pcbnew.GR_TEXT_H_ALIGN_CENTER}[justify])
    board.Add(t)


def add_zone(board, layer, pts, net=None, rule_area=False, name=""):
    z = pcbnew.ZONE(board)
    z.SetLayer(layer)
    z.SetZoneName(name)
    outline = z.Outline()
    outline.NewOutline()
    for x, y in pts:
        v = P(x, y)
        outline.Append(v.x, v.y)
    if rule_area:
        z.SetIsRuleArea(True)
        z.SetDoNotAllowZoneFills(True)
        z.SetDoNotAllowTracks(False)
        z.SetDoNotAllowVias(False)
        z.SetDoNotAllowPads(False)
        z.SetDoNotAllowFootprints(False)
    else:
        z.SetNet(net)
        z.SetLocalClearance(mm(ZONE_CLEARANCE))
        z.SetMinThickness(mm(0.5))
        z.SetThermalReliefGap(mm(0.8))
        z.SetThermalReliefSpokeWidth(mm(0.8))
        z.SetPadConnection(pcbnew.ZONE_CONNECTION_THERMAL)
        z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS)
    board.Add(z)
    return z


def build_board(pad_nets):
    path = os.path.join(PROJ, NAME + ".kicad_pcb")
    board = pcbnew.NewBoard(path)
    board.SetCopperLayerCount(2)
    ds = board.GetDesignSettings()
    ds.m_CopperEdgeClearance = mm(0.5)

    nets = {}

    def net(name):
        if name not in nets:
            n = pcbnew.NETINFO_ITEM(board, name)
            board.Add(n)
            nets[name] = n
        return nets[name]

    for ref, (value, lib_id, fp_name, (x, y, rot), _sch, _nets) in PARTS.items():
        fp = pcbnew.FootprintLoad(PRETTY, fp_name)
        fp.SetFPID(pcbnew.LIB_ID(LIB, fp_name))
        fp.SetReference(ref)
        fp.SetValue(value)
        fp.SetPosition(P(x, y))
        fp.SetOrientationDegrees(rot)
        fp.SetPath(pcbnew.KIID_PATH("/" + uid("sym", ref)))
        if hasattr(fp, "SetSheetname"):
            fp.SetSheetname("/")
            fp.SetSheetfile(NAME + ".kicad_sch")
        board.Add(fp)
        for pad in fp.Pads():
            key = (ref, pad.GetNumber())
            if key in pad_nets:
                pad.SetNet(net(pad_nets[key]))
        fp.Reference().SetVisible(ref[0] not in "H")
        fp.Value().SetVisible(False)

    for name, width, pts in build_routes():
        n = net("/" + name)
        for a, b in zip(pts, pts[1:]):
            t = pcbnew.PCB_TRACK(board)
            t.SetStart(P(*a))
            t.SetEnd(P(*b))
            t.SetWidth(mm(width))
            t.SetLayer(pcbnew.B_Cu)
            t.SetNet(n)
            board.Add(t)

    # Outline.
    add_rect(board, pcbnew.Edge_Cuts, (0, 0), (BOARD_W, BOARD_H), 0.1)

    # Ground pour on the copper side, kept away from the Pico W antenna.
    add_zone(board, pcbnew.B_Cu, [(0, 0), (BOARD_W, 0), (BOARD_W, BOARD_H), (0, BOARD_H)],
             net=net("/GND"), name="GND")
    ant_x = PICO_X0 + 49.39
    add_zone(board, pcbnew.B_Cu, [(ant_x - 7.5, PICO_YT - 4), (ant_x + 3.0, PICO_YT - 4),
                                  (ant_x + 3.0, PICO_YB + 4), (ant_x - 7.5, PICO_YB + 4)],
             rule_area=True, name="Pico W antenna: no copper pour")

    # Copper-side text (reads correctly from the copper side).
    add_text(board, pcbnew.B_Cu, "PICO PAINT v2 - COPPER SIDE", BOARD_W / 2, BOARD_H - 2.6, size=1.5,
             mirrored=True)

    # Component-side silkscreen.
    for pin in range(1, 15):
        x, y = sock(pin)
        add_text(board, pcbnew.F_SilkS, DISPLAY_PINS[pin - 1], x, y + 3.0, size=0.8, angle=90,
                 justify="right")
    add_text(board, pcbnew.F_SilkS, "DISPLAY HEADER", 10.5, HDR_Y + 9.0, size=1.0)
    j2, j3 = PARTS["J2"][3], PARTS["J3"][3]
    add_text(board, pcbnew.F_SilkS, "SWITCH", j3[0] + 2.4, j3[1] + 2.8, size=1.0)
    add_text(board, pcbnew.F_SilkS, "BAT+", j2[0], j2[1] + 2.8, size=1.0)
    add_text(board, pcbnew.F_SilkS, "BAT-", j2[0] + 4.8, j2[1] + 2.8, size=1.0)
    add_text(board, pcbnew.F_SilkS, "18650, charged outside", BOARD_W / 2, j2[1] + 4.8, size=0.9)
    add_text(board, pcbnew.F_SilkS, "WIRES", WIRE_HOLE[0] + 2.6, WIRE_HOLE[1], size=0.9,
             justify="left")
    add_text(board, pcbnew.F_SilkS, "USB", 3.0, PICO_YT - 3.5, size=1.0, justify="left")
    add_text(board, pcbnew.F_SilkS, "ANT", ant_x - 2.5, PICO_YT - 3.5, size=1.0)
    add_text(board, pcbnew.F_SilkS, "PICO PAINT carrier v2", BOARD_W / 2, BOARD_H - 1.8, size=1.2)

    # Print checks on user layers: a 50 mm scale bar under the board (User.2)
    # and a mirrored fit-check drawing beside it (User.1).
    def scale_bar(layer, x0, y0):
        add_line(board, layer, (x0, y0), (x0 + 50, y0), 0.3)
        for i in range(6):
            add_line(board, layer, (x0 + 10 * i, y0 - 1.5), (x0 + 10 * i, y0 + 1.5), 0.3)
        add_text(board, layer, "50 mm - measure! must be exactly 50.0", x0 + 25, y0 + 3.5, size=1.5)

    scale_bar(pcbnew.User_2, 0, BOARD_H + 6)
    fx = BOARD_W + 15

    def mir(x, y):
        return (fx + MODULE_W - x, y)

    add_rect(board, pcbnew.User_1, mir(0, 0), mir(MODULE_W, MODULE_H), 0.2)
    # Where the carrier ends (dashed).
    x = 0.0
    while x < BOARD_W:
        add_line(board, pcbnew.User_1, mir(x, BOARD_H), mir(min(x + 2.0, BOARD_W), BOARD_H), 0.15)
        x += 4.0
    add_text(board, pcbnew.User_1, "carrier ends here", fx + MODULE_W / 2, BOARD_H - 1.5, size=1.2)
    for x, y in MODULE_HOLES:
        cx, cy = mir(x, y)
        add_circle(board, pcbnew.User_1, (cx, cy), HOLE_DRILL / 2, 0.2)
        add_line(board, pcbnew.User_1, (cx - 2.5, cy), (cx + 2.5, cy), 0.1)
        add_line(board, pcbnew.User_1, (cx, cy - 2.5), (cx, cy + 2.5), 0.1)
    for pin in range(1, 15):
        cx, cy = mir(*sock(pin))
        add_circle(board, pcbnew.User_1, (cx, cy), 0.5, 0.2)
        add_text(board, pcbnew.User_1, DISPLAY_PINS[pin - 1], cx, cy + 2.0, size=0.9, angle=90,
                 justify="right")
    for i, line in enumerate(["FIT CHECK (print at 100%)", "Module face down, back up.",
                              "Lay this sheet printed side up", "on the module's back:",
                              "header pins in the circles,", "labels match the module's,",
                              "holes over the holes."]):
        add_text(board, pcbnew.User_1, line, fx + MODULE_W / 2, 30 + i * 3.0, size=1.6)
    scale_bar(pcbnew.User_1, fx + 6, MODULE_H + 6)

    pcbnew.SaveBoard(path, board)
    return path


# ---------------------------------------------------------------------------
# Project files
# ---------------------------------------------------------------------------
def write_project():
    pro = {
        "board": {
            "design_settings": {
                "rules": {
                    "min_clearance": 0.45,
                    "min_copper_edge_clearance": 0.5,
                    "min_track_width": 0.5,
                    "min_through_hole_diameter": 0.7,
                    "min_hole_to_hole": 0.5,
                    "min_hole_clearance": 0.25,
                    "min_via_diameter": 1.0,
                    "min_via_annular_width": 0.2,
                    "min_silk_clearance": 0.0,
                },
                "rule_severities": {
                    "silk_overlap": "ignore",
                    "silk_over_copper": "ignore",
                    "silk_edge_clearance": "ignore",
                    "text_height": "ignore",
                    "text_thickness": "ignore",
                    "courtyards_overlap": "warning",
                    "lib_footprint_issues": "ignore",
                },
            },
        },
        "net_settings": {
            "classes": [
                {"name": "Default", "clearance": CLEARANCE, "track_width": SIG_W, "via_diameter": 1.2,
                 "via_drill": 0.6, "priority": 2147483647},
                {"name": "Power", "clearance": CLEARANCE, "track_width": PWR_W, "via_diameter": 1.6,
                 "via_drill": 0.8, "priority": 0},
            ],
            "netclass_patterns": [{"netclass": "Power", "pattern": "/" + n}
                                  for n in ("GND", "+3V3", "VSYS", "BAT", "BAT_SW")],
            "meta": {"version": 4},
        },
        "meta": {"filename": NAME + ".kicad_pro", "version": 3},
    }
    with open(os.path.join(PROJ, NAME + ".kicad_pro"), "w", encoding="utf-8", newline="\n") as f:
        json.dump(pro, f, indent=2)
        f.write("\n")
    with open(os.path.join(PROJ, NAME + ".kicad_dru"), "w", encoding="utf-8", newline="\n") as f:
        f.write('(version 1)\n\n'
                '# Pico GND pads sit in small pour pockets; one thermal spoke is enough\n'
                '# because the pads are also joined inside the Pico module.\n'
                '(rule "single spoke ok"\n'
                '\t(condition "A.Type == \'Zone\' || B.Type == \'Zone\'")\n'
                '\t(constraint min_resolved_spokes 1))\n')
    with open(os.path.join(PROJ, "fp-lib-table"), "w", encoding="utf-8", newline="\n") as f:
        f.write('(fp_lib_table\n\t(version 7)\n\t(lib (name "%s")(type "KiCad")(uri "${KIPRJMOD}/%s.pretty")'
                '(options "")(descr "Pico Paint toner-transfer footprints"))\n)\n' % (LIB, LIB))


def main():
    build_footprints()
    pad_nets = build_schematic()
    build_board(pad_nets)
    write_project()
    print("generated", NAME, "in", PROJ)


if __name__ == "__main__":
    main()
