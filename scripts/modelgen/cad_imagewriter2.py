"""Apple ImageWriter II (A9M0320, 1985, Snow White) as a solid model. X right,
Y back, Z up, millimeters; the front of the case at y = 0, centered in X,
resting on z = 0.

Sources are listed in specs/015-printer-support/reference/README.md.

The exterior follows the owner's original Tinkercad model of the printer,
with fillets, materials, and detail added. Its dimensions are round inches:

  - The case is one slab 17 x 12 x 2.5 in, tilted 10 degrees so it rises
    toward the rear. Its front bottom edge rests on the desk; its rear is in
    the air, on the legs.
  - A block 5 in deep and 0.5 in thick under the slab's middle.
  - Two legs, 2 x 2.5 in, square to the slab, at its sides 8.5 in back from
    the front. Each straddles the slab's side, half outside it.
  - The platen housing: a 2.6 in cylinder across the machine, its axis on the
    slab's top over the legs, 19 in long, so its ends extend past the
    slab's sides. White end caps over the legs, a collar inside each, and the
    smoked cover between the collars.
  - A raised frame 0.5 in high on the slab's top in front of the housing,
    16 in wide and 5 in deep, open over the carriage well. The smoked cover
    fills the opening flush with the frame's top and continues up over the
    platen. The paper exits through a slot between the cover and the rear
    housing.
  - Grooves front to back on the slab's top behind the housing.
  - The control panel on the slab's top at the right front: five keys in a
    column, from the back on/off, select, print quality, line feed, form
    feed, and the lamps at their left: error (red) and power (green) by
    on/off, select (green) by select, and two print quality lamps.

Published (owner's manual, specifications page; Apple support spec SP444):
17.0 x 12.0 x 5.0 in, 431.8 x 304.8 x 127.0 mm, width by depth by height.

ESTIMATED, not established: every radius, the platen's size and position in
the housing, the knob, the lamp and key sizes, the feet, and the well. The
key legends are left out. The print head and ribbon are not modeled; the
renderer draws the moving head.

The renderer identifies parts by these material prefixes: case*, cover,
platen, platen_knob, carriage_rail, paper_bail, tractor*, button_*, lamp_*,
foot*, legend*, and the markers front_anchor, brand_anchor, paper_anchor,
and head_anchor.
"""

import math
import os

import cadquery as cq
from cadkit import KD, Model
from cad_badge import badge
from cad_iec import c14, c14_cut

# ---------------------------------------------------------------- dimensions
#
# The case parts are built in the slab's frame: y from the slab's front face
# back, z from its underside up. tilt() places them in the model.

INCH        = 25.4
TILT_DEG    = 10.0
SIN, COS    = math.sin(math.radians(TILT_DEG)), math.cos(math.radians(TILT_DEG))

HALF_W      = 8.5 * INCH                   # the slab, 17 in wide
SLAB_D      = 12.0 * INCH
SLAB_T      = 2.5 * INCH
OY          = SLAB_T * SIN                 # puts the slab's front top edge at y = 0

BASE_Y0     = 3.75 * INCH                  # the block under the slab
BASE_Y1     = 8.0 * INCH
BASE_T      = 0.5 * INCH

CYL_Y       = 8.5 * INCH                   # the housing's axis, on the slab's top
CYL_Z       = SLAB_T
CYL_R       = 1.3 * INCH
COLLAR_R    = 1.25 * INCH
COVER_HW    = 7.1875 * INCH                # the smoked cover between the collars
COLLAR_HW   = 8.5625 * INCH
END_HW      = 9.5 * INCH                   # the end caps' outer faces
COVER_T     = 1.5
REAR_T      = 3.0

LEG_X0      = 7.5 * INCH                   # each leg's inner face
LEG_Y0      = CYL_Y - COLLAR_R
LEG_Y1      = CYL_Y + COLLAR_R

FRAME_HW    = 8.0 * INCH                   # the raised frame
FRAME_Y0    = 3.0 * INCH
FRAME_T     = 0.5 * INCH
FRAME_TOP   = SLAB_T + FRAME_T
HOLE_HW     = 7.25 * INCH                  # its opening
HOLE_Y0     = 4.16 * INCH

WELL_Y1     = CYL_Y + COLLAR_R - 1.5       # the well under the opening and the housing
WELL_Z0     = 6.0
LID_Z0      = FRAME_TOP - 2.0              # the cover's flat front, flush with the frame

GROOVE_Y0, GROOVE_Y1 = LEG_Y1 + 2.0, SLAB_D - 5.0
GROOVE_W, GROOVE_DEPTH, GROOVE_PITCH = 1.8, 1.7, 12.1

FOOT_H      = 1.5
CORNER_ANG  = 0.14

CASE        = (0.835, 0.815, 0.760)        # platinum, as cad_hd20sc.py
COLLAR      = (0.720, 0.705, 0.660)
SMOKE       = (0.520, 0.510, 0.540)
RUBBER      = (0.070, 0.070, 0.075)
METAL       = (0.620, 0.620, 0.640)
CLEAR       = (0.700, 0.720, 0.730)
WELL        = (0.080, 0.080, 0.085)
DARK        = (0.060, 0.060, 0.060)
INK         = (0.300, 0.300, 0.310)
KEY         = (0.800, 0.785, 0.735)
FOOT        = (0.180, 0.180, 0.190)
LAMP_GREEN  = KD["monitor_lamp"]
LAMP_RED    = KD["drive_lamp"]
PAPER_KD    = (0.980, 0.640, 0.010)
HEAD_KD     = (0.010, 0.640, 0.980)

PAPER_W     = 9.5 * INCH
PRINT_W     = 8.0 * INCH

m = Model()


def box(x0, y0, z0, x1, y1, z1):
    return cq.Workplane("XY").box(x1 - x0, y1 - y0, z1 - z0, centered=False).translate((x0, y0, z0))


def xcyl(r, xa, xb, y, z):
    return cq.Workplane("YZ").circle(r).extrude(xb - xa).translate((xa, y, z))


def tilt(solid):
    # From the slab's frame to the model's.
    return solid.rotate((0, 0, 0), (1, 0, 0), TILT_DEG).translate((0, OY, 0))


def to_model(y, z):
    return OY + y * COS - z * SIN, y * SIN + z * COS


def to_slab(y, z):
    y -= OY
    return y * COS + z * SIN, -y * SIN + z * COS


def sector(a0, a1, xa, xb, radius=CYL_R * 2):
    # The pie between angles a0 and a1 about the housing's axis, in degrees
    # from straight up toward the rear.
    steps = max(2, int(abs(a1 - a0) / 30.0) + 1)
    pts   = [(CYL_Y, CYL_Z)]
    for i in range(steps + 1):
        a = math.radians(a0 + (a1 - a0) * i / steps)
        pts.append((CYL_Y + radius * math.sin(a), CYL_Z + radius * math.cos(a)))
    return cq.Workplane("YZ").polyline(pts).close().extrude(xb - xa).translate((xa, 0, 0))


def shell(r_out, thick, xa, xb):
    return xcyl(r_out, xa, xb, CYL_Y, CYL_Z).cut(xcyl(r_out - thick, xa - 1, xb + 1, CYL_Y, CYL_Z))


# ------------------------------------------------------------ the mechanism
#
# The platen and everything the renderer places against it are in the
# model's frame: the head and the sheet are drawn square to the desk. The
# platen sits low in the housing, so the head's top clears the cover's flat
# front.

PLATEN_R    = 20.0
PLATEN_Y    = 208.0
PLATEN_Z    = 80.0
PX0, PX1    = -COVER_HW + 10.0, COVER_HW - 10.0
PCX         = 0.0

m.add("platen", xcyl(PLATEN_R, PX0, PX1, PLATEN_Y, PLATEN_Z), RUBBER, angular=0.15)
m.add("platen_shaft", xcyl(4.0, -LEG_X0, LEG_X0, PLATEN_Y, PLATEN_Z), METAL)

# The head travels in front of the platen along the print line, so nothing
# sits within 30 mm in front of the platen's face and 25 mm above or below.
CLEAR_Y0 = PLATEN_Y - PLATEN_R - 30.0
CLEAR_Z0 = PLATEN_Z - 25.0
m.add("carriage_rail", xcyl(4.0, -HOLE_HW, HOLE_HW, CLEAR_Y0 - 6.0, CLEAR_Z0 - 8.0), METAL)
m.add("carriage_rail_rear", xcyl(3.5, -HOLE_HW, HOLE_HW, PLATEN_Y - 6.0, CLEAR_Z0 - 8.0), METAL)

# The ribbon cartridge, parked at the left on the well's floor, its guide
# arms reaching back toward the platen under the head's path.
RIB_X0, RIB_X1 = -HOLE_HW + 6.0, -HOLE_HW + 126.0
RIB_Z0         = 32.0
m.add("ribbon_cartridge", box(RIB_X0, 112.0, RIB_Z0, RIB_X1, CLEAR_Y0 - 14.0, RIB_Z0 + 12.0)
      .edges("|Z").fillet(4.0), DARK)
for k, ax in enumerate((RIB_X0 + 30.0, RIB_X1 - 38.0)):
    m.add(f"ribbon_arm{k}", box(ax, CLEAR_Y0 - 15.0, RIB_Z0 + 4.0, ax + 8.0, 175.0, RIB_Z0 + 10.0)
          .edges("|Y").fillet(1.5), DARK)

# The paper bail: a clear bar over the platen's front with rollers on it.
BAIL_Y, BAIL_Z = PLATEN_Y - PLATEN_R * 0.5, PLATEN_Z + PLATEN_R + 2.0
m.add("paper_bail", xcyl(2.5, PX0 + 6.0, PX1 - 6.0, BAIL_Y, BAIL_Z), CLEAR)
for k in range(6):
    bx = PX0 + 30.0 + k * (PX1 - PX0 - 60.0) / 5
    m.add(f"paper_bail_roller{k}", xcyl(4.5, bx - 8.0, bx + 8.0, BAIL_Y, BAIL_Z), CLEAR)

# The pin-feed tractors at the ends of 9.5 in paper, behind the platen.
for k, tx in enumerate((PCX - PAPER_W * 0.5 - 12.0, PCX + PAPER_W * 0.5 - 12.0)):
    m.add(f"tractor{k}", box(tx, PLATEN_Y + 14.0, PLATEN_Z - 14.0, tx + 24.0, PLATEN_Y + 28.0, PLATEN_Z + 6.0)
          .edges("|X").fillet(3.0), DARK)


# The sheet's path, as Printer3DScene::SetModel lays it: up the platen's
# front, round its top, back, then up leaning 15 degrees back. Sampled to
# place the paper slot and to check the sheet clears the cover.
def paper_path():
    r, pts = PLATEN_R + 0.5, []
    y, z, lean = PLATEN_Y - r, PLATEN_Z, 0.0
    pieces = [(1.0 / r, r * math.radians(75.0)), (0.0, 18.0),
              (-1.0 / 22.0, 22.0 * math.radians(60.0)), (0.0, 150.0)]
    for k, length in pieces:
        for i in range(60):
            ds = length / 60
            if k == 0.0:
                y, z = y + ds * math.sin(lean), z + ds * math.cos(lean)
            else:
                nl = lean + k * ds
                y, z = y + (math.cos(lean) - math.cos(nl)) / k, z + (math.sin(nl) - math.sin(lean)) / k
                lean = nl
            pts.append((y, z))
    return pts


def slot_angle():
    # Where the sheet crosses the housing's shell, in degrees from the top.
    for y, z in paper_path():
        sy, sz = to_slab(y, z)
        if sz > CYL_Z and math.hypot(sy - CYL_Y, sz - CYL_Z) >= CYL_R - COVER_T * 0.5:
            return math.degrees(math.atan2(sy - CYL_Y, sz - CYL_Z))
    raise ValueError("no point of the sheet is outside the housing")


SLOT_A       = slot_angle()
COVER_A1     = SLOT_A - 9.0                # the cover's rear edge
REAR_A0      = SLOT_A + 9.0                # the rear housing's top edge

# ------------------------------------------------------------- the case slab

slab = box(-HALF_W, 0, 0, HALF_W, SLAB_D, SLAB_T).edges().fillet(3.0)

# The carriage well, under the frame's opening and the housing.
well = box(-HOLE_HW, HOLE_Y0, WELL_Z0, HOLE_HW, WELL_Y1, SLAB_T + 20.0).edges("|Z").fillet(3.0)
slab = slab.cut(well)

# The grooves on the top behind the housing.
gx = -HOLE_HW
while gx <= HOLE_HW + 0.01:
    slab = slab.cut(box(gx - GROOVE_W * 0.5, GROOVE_Y0, SLAB_T - GROOVE_DEPTH,
                        gx + GROOVE_W * 0.5, GROOVE_Y1, SLAB_T + 1.0))
    gx += GROOVE_PITCH

base = box(-HALF_W, BASE_Y0, -BASE_T, HALF_W, BASE_Y1, 0.5).edges("|Y").fillet(2.0)

# The raised frame: open at the back, where the housing covers it.
frame = (box(-FRAME_HW, FRAME_Y0, SLAB_T - 0.5, FRAME_HW, CYL_Y, FRAME_TOP)
         .edges("|Z").fillet(4.0).edges(">Z").fillet(2.0)
         .cut(box(-HOLE_HW, HOLE_Y0, 0, HOLE_HW, SLAB_D, FRAME_TOP + 1.0)))

# Its dark floor and walls.
m.add("well_floor", tilt(box(-HOLE_HW, HOLE_Y0, WELL_Z0 - 0.5, HOLE_HW, WELL_Y1, WELL_Z0)), WELL)
m.add("well_front", tilt(box(-HOLE_HW, HOLE_Y0, WELL_Z0, HOLE_HW, HOLE_Y0 + 0.6, LID_Z0)), WELL)
m.add("well_rear", tilt(box(-HOLE_HW, WELL_Y1 - 0.6, WELL_Z0, HOLE_HW, WELL_Y1, SLAB_T)), WELL)
for k, (xa, xb) in enumerate(((-HOLE_HW, -HOLE_HW + 0.6), (HOLE_HW - 0.6, HOLE_HW))):
    m.add(f"well_side{k}", tilt(box(xa, HOLE_Y0, WELL_Z0, xb, WELL_Y1, SLAB_T)), WELL)

# ----------------------------------------------------- legs and the housing


def leg(sign):
    # The leg, square to the slab, down past the desk; tilt() and a cut at
    # the desk cut its foot on a slant. The end cap is on top of it.
    xa, xb = (LEG_X0, END_HW) if sign > 0 else (-END_HW, -LEG_X0)
    post   = box(xa, LEG_Y0, -70.0, xb, LEG_Y1, CYL_Z).edges("|Z").fillet(3.0)
    ca, cb = (COLLAR_HW, END_HW) if sign > 0 else (-END_HW, -COLLAR_HW)
    cap    = xcyl(CYL_R, ca, cb, CYL_Y, CYL_Z)
    cap    = cap.faces(">X" if sign > 0 else "<X").edges().fillet(4.0)
    solid  = tilt(post.union(cap))
    return solid.intersect(box(-400, -100, 0, 400, 500, 300))


end_l = leg(-1)
end_r = leg(+1)

collars = [tilt(xcyl(COLLAR_R, xa, xb, CYL_Y, CYL_Z))
           for xa, xb in ((-COLLAR_HW, -COVER_HW), (COVER_HW, COLLAR_HW))]

# The smoked cover: a flat pane in the frame's opening, flush with its top,
# running into the housing's shell up over the platen to the paper slot.
pane_y1 = CYL_Y - math.sqrt(CYL_R ** 2 - (LID_Z0 - CYL_Z) ** 2) + 1.0
cover   = (shell(CYL_R, COVER_T, -COVER_HW, COVER_HW)
           .intersect(sector(-150.0, COVER_A1, -COVER_HW - 1, COVER_HW + 1))
           .cut(box(-COVER_HW - 1, 0, 0, COVER_HW + 1, SLAB_D, LID_Z0))
           .union(box(-HOLE_HW, HOLE_Y0, LID_Z0, HOLE_HW, pane_y1, FRAME_TOP)))
cover   = tilt(cover)

# The rear housing: the shell from behind the paper slot down to the slab.
rear = tilt(shell(CYL_R, REAR_T, -COVER_HW, COVER_HW)
            .intersect(sector(REAR_A0, 90.0, -COVER_HW - 1, COVER_HW + 1)))

# ----------------------------------------------------------- the platen knob
#
# On the housing's axis, outside the right end cap.

KNOB_OUT = 24.0
knob = tilt(xcyl(CYL_R - 2.0, END_HW - 1.0, END_HW + 5.0, CYL_Y, CYL_Z)
            .union(xcyl(CYL_R - 4.0, END_HW + 5.0, END_HW + KNOB_OUT, CYL_Y, CYL_Z)
                   .faces(">X").edges().fillet(5.0)))

# -------------------------------------------------------- the control panel
#
# Low flat keys on the slab's top at the right front, from the back on/off,
# select, print quality, line feed, form feed; the lamps at their left.

KEY_X0, KEY_X1 = 7.375 * INCH, 8.375 * INCH
KEY_D, KEY_H   = 3.2, 2.0
KEY_PITCH      = 12.375
KEY_Y_BACK     = 62.2
KEYS = ["power", "select", "quality", "linefeed", "formfeed"]
LAMP_X0, LAMP_W = 6.22 * INCH, 0.5 * INCH
LAMP_D, LAMP_H  = 3.2, 0.8
LAMPS = {"power":   [("lamp_error", LAMP_RED), ("lamp_power", LAMP_GREEN)],
         "select":  [("lamp_select", LAMP_GREEN)],
         "quality": [("lamp_quality_0", LAMP_GREEN), ("lamp_quality_1", LAMP_GREEN)]}
lamp_centers = {}

for i, k in enumerate(KEYS):
    y = KEY_Y_BACK - i * KEY_PITCH
    m.add(f"button_{k}", tilt(box(KEY_X0, y - KEY_D * 0.5, SLAB_T - 0.5, KEY_X1, y + KEY_D * 0.5, SLAB_T + KEY_H)
                              .edges("|Z").fillet(0.8)), KEY)
    lamps = LAMPS.get(k, [])
    w     = 2 * LAMP_W if len(lamps) == 1 else LAMP_W
    for j, (name, kd) in enumerate(lamps):
        lx = LAMP_X0 + j * LAMP_W
        m.add(name, tilt(box(lx + 0.4, y - LAMP_D * 0.5, SLAB_T - 0.5, lx + w - 0.4, y + LAMP_D * 0.5,
                             SLAB_T + LAMP_H)), kd)
        cy, cz = to_model(y, SLAB_T + LAMP_H * 0.5)
        lamp_centers[name] = (lx + w * 0.5, cy, cz)

# ----------------------------------------------------- the badge and legend
#
# At the left of the front face.

BADGE_H, BADGE_X0, BADGE_Z0 = 10.0, -HALF_W + 18.0, 34.0
badge(m, BADGE_X0, BADGE_Z0, BADGE_H, place=tilt)

legend = cq.Workplane("XZ").text("ImageWriter II", 7.5, 0.3, font="Times New Roman",
                                 halign="left", valign="bottom").val()
m.add("legend_name", tilt(legend.translate(cq.Vector(BADGE_X0 + 16.0, 0.2, BADGE_Z0 + 1.0))), INK)

# ------------------------------------------------------------------ the back
#
# The power inlet on the rear of the right leg, under the slab; the serial
# socket on the left leg.

IEC_X, IEC_Z = (LEG_X0 + END_HW) * 0.5, -22.0
end_r = end_r.cut(tilt(c14_cut(proud=0.5).translate((IEC_X, LEG_Y1, IEC_Z))))
c14(m, "iec", lambda solid: tilt(solid.translate((IEC_X, LEG_Y1, IEC_Z))), proud=0.5)
m.add("din8", tilt(cq.Workplane("XZ").circle(5.0).extrude(-1.0).translate((-IEC_X, LEG_Y1 - 0.5, IEC_Z))), DARK)

# ------------------------------------------------------------ the case parts

m.add("case_body",        tilt(slab),  CASE, angular=CORNER_ANG)
m.add("case_base",        tilt(base),  CASE, angular=CORNER_ANG)
m.add("case_frame",       tilt(frame), CASE, angular=CORNER_ANG)
m.add("case_end_left",    end_l,       CASE, angular=CORNER_ANG)
m.add("case_end_right",   end_r,       CASE, angular=CORNER_ANG)
m.add("case_collar_left", collars[0],  COLLAR, angular=CORNER_ANG)
m.add("case_collar_right", collars[1], COLLAR, angular=CORNER_ANG)
m.add("case_rear",        rear,        CASE, angular=0.06)
m.add("platen_knob",      knob,        CASE, angular=0.15)
m.add("cover", cover, SMOKE, tolerance=0.02, angular=0.06)

# ------------------------------------------------------------------- markers

m.add("front_anchor", tilt(box(-0.5, 1.5, SLAB_T * 0.5, 0.5, 2.5, SLAB_T * 0.5 + 1.0)), KD["front_anchor"])
m.add("brand_anchor", tilt(box(BADGE_X0 + 4.0, 1.5, BADGE_Z0 + 4.0, BADGE_X0 + 5.0, 2.5, BADGE_Z0 + 5.0)),
      KD["brand_anchor"])

# The sheet comes up the platen's front, where the head strikes, and leaves
# it going up at the front tangent.
PAPER_Y = PLATEN_Y - PLATEN_R
m.add("paper_anchor", box(PCX - PAPER_W * 0.5, PAPER_Y - 0.25, PLATEN_Z - 0.25,
                          PCX + PAPER_W * 0.5, PAPER_Y + 0.25, PLATEN_Z + 0.25), PAPER_KD)
m.add("head_anchor",  box(PCX - PRINT_W * 0.5, PAPER_Y - 0.5, PLATEN_Z - 0.2,
                          PCX + PRINT_W * 0.5, PAPER_Y - 0.1, PLATEN_Z + 0.2), HEAD_KD)

# --------------------------------------------------------------------- feet
#
# Two under the slab's front, two under each leg.

for k, sx in enumerate((-1, 1)):
    fx = sx * (HALF_W - 40.0)
    foot = tilt(box(fx - 15.0, 8.0, -10.0, fx + 15.0, 30.0, 0.5)).intersect(box(-400, -100, -FOOT_H, 400, 500, 50))
    m.add(f"foot{k}", foot, FOOT)
for k, sx in enumerate((-1, 1)):
    fx = sx * (LEG_X0 + END_HW) * 0.5
    m.add(f"foot{k + 2}", box(fx - 18.0, 205.0, -FOOT_H, fx + 18.0, 255.0, 0.5).edges("|Z").fillet(3.0), FOOT)

# Everything was built on the desk; lift it so the feet rest on z = 0.
for part in m.parts:
    part.solid = part.solid.translate((0, 0, FOOT_H))


def check_clearance():
    # The sheet stays inside the cover and clear of its flat front, and the
    # head's box, as Printer3DScene::BuildHead draws it, stays under the
    # cover.
    bad = []
    for y, z in paper_path():
        sy, sz = to_slab(y, z)
        r      = math.hypot(sy - CYL_Y, sz - CYL_Z)
        a      = math.degrees(math.atan2(sy - CYL_Y, sz - CYL_Z))
        if HOLE_Y0 < sy < pane_y1 and sz > LID_Z0 - 2.0:
            bad.append(("sheet crosses the cover's pane", y, z))
        if CYL_R - COVER_T - 1.0 < r < CYL_R + 1.0 and sz > LID_Z0 and not (COVER_A1 < a < REAR_A0):
            bad.append(("sheet crosses the shell", y, z))
    py = PLATEN_Y - PLATEN_R
    for hy, hz in ((py - 27.0, PLATEN_Z + 16.0), (py - 25.0, PLATEN_Z + 18.5), (py - 9.0, PLATEN_Z + 18.5),
                   (py - 5.0, PLATEN_Z + 16.0), (py - 40.0, PLATEN_Z - 24.0)):
        sy, sz = to_slab(hy, hz)
        if sz > LID_Z0 - 1.0 and sy < pane_y1:
            bad.append(("head crosses the cover's pane", hy, hz))
    return bad


def check():
    bad = []
    for p in m.parts:
        occ = p.solid.val() if hasattr(p.solid, "val") else p.solid
        verts, faces = occ.tessellate(p.tolerance, p.angular)
        vol = 0.0
        for a, b, c in faces:
            vol += verts[a].dot(verts[b].cross(verts[c])) / 6.0
        true = occ.Volume()
        if abs(vol - true) > max(0.02 * abs(true), 1.0):
            bad.append((p.name, true, vol))
    return bad


if __name__ == "__main__":
    out = os.path.dirname(os.path.abspath(__file__))
    nv, nt = m.emit(os.path.join(out, "ImageWriterII.mesh"),
                    os.path.join(out, "ImageWriterII.mtl"), "ImageWriterII.mtl")
    print(f"ImageWriterII (CAD): {nv} verts, {nt} tris")
    for name, true, vol in check():
        print(f"  VOLUME MISMATCH {name}: solid {true:.1f}, mesh {vol:.1f}")
    for what, y, z in check_clearance():
        print(f"  CLEARANCE {what} at y {y:.1f}, z {z:.1f}")
    print("slot angle", round(SLOT_A, 1), "cover to", round(COVER_A1, 1), "rear from", round(REAR_A0, 1))
    print("lamps", {k: tuple(round(c, 1) for c in v) for k, v in lamp_centers.items()})
    print("platen axis y,z", PLATEN_Y, PLATEN_Z + FOOT_H, "r", PLATEN_R, "x", PX0, PX1)
    print("housing axis y,z", tuple(round(c, 1) for c in to_model(CYL_Y, CYL_Z)))
