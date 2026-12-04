"""Pico Paint enclosure: front tub + back lid, built in the active Fusion design.

Run from Fusion: Utilities > Scripts and Add-Ins > "+" (add from this computer)
> pick this folder > Run. Running it again replaces the previous build.

Writes next to this folder (hardware/case/):
  stl/front.stl, stl/lid.stl      print these
  stl/spacer.stl                  print four
  stl/pico-paint-case-all.stl     all of the above on one plate, in print orientation
  pico-paint-case.f3d             the whole design (parts + reference models)
  preview/*.png, preview/build_log.txt

Coordinates in this file are "device" millimetres, front view of the display
with the header edge at the top:
  x  0 .. 61.74   left -> right across the module (USB side is x = 0)
  y  0 .. 108.04  header edge -> far edge
  z  depth from the glass front (0) towards the back (+)
Module data: LCDwiki MSP4021 outline drawing. Carrier data: hardware/pcb.
"""

import math
import os
import struct
import traceback

import adsk.core
import adsk.fusion

# hardware/case/ (this script lives in hardware/case/PicoPaintCover/). When the
# code is run without a file (e.g. pasted into Fusion), set CASE_DIR first.
OUT = globals().get("CASE_DIR") or os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# ---------------------------------------------------------------------------
# Display module (MSP4021 drawing)
# ---------------------------------------------------------------------------
MOD_W, MOD_H = 61.74, 108.04
GLASS_T = 4.05                 # glass front -> module PCB front (5.65 total - 1.60 PCB)
PCB_T = 1.60
MOD_BACK_Z = GLASS_T + PCB_T   # 5.65
MOD_HOLES = [(3.42, 3.00), (58.32, 3.00), (3.42, 105.04), (58.32, 105.04)]
GLASS = (0.43, 6.72, 61.31, 101.29)      # LCD backlight / touch panel outline (x0, y0, x1, y1)
LCD_AA = (3.03, 15.12, 58.71, 98.64)     # visible area
RTP_VA = (2.43, 14.07, 59.31, 99.29)     # touch-panel viewing area (window must stay inside)
HDR_Y = 2.00                             # header pin row
HDR_X0 = 14.36                           # pin 14 .. pin 1 at HDR_X0 + i * 2.54
HDR_PLASTIC = 2.56                       # male header spacer on the module back

# ---------------------------------------------------------------------------
# Carrier stack (hardware/pcb)
# ---------------------------------------------------------------------------
# The Pico plugs into two 1x20 female sockets on the carrier. That stack is too
# tall for a carrier plugged straight onto the module, so a second 1x14 female
# socket (or a stacking header) sits between J1 and the module's header.
SOCKET_H = 8.50                 # J1, the J1 extension and the Pico sockets
# Module PCB back -> carrier's component side, measured on the assembled stack
# (the nominal 19.56 mm below came out at 23). Printed spacers at H1/H2 set it.
CARRIER_GAP = 23.0
CONN_STACK = HDR_PLASTIC + 2 * SOCKET_H                # 19.56: header plastic + extension + J1, nominal
CARRIER_TOP_Z = MOD_BACK_Z + CARRIER_GAP               # 28.65
CARRIER_BACK_Z = CARRIER_TOP_Z + PCB_T                 # 30.25
CARRIER_H = 64.0
CARRIER_HOLES = [(3.42, 3.00), (58.32, 3.00), (3.42, 61.00), (58.32, 61.00)]
JOINTS = 1.5                    # solder joints / clipped legs on the copper side
PICO_ROWS = (27.00, 44.78)      # y of the Pico's two pin rows
PICO_X = (2.23, 53.23)          # Pico PCB, USB end at x = 2.23
# Pico on its own soldered 2.54 mm male headers (standard 11.5 mm pins: 3.0 short
# side up through the Pico, 2.5 plastic, 6.0 long side into the socket).
PICO_HDR = 2.50                 # header plastic, resting on the socket
PIN_TIP = 2.0                   # short pins sticking out of the Pico's component side
MOD_PARTS_H = 3.0               # tallest parts on the module's back
USB_Y = sum(PICO_ROWS) / 2      # 35.89
PICO_BACK_Z = CARRIER_TOP_Z - SOCKET_H - PICO_HDR      # 17.65
PICO_FRONT_Z = PICO_BACK_Z - 1.0                       # 16.65, component side (faces the display)
USB_Z = PICO_FRONT_Z - 1.4                             # micro-USB centre

# ---------------------------------------------------------------------------
# Printed spacers (instead of bought standoffs): round tubes with an M3 pilot
# hole right through; the M3 screws cut their own thread from both ends. All
# four are the same, so the far pair is as long as the H1/H2 pair.
# ---------------------------------------------------------------------------
SPACER_L = CARRIER_GAP      # module -> carrier (H1/H2), and module -> lid pads (far end)
SPACER_D = 6.0
SPACER_PILOT_D = 2.8        # looser than PILOT_D: 2.6 printed too tight for the long, upright tubes

# ---------------------------------------------------------------------------
# Bought parts
# ---------------------------------------------------------------------------
HOLDER =(78.0, 21.0, 20.0)  # 1x18650 holder with cell: length (along x), width (y), height (z)
# Slide switch, as in the Snake-EX2-AVR case: the switch body sits in a 6 x 12 mm
# slot through a 10 mm deep sleeve, lever out of the side.
SWITCH_SLOT = (6.0, 12.0)   # y, z
SWITCH_SLEEVE = 10.0        # slot depth (x), outer wall included
SWITCH_Y = 97.0             # slot centre (y), USB-side wall, past the holder
SWITCH_SCREW_D = 2.0        # two screw holes above and below the slot (as in Snake)
SWITCH_SCREW_PITCH = 15.0
SWITCH_SCREW_DEPTH = 8.0    # blind, from the outer face

# ---------------------------------------------------------------------------
# Case
# ---------------------------------------------------------------------------
CLR = 0.40                  # module edge -> inner wall
WALL = 2.0
FRONT_T = 1.6
FRONT_GAP = 0.30            # glass -> front plate (the bezel must not press the touch panel)
LID_T = 2.0
R_OUT = 3.0
BOSS_D = 6.5
SCREW_D = 3.3
CSK_D = 6.8                 # M3 flat head (ISO 10642 head is up to 6.72)
SCREW_L = 12.0              # every M3 screw is an M3 x 12 flat head
PILOT_D = 2.6               # M3 screwed straight into the print (case; spacers use SPACER_PILOT_D)
WINDOW_MARGIN = 0.5         # window = visible area + this, all round
WINDOW_CHAMFER = 0.8
EDGE_FILLET = 1.0
USB_CUT = (12.0, 9.0)       # y, z (room for the plug's moulding)

REAR_GAP = 0.5              # copper-side joints -> lid
BAY_CLR = 0.5               # holder -> side walls
HOLDER_GAP = 0.5            # module-back parts -> holder

FRONT_OUT_Z = -(FRONT_GAP + FRONT_T)                       # -1.9
FRONT_IN_Z = -FRONT_GAP
# The holder lies across the case behind the module, past the carrier's end.
# Depth: whichever needs more, the carrier stack or the holder behind the module.
LID_IN_Z = max(CARRIER_BACK_Z + JOINTS + REAR_GAP,
               MOD_BACK_Z + MOD_PARTS_H + HOLDER_GAP + HOLDER[2] + 0.3)       # 32.25
LID_OUT_Z = LID_IN_Z + LID_T
HOLDER_Z0 = LID_IN_Z - 0.3 - HOLDER[2]                     # holder's module-side face
HOLDER_X0 = MOD_W / 2 - HOLDER[0] / 2                      # -8.13
HOLDER_X1 = MOD_W / 2 + HOLDER[0] / 2                      # 69.87
HOLDER_Y0 = CARRIER_H + 1.5                                # 65.5
HOLDER_Y1 = HOLDER_Y0 + HOLDER[1]
# Rectangular case, as wide as the holder needs; the module sits in the middle.
IN = (HOLDER_X0 - BAY_CLR, -CLR, HOLDER_X1 + BAY_CLR, MOD_H + CLR)
OUTER = (IN[0] - WALL, IN[1] - WALL, IN[2] + WALL, IN[3] + WALL)
OVERALL = OUTER
WINDOW = (LCD_AA[0] - WINDOW_MARGIN, LCD_AA[1] - WINDOW_MARGIN,
          LCD_AA[2] + WINDOW_MARGIN, LCD_AA[3] + WINDOW_MARGIN)
# Lid opening over the cell, so it can be swapped without opening the case.
CELL_WIN = (MOD_W / 2 - 36.0, HOLDER_Y0 + 0.75, MOD_W / 2 + 36.0, HOLDER_Y1 - 0.75)
SWITCH_Z = (FRONT_IN_Z + LID_IN_Z) / 2
SLOT = (OUTER[0] - 1.0, SWITCH_Y - SWITCH_SLOT[0] / 2, OUTER[0] + SWITCH_SLEEVE,
        SWITCH_Y + SWITCH_SLOT[0] / 2)
SIDE = ((IN[0], -0.9), (MOD_W + 0.9, IN[2]))              # free strips beside the module (x ranges)
# Holder screws: one at each end, from inside the holder (head flush in its floor)
# into the support blocks. Behind the module there is no room for a screw.
HOLDER_FLOOR = 1.5                                         # holder base thickness
HOLDER_SCREW_INSET = 4.0                                   # from each end of the holder
HOLDER_SCREWS = [(HOLDER_X0 + HOLDER_SCREW_INSET, (HOLDER_Y0 + HOLDER_Y1) / 2),
                 (HOLDER_X1 - HOLDER_SCREW_INSET, (HOLDER_Y0 + HOLDER_Y1) / 2)]

GROUP = "Pico Paint case"
log_lines = []


def log(*a):
    log_lines.append(" ".join(str(x) for x in a))


def cm(v):
    return v / 10.0


def W(x, y, z):
    """Device mm -> Fusion world point (cm). Front faces +Z, header edge towards +Y."""
    return adsk.core.Point3D.create(cm(x), cm(-y), cm(-z))


_planes = {}


class Part:
    """A group of bodies in the root component (Part Design documents allow one component)."""

    def __init__(self, root, name):
        self.comp = root
        self.name = name
        self.body = None
        self.bodies = []

    def plane(self, z):
        key = round(z, 4)
        if key not in _planes:
            pi = self.comp.constructionPlanes.createInput()
            pi.setByOffset(self.comp.xYConstructionPlane, adsk.core.ValueInput.createByReal(cm(-z)))
            pl = self.comp.constructionPlanes.add(pi)
            pl.isLightBulbOn = False
            _planes[key] = pl
        return _planes[key]

    def show(self, on):
        for b in self.bodies:
            b.isLightBulbOn = on

    def sketch(self, z):
        sk = self.comp.sketches.add(self.plane(z))
        sk.isComputeDeferred = True
        return sk

    @staticmethod
    def sk_box(sk, x0, y0, x1, y1, z):
        a = sk.modelToSketchSpace(W(x0, y0, z))
        b = sk.modelToSketchSpace(W(x1, y1, z))
        return min(a.x, b.x), min(a.y, b.y), max(a.x, b.x), max(a.y, b.y)

    def rect(self, sk, x0, y0, x1, y1, z, r=0.0):
        sx0, sy0, sx1, sy1 = self.sk_box(sk, x0, y0, x1, y1, z)
        P = adsk.core.Point3D.create
        if r <= 0:
            sk.sketchCurves.sketchLines.addTwoPointRectangle(P(sx0, sy0, 0), P(sx1, sy1, 0))
            return
        r = cm(r)
        arcs = sk.sketchCurves.sketchArcs
        lines = sk.sketchCurves.sketchLines
        corners = [((sx0 + r, sy0 + r), 180), ((sx1 - r, sy0 + r), 270),
                   ((sx1 - r, sy1 - r), 0), ((sx0 + r, sy1 - r), 90)]
        made = []
        for (cx, cy), a in corners:
            ang = math.radians(a)
            made.append(arcs.addByCenterStartSweep(P(cx, cy, 0), P(cx + r * math.cos(ang), cy + r * math.sin(ang), 0),
                                                   math.pi / 2))
        for i in range(4):
            lines.addByTwoPoints(made[i].endSketchPoint, made[(i + 1) % 4].startSketchPoint)

    def circle(self, sk, x, y, z, d):
        c = sk.modelToSketchSpace(W(x, y, z))
        sk.sketchCurves.sketchCircles.addByCenterRadius(c, cm(d / 2))

    def extrude(self, sk, dist, op, name=None):
        """Extrude every profile of the sketch towards the front (-z) by dist mm."""
        sk.isComputeDeferred = False
        profs = adsk.core.ObjectCollection.create()
        for p in sk.profiles:
            profs.add(p)
        ext = self.comp.features.extrudeFeatures
        ei = ext.createInput(profs, op)
        ei.setDistanceExtent(False, adsk.core.ValueInput.createByReal(cm(dist)))
        if self.body is not None and op != adsk.fusion.FeatureOperations.NewBodyFeatureOperation:
            ei.participantBodies = [self.body]
        f = ext.add(ei)
        sk.isVisible = False
        if op == adsk.fusion.FeatureOperations.NewBodyFeatureOperation:
            self.body = f.bodies.item(0)
            self.bodies.extend(f.bodies)
            if name:
                self.body.name = name
        return f

    # z_back > z_front: solid from z_front to z_back
    def box(self, x0, y0, x1, y1, z_front, z_back, op, r=0.0, name=None):
        sk = self.sketch(z_back)
        self.rect(sk, x0, y0, x1, y1, z_back, r)
        return self.extrude(sk, z_back - z_front, op, name)

    def cylinders(self, pts, d, z_front, z_back, op, name=None):
        sk = self.sketch(z_back)
        for x, y in pts:
            self.circle(sk, x, y, z_back, d)
        return self.extrude(sk, z_back - z_front, op, name)

    def side_holes(self, x, pts, d, depth):
        """Blind holes along x from the side face at x (cut symmetric, so the outside half is air)."""
        pi = self.comp.constructionPlanes.createInput()
        pi.setByOffset(self.comp.yZConstructionPlane, adsk.core.ValueInput.createByReal(cm(x)))
        pl = self.comp.constructionPlanes.add(pi)
        pl.isLightBulbOn = False
        sk = self.comp.sketches.add(pl)
        for y, z in pts:
            sk.sketchCurves.sketchCircles.addByCenterRadius(sk.modelToSketchSpace(W(x, y, z)), cm(d / 2))
        profs = adsk.core.ObjectCollection.create()
        for pr in sk.profiles:
            profs.add(pr)
        ext = self.comp.features.extrudeFeatures
        ei = ext.createInput(profs, adsk.fusion.FeatureOperations.CutFeatureOperation)
        ei.setSymmetricExtent(adsk.core.ValueInput.createByReal(cm(2 * depth)), True)
        ei.participantBodies = [self.body]
        ext.add(ei)
        sk.isVisible = False

    def face_at_z(self, z, x, y):
        """Planar face of this part's body containing the device point (x, y, z)."""
        p = W(x, y, z)
        found = self.comp.findBRepUsingPoint(p, adsk.fusion.BRepEntityTypes.BRepFaceEntityType, 0.001, False)
        for f in found:
            f = adsk.fusion.BRepFace.cast(f)
            if f and f.body == self.body and f.geometry.surfaceType == adsk.core.SurfaceTypes.PlaneSurfaceType:
                return f
        return None

    def countersunk_holes(self, pts, z_face, depth, into_back):
        """into_back: the hole runs from z_face towards +z (front part); else towards -z (lid)."""
        holes = self.comp.features.holeFeatures
        for x, y in pts:
            face = self.face_at_z(z_face, x, y)
            try:
                if face is None:
                    raise RuntimeError("no planar face found")
                hi = holes.createCountersinkInput(adsk.core.ValueInput.createByReal(cm(SCREW_D)),
                                                  adsk.core.ValueInput.createByReal(cm(CSK_D)),
                                                  adsk.core.ValueInput.createByString("90 deg"))
                hi.setPositionByPoint(face, W(x, y, z_face))
                hi.setDistanceExtent(adsk.core.ValueInput.createByReal(cm(depth)))
                hi.participantBodies = [self.body]
                holes.add(hi)
            except Exception as e:  # fall back to a plain hole
                log("WARN countersink at", (x, y), "failed:", e, "- plain hole instead")
                zf, zb = (z_face, z_face + depth) if into_back else (z_face - depth, z_face)
                self.cylinders([(x, y)], SCREW_D, zf, zb, adsk.fusion.FeatureOperations.CutFeatureOperation)

    def edges_where(self, pred):
        col = adsk.core.ObjectCollection.create()
        for e in self.body.edges:
            bb = e.boundingBox
            if pred(bb):
                col.add(e)
        return col

    def chamfer(self, edges, d, what):
        if edges.count == 0:
            log("WARN chamfer", what, ": no edges")
            return
        ch = self.comp.features.chamferFeatures
        try:
            ci = ch.createInput2()
            ci.chamferEdgeSets.addEqualDistanceChamferEdgeSet(edges, adsk.core.ValueInput.createByReal(cm(d)), True)
            ch.add(ci)
        except Exception:
            try:
                ci = ch.createInput(edges, True)
                ci.setToEqualDistance(adsk.core.ValueInput.createByReal(cm(d)))
                ch.add(ci)
            except Exception as e:
                log("WARN chamfer", what, "failed:", e)

    def fillet(self, edges, r, what):
        if edges.count == 0:
            log("WARN fillet", what, ": no edges")
            return
        fl = self.comp.features.filletFeatures
        try:
            fi = fl.createInput()
            try:
                fi.edgeSetInputs.addConstantRadiusEdgeSet(edges, adsk.core.ValueInput.createByReal(cm(r)), True)
            except Exception:
                fi.addConstantRadiusEdgeSet(edges, adsk.core.ValueInput.createByReal(cm(r)), True)
            fl.add(fi)
        except Exception as e:
            log("WARN fillet", what, "failed:", e)


NEW = adsk.fusion.FeatureOperations.NewBodyFeatureOperation
JOIN = adsk.fusion.FeatureOperations.JoinFeatureOperation
CUT = adsk.fusion.FeatureOperations.CutFeatureOperation


def near(a, b, tol=0.002):
    return abs(a - b) < tol


def on_face(z):
    zw = cm(-z)
    return lambda bb: near(bb.minPoint.z, zw) and near(bb.maxPoint.z, zw)


def inside(rect):
    x0, x1 = cm(rect[0]) - 0.01, cm(rect[2]) + 0.01
    y0, y1 = cm(-rect[3]) - 0.01, cm(-rect[1]) + 0.01
    return lambda bb: bb.minPoint.x > x0 and bb.maxPoint.x < x1 and bb.minPoint.y > y0 and bb.maxPoint.y < y1


def build_front(root):
    p = Part(root, "Front")
    p.box(*OUTER, FRONT_OUT_Z, LID_IN_Z, NEW, r=R_OUT, name="front")
    p.fillet(p.edges_where(on_face(FRONT_OUT_Z)), EDGE_FILLET, "front outer edge")
    p.box(*IN, FRONT_IN_Z, LID_IN_Z, CUT, r=1.0)
    # Bosses that hold the module PCB at its four holes, 0.3 mm off the glass.
    p.cylinders(MOD_HOLES, BOSS_D, FRONT_IN_Z, GLASS_T, JOIN)
    # Holder supports in the strips beside the module: blocks under the holder's
    # ends, with lips in front of and behind it.
    lip = 1.5
    for x0, x1 in SIDE:
        p.box(x0, HOLDER_Y0 - 0.3 - lip, x1, HOLDER_Y1 + 0.3 + lip, FRONT_IN_Z, HOLDER_Z0, JOIN)
        for y0, y1 in ((HOLDER_Y0 - 0.3 - lip, HOLDER_Y0 - 0.3), (HOLDER_Y1 + 0.3, HOLDER_Y1 + 0.3 + lip)):
            p.box(x0, y0, x1, y1, HOLDER_Z0, HOLDER_Z0 + 4.0, JOIN)
    # Pilot holes for the holder screws (blind: the front face stays closed).
    tip = HOLDER_Z0 + HOLDER_FLOOR - SCREW_L
    p.cylinders(HOLDER_SCREWS, PILOT_D, tip - 0.5, HOLDER_Z0, CUT)
    # Switch sleeve in the USB-side wall and the 6 x 12 slot through it.
    sw = 1.6
    p.box(OUTER[0] + 0.5, SWITCH_Y - SWITCH_SLOT[0] / 2 - sw, OUTER[0] + SWITCH_SLEEVE,
          SWITCH_Y + SWITCH_SLOT[0] / 2 + sw, FRONT_IN_Z, LID_IN_Z, JOIN)
    p.box(*SLOT, SWITCH_Z - SWITCH_SLOT[1] / 2, SWITCH_Z + SWITCH_SLOT[1] / 2, CUT)
    p.side_holes(OUTER[0], [(SWITCH_Y, SWITCH_Z - SWITCH_SCREW_PITCH / 2),
                            (SWITCH_Y, SWITCH_Z + SWITCH_SCREW_PITCH / 2)],
                 SWITCH_SCREW_D, SWITCH_SCREW_DEPTH)
    # Micro-USB in the left wall.
    p.box(OUTER[0] - 1, USB_Y - USB_CUT[0] / 2, 0.0, USB_Y + USB_CUT[0] / 2,
          USB_Z - USB_CUT[1] / 2, USB_Z + USB_CUT[1] / 2, CUT)
    # Window over the visible area.
    p.box(*WINDOW, FRONT_OUT_Z - 1.0, FRONT_IN_Z, CUT, r=1.0)
    f, w = on_face(FRONT_OUT_Z), inside(WINDOW)
    p.chamfer(p.edges_where(lambda bb: f(bb) and w(bb)), WINDOW_CHAMFER, "window")
    # Countersunk M3 screws from the front into the module standoffs.
    p.countersunk_holes(MOD_HOLES, FRONT_OUT_Z, FRONT_T + GLASS_T + FRONT_GAP + 0.3, True)
    return p


def build_lid(root):
    p = Part(root, "Lid")
    p.box(*OUTER, LID_IN_Z, LID_OUT_Z, NEW, r=R_OUT, name="lid")
    p.fillet(p.edges_where(on_face(LID_OUT_Z)), EDGE_FILLET, "lid outer edge")
    top, bottom = MOD_HOLES[:2], MOD_HOLES[2:]
    top_pad = LID_IN_Z - CARRIER_BACK_Z                     # lid screws through the carrier
    bottom_pad = LID_IN_Z - (MOD_BACK_Z + SPACER_L)
    holder_pad = LID_IN_Z - (HOLDER_Z0 + HOLDER[2])
    log("lid pads: top %.2f mm, bottom %.2f mm, holder %.2f mm" % (top_pad, bottom_pad, holder_pad))
    if top_pad > 0.05:
        p.cylinders(top, BOSS_D, LID_IN_Z - top_pad, LID_IN_Z, JOIN)
    if bottom_pad > 0.05:
        p.cylinders(bottom, BOSS_D, LID_IN_Z - bottom_pad, LID_IN_Z, JOIN)
    # Posts that back up the carrier at H3/H4, with pins into the holes.
    h34 = CARRIER_HOLES[2:]
    p.cylinders(h34, 5.0, CARRIER_BACK_Z, LID_IN_Z, JOIN)
    p.cylinders(h34, 2.8, CARRIER_BACK_Z - 1.5, CARRIER_BACK_Z, JOIN)
    # Pads that clamp the holder's ends onto the supports in the front part.
    if holder_pad > 0.05:
        for x0, x1 in ((HOLDER_X0 + 0.5, CELL_WIN[0] - 0.5), (CELL_WIN[2] + 0.5, HOLDER_X1 - 0.5)):
            p.box(x0, HOLDER_Y0 + 2, x1, HOLDER_Y1 - 2, LID_IN_Z - holder_pad, LID_IN_Z, JOIN)
    # Opening over the cell.
    p.box(*CELL_WIN, LID_IN_Z - 1.0, LID_OUT_Z + 1.0, CUT, r=2.0)
    f, w = on_face(LID_OUT_Z), inside(CELL_WIN)
    p.chamfer(p.edges_where(lambda bb: f(bb) and w(bb)), 0.6, "cell opening")
    p.countersunk_holes(MOD_HOLES, LID_OUT_Z, LID_T + max(top_pad, bottom_pad) + 0.5, False)
    return p


def build_spacers(root):
    """Four printed spacers in place: H1/H2 (module -> carrier) and the far holes (module -> lid)."""
    p = Part(root, "Spacers")
    bodies = []
    for i, pt in enumerate(MOD_HOLES):
        p.body = None
        p.cylinders([pt], SPACER_D, MOD_BACK_Z, MOD_BACK_Z + SPACER_L, NEW, name="spacer %d" % (i + 1))
        p.cylinders([pt], SPACER_PILOT_D, MOD_BACK_Z - 1.0, MOD_BACK_Z + SPACER_L + 1.0, CUT)
        bodies.append(p.body)
    p.bodies = bodies
    p.body = bodies[0]
    return p


def build_reference(root):
    p = Part(root, "Reference (not printed)")
    bodies = []

    def add(name, f):
        n = f.bodies.count
        for i in range(n):
            b = f.bodies.item(i)
            b.name = "ref - " + (name if n == 1 else "%s %d" % (name, i + 1))
            bodies.append(b)

    def box(name, x0, y0, x1, y1, zf, zb):
        p.body = None
        add(name, p.box(x0, y0, x1, y1, zf, zb, NEW))

    def cyl(name, pts, d, zf, zb):
        p.body = None
        add(name, p.cylinders(pts, d, zf, zb, NEW))

    box("module glass", *GLASS, 0.0, GLASS_T)
    box("module PCB", 0, 0, MOD_W, MOD_H, GLASS_T, MOD_BACK_Z)
    hx0, hx1 = HDR_X0 - 1.27, HDR_X0 + 13 * 2.54 + 1.27
    box("module header", hx0, HDR_Y - 1.25, hx1, HDR_Y + 1.25, MOD_BACK_Z, MOD_BACK_Z + HDR_PLASTIC)
    box("SD slot (approx.)", 40.8, 55.0, 59.6, 84.6, MOD_BACK_Z, MOD_BACK_Z + 1.9)
    box("J1 socket", hx0, HDR_Y - 1.25, hx1, HDR_Y + 1.25, CARRIER_TOP_Z - SOCKET_H, CARRIER_TOP_Z)
    box("J1 extension socket", hx0, HDR_Y - 1.25, hx1, HDR_Y + 1.25,
        CARRIER_TOP_Z - 2 * SOCKET_H, CARRIER_TOP_Z - SOCKET_H)
    box("carrier", 0, 0, MOD_W, CARRIER_H, CARRIER_TOP_Z, CARRIER_BACK_Z)
    p.body = bodies[-1]
    p.cylinders(CARRIER_HOLES, 3.2, CARRIER_TOP_Z, CARRIER_BACK_Z, CUT)
    box("Pico 2 W", PICO_X[0], USB_Y - 10.5, PICO_X[1], USB_Y + 10.5, PICO_FRONT_Z, PICO_BACK_Z)
    pin_x = [PICO_X[0] + (PICO_X[1] - PICO_X[0] - 19 * 2.54) / 2 + i * 2.54 for i in range(20)]
    for i, yr in enumerate(PICO_ROWS):
        box("Pico header plastic %d" % (i + 1), PICO_X[0], yr - 1.27, PICO_X[1], yr + 1.27,
            PICO_BACK_Z, PICO_BACK_Z + PICO_HDR)
        box("Pico socket %d (1x20 female)" % (i + 1), pin_x[0] - 1.27, yr - 1.27, pin_x[-1] + 1.27, yr + 1.27,
            CARRIER_TOP_Z - SOCKET_H, CARRIER_TOP_Z)
    # The Pico's pin tips (towards the display) and the sockets' trimmed legs
    # on the carrier's copper side.
    for name, zf, zb in (("Pico pin tips", PICO_FRONT_Z - PIN_TIP, PICO_FRONT_Z),
                         ("socket legs (trimmed)", CARRIER_BACK_Z, CARRIER_BACK_Z + JOINTS)):
        p.body = None
        sk = p.sketch(zb)
        for yr in PICO_ROWS:
            for x in pin_x:
                p.rect(sk, x - 0.32, yr - 0.32, x + 0.32, yr + 0.32, zb)
        f = p.extrude(sk, zb - zf, NEW)
        pins = [f.bodies.item(i) for i in range(f.bodies.count)]
        tools = adsk.core.ObjectCollection.create()
        for t in pins[1:]:
            tools.add(t)
        ci = root.features.combineFeatures.createInput(pins[0], tools)
        ci.operation = JOIN
        root.features.combineFeatures.add(ci)
        pins[0].name = "ref - " + name
        bodies.append(pins[0])
    box("micro-USB", PICO_X[0] - 1.3, USB_Y - 4.0, PICO_X[0] + 4.4, USB_Y + 4.0, PICO_FRONT_Z - 2.6, PICO_FRONT_Z)
    cyl("C1 (max 8 mm)", [(58.25, 17.0)], 6.3, CARRIER_TOP_Z - 8.0, CARRIER_TOP_Z)
    box("18650 holder", HOLDER_X0, HOLDER_Y0, HOLDER_X1, HOLDER_Y1, HOLDER_Z0, HOLDER_Z0 + HOLDER[2])
    sy, sz = SWITCH_SLOT[0] / 2 - 0.1, SWITCH_SLOT[1] / 2 - 0.1
    box("slide switch", OUTER[0], SWITCH_Y - sy, OUTER[0] + SWITCH_SLEEVE - 0.5, SWITCH_Y + sy,
        SWITCH_Z - sz, SWITCH_Z + sz)
    box("switch lever", OUTER[0] - 4.0, SWITCH_Y - 1.5, OUTER[0], SWITCH_Y + 1.5,
        SWITCH_Z - 3.5, SWITCH_Z + 0.5)
    for b in bodies:
        try:
            b.opacity = 0.45
        except Exception:
            pass
    p.bodies = bodies
    return p


def bbox_mm(b):
    bb = b.boundingBox
    return "%.2f x %.2f x %.2f mm" % ((bb.maxPoint.x - bb.minPoint.x) * 10, (bb.maxPoint.y - bb.minPoint.y) * 10,
                                       (bb.maxPoint.z - bb.minPoint.z) * 10)


def check_interference(design, bodies):
    col = adsk.core.ObjectCollection.create()
    for b in bodies:
        if True:
            col.add(b)
    try:
        ii = design.createInterferenceInput(col)
        ii.areCoincidentFacesIncluded = False
        res = design.analyzeInterference(ii)
        if res.count == 0:
            log("interference: none")
        for r in res:
            log("INTERFERENCE: %s <-> %s, %.3f mm3" % (r.entityOne.name, r.entityTwo.name,
                                                       r.interferenceBody.volume * 1000))
    except Exception as e:
        log("WARN interference check failed:", e)


def screenshot(app, name, eye, up=(0, 1, 0)):
    vp = app.activeViewport
    cam = vp.camera
    cam.isSmoothTransition = False
    cam.cameraType = adsk.core.CameraTypes.OrthographicCameraType
    c = W((OVERALL[0] + OVERALL[2]) / 2, (OVERALL[1] + OVERALL[3]) / 2, LID_IN_Z / 2)
    cam.target = c
    cam.eye = adsk.core.Point3D.create(c.x + eye[0], c.y + eye[1], c.z + eye[2])
    cam.upVector = adsk.core.Vector3D.create(*up)
    vp.camera = cam
    vp.fit()
    adsk.doEvents()
    vp.refresh()
    path = os.path.join(OUT, "preview", name)
    if not vp.saveAsImageFile(path, 1400, 1100):
        log("WARN screenshot failed:", name)


PLATE_GAP = 10.0            # between parts on the print plate


def _read_stl(path):
    """Binary STL -> list of triangles, each three (x, y, z) vertices in mm."""
    with open(path, "rb") as f:
        data = f.read()
    n = struct.unpack_from("<I", data, 80)[0]
    tris = []
    for i in range(n):
        v = struct.unpack_from("<12f", data, 84 + 50 * i)
        tris.append((v[3:6], v[6:9], v[9:12]))
    return tris


def write_plate():
    """stl/pico-paint-case-all.stl: every printed part, in its print orientation, on one plate.

    Built from the single-part STLs (Fusion world mm: the glass faces +z):
      front    flipped (180 deg about x) so the screen face is on the plate;
      lid      as it is: the outer side already faces down;
      spacers  as they are, standing up, in a row in front of the lid.
    """
    stl = os.path.join(OUT, "stl")
    front = [tuple((x, -y, -z) for x, y, z in t) for t in _read_stl(os.path.join(stl, "front.stl"))]
    lid = _read_stl(os.path.join(stl, "lid.stl"))
    spacer = _read_stl(os.path.join(stl, "spacer.stl"))

    def bounds(tris):
        pts = [p for t in tris for p in t]
        return [min(p[k] for p in pts) for k in range(3)], [max(p[k] for p in pts) for k in range(3)]

    def place(tris, x, y):
        """Move tris so their bounding box starts at (x, y, 0)."""
        lo, hi = bounds(tris)
        dx, dy, dz = x - lo[0], y - lo[1], -lo[2]
        return [tuple((p[0] + dx, p[1] + dy, p[2] + dz) for p in t) for t in tris], hi[0] - lo[0], hi[1] - lo[1]

    out = []
    placed, fw, fh = place(front, 0.0, 0.0)
    out += placed
    placed, lw, lh = place(lid, fw + PLATE_GAP, 0.0)
    out += placed
    sw = bounds(spacer)[1][0] - bounds(spacer)[0][0]
    for i in range(4):
        placed, _, _ = place(spacer, fw + PLATE_GAP + i * (sw + PLATE_GAP), lh + PLATE_GAP)
        out += placed

    path = os.path.join(stl, "pico-paint-case-all.stl")
    with open(path, "wb") as f:
        f.write(b"Pico Paint case: front, lid, 4 spacers".ljust(80, b" "))
        f.write(struct.pack("<I", len(out)))
        for a, b, c in out:
            u = [b[k] - a[k] for k in range(3)]
            v = [c[k] - a[k] for k in range(3)]
            nx, ny, nz = u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]
            ln = math.sqrt(nx * nx + ny * ny + nz * nz) or 1.0
            f.write(struct.pack("<12fH", nx / ln, ny / ln, nz / ln, *a, *b, *c, 0))
    lo, hi = bounds(out)
    log("print plate: %s, %.1f x %.1f mm" % (os.path.basename(path), hi[0] - lo[0], hi[1] - lo[1]))


def build(previews=True, exports=True):
    """Builds (or rebuilds) the case in the active design. Raises on failure; returns the log."""
    del log_lines[:]
    app = adsk.core.Application.get()
    design = adsk.fusion.Design.cast(app.activeProduct)
    if not design:
        raise RuntimeError("Open a Fusion design first.")
    root = design.rootComponent
    tl = design.timeline
    for i in range(tl.timelineGroups.count - 1, -1, -1):  # replace a previous build
        g = tl.timelineGroups.item(i)
        if g.name == GROUP:
            g.deleteMe(True)
    _planes.clear()
    first = tl.count
    os.makedirs(os.path.join(OUT, "preview"), exist_ok=True)
    os.makedirs(os.path.join(OUT, "stl"), exist_ok=True)

    log("outer size: %.2f x %.2f x %.2f mm" % (OUTER[2] - OUTER[0], OUTER[3] - OUTER[1], LID_OUT_Z - FRONT_OUT_Z))
    log("display connection: carrier %.1f mm off the module on printed spacers (measured; nominal stack %.2f mm)"
        % (CARRIER_GAP, CONN_STACK))
    log("lid joint at z = %.2f mm from the glass; USB centre y %.2f z %.2f" % (LID_IN_Z, USB_Y, USB_Z))
    log("Pico pin tips -> tallest module-back parts: %.2f mm"
        % ((PICO_FRONT_Z - PIN_TIP) - (MOD_BACK_Z + MOD_PARTS_H)))
    log("holder -> tallest module-back parts: %.2f mm" % (HOLDER_Z0 - (MOD_BACK_Z + MOD_PARTS_H)))
    grip = {
        "front -> module -> spacers": FRONT_T + FRONT_GAP + GLASS_T + PCB_T,
        "lid -> carrier -> spacers (header end)": LID_T + (LID_IN_Z - CARRIER_BACK_Z) + PCB_T,
        "lid -> spacers (far end)": LID_T + (LID_IN_Z - (MOD_BACK_Z + SPACER_L)),
        "holder -> support blocks": HOLDER_FLOOR,
    }
    for k, g in grip.items():
        log("M3 x %g at %s: %.2f mm clamped, %.2f mm of thread engaged" % (SCREW_L, k, g, SCREW_L - g))
    front_in = SCREW_L - grip["front -> module -> spacers"]
    lid_in = SCREW_L - min(grip["lid -> carrier -> spacers (header end)"], grip["lid -> spacers (far end)"])
    log("spacer %.1f mm: screw tips %.2f mm apart inside it" % (SPACER_L, SPACER_L - front_in - lid_in))
    tip =HOLDER_Z0 + HOLDER_FLOOR - SCREW_L
    log("holder screw tip %.2f mm behind the front plate's inner face" % (tip - FRONT_IN_Z))
    try:
        front = build_front(root)
        lid = build_lid(root)
        spacers = build_spacers(root)
        ref = build_reference(root)
    finally:  # group even a failed build, so the next run removes it
        if tl.count - first > 1:
            tl.timelineGroups.add(first, tl.count - 1).name = GROUP
    for p in (front, lid, spacers):
        b = p.body
        log("%s: %s, volume %.1f cm3, solid=%s" % (p.name, bbox_mm(b), b.volume, b.isSolid))
    check_interference(design, front.bodies + lid.bodies + spacers.bodies + ref.bodies)

    if exports:
        em = design.exportManager
        for p, fn in ((front, "front.stl"), (lid, "lid.stl"), (spacers, "spacer.stl")):
            try:
                o = em.createSTLExportOptions(p.body, os.path.join(OUT, "stl", fn))
                o.meshRefinement = adsk.fusion.MeshRefinementSettings.MeshRefinementHigh
                em.execute(o)
            except Exception as e:
                log("WARN STL export failed:", fn, e)
        try:
            write_plate()
        except Exception as e:
            log("WARN print plate failed:", e)
        try:
            em.execute(em.createFusionArchiveExportOptions(os.path.join(OUT, "pico-paint-case.f3d")))
        except Exception as e:
            log("WARN f3d export failed:", e)

    if previews:
        screenshot(app, "1_front.png", (25, 15, 40))
        screenshot(app, "2_back.png", (25, 15, -40))
        lid.show(False)
        screenshot(app, "3_back_no_lid.png", (-20, 10, -40))
        ref.show(False)
        spacers.show(False)
        screenshot(app, "4_front_part_inside.png", (-15, 10, -40))
        screenshot(app, "5_usb_side.png", (-40, 8, -10))
        front.show(False)
        lid.show(True)
        screenshot(app, "6_lid_inside.png", (15, 10, 40))
        front.show(True)
        ref.show(True)
        spacers.show(True)
        screenshot(app, "7_switch_side.png", (-40, -12, -12), up=(0, 0, -1))
        screenshot(app, "1_front.png", (25, 15, 40))
    with open(os.path.join(OUT, "preview", "build_log.txt"), "w", encoding="utf-8") as f:
        f.write("\n".join(log_lines) + "\n")
    return list(log_lines)


def run(context):
    ui = adsk.core.Application.get().userInterface
    try:
        lines = build()
        ui.messageBox("Pico Paint case built.\n\n" + "\n".join(lines[-12:]), "Pico Paint case")
    except Exception:
        ui.messageBox("Pico Paint case failed:\n\n" + traceback.format_exc(), "Pico Paint case")
