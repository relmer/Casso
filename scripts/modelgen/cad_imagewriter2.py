"""Apple ImageWriter II (A9M0320, 1985, Snow White) as a solid model. X right,
Y back, Z up, millimeters; front face at y = 0, centered in X, resting on
z = 0.

Sources are listed in specs/015-printer-support/reference/README.md.

Published (owner's manual, specifications page; Apple support spec SP444):
17.0 x 12.0 x 5.0 in, 431.8 x 304.8 x 127.0 mm, width by depth by height.
The overall width here includes the platen knob, and the height is to the
top of the platen housing.

Read off the photographs (Wikimedia Commons, popcorn.cx front, rear and
cover-off views), as fractions of the case; all ESTIMATED, not taped:

  - The front body is a tray about 0.45 of the height tall and about 0.6 of
    the depth deep, with a seam across the front face. A flat lid slopes down
    toward the front over it, its front edge proud of the face.
  - Two legs at the ends rise behind the body to the platen housing: a
    cylinder across the whole width, white end caps over the legs, and a
    clear window between them over the platen. The platen knob, with
    a stepped collar, is outside the right leg.
  - Behind the cylinder, the tractor housing spans between the legs, its top
    grooved front to back, about thirty grooves. Under it, between the legs,
    is the paper entry gap.
  - The rear of the right leg has the power inlet, and the rear of the left
    leg has the round serial socket.
  - The control panel sits on the body's top right of the lid: low flat keys
    in a column, from the back on/off, select, print quality, line feed, form
    feed. The lamps sit at the keys' left: error (red) and power (green) by
    on/off, select (green) by select, and two print quality lamps.
  - The rainbow Apple and "ImageWriter II" sit at the left of the front face,
    above the seam. Casso does not use Apple's logo, so the badge is the Casso
    cassowary from CassoBranding.cpp.

ESTIMATED, not established: every radius, the platen and housing diameters,
the knob's collar, the lamp sizes, the feet, and the depth of each block.
The key legends are left out. The print head and ribbon are not modeled; the
renderer draws the moving head.

The renderer identifies parts by these material prefixes: case*, cover,
platen, platen_knob, carriage_rail, paper_bail, tractor*, button_*, lamp_*,
foot*, legend*, and the markers front_anchor, brand_anchor, paper_anchor,
and head_anchor.
"""

import os

import cadquery as cq
from cadkit import KD, Model
from cad_badge import badge
from cad_iec import c14, c14_cut

# ---------------------------------------------------------------- dimensions

INCH        = 25.4
W, D, H     = 17.0 * INCH, 12.0 * INCH, 5.0 * INCH

KNOB_OUT    = 30.0                         # knob past the right leg
X0          = -(W - KNOB_OUT) * 0.5        # the body is centered on x = 0,
X1          = -X0                          # and the knob extends past it
FOOT_H      = 1.5
LEG_W       = 42.0

BODY_D      = 178.0                        # the front tray
BODY_H      = 58.0
SEAM_Z      = 22.0                         # the seam across the front face
LID_FRONT_Z = 70.0                         # the lid's top at its front edge
LID_BACK_Z  = 80.0                         # and at the housing
LID_T       = 9.0
PANEL_W     = 50.0                         # the key strip right of the lid

HOUSING_R   = 34.0                         # the platen housing cylinder
HOUSING_Y   = 205.0
HOUSING_Z   = H - FOOT_H - HOUSING_R

PLATEN_R    = 20.0
PLATEN_Y    = HOUSING_Y - 4.0
PLATEN_Z    = HOUSING_Z - 4.0

REAR_Y0     = HOUSING_Y + 6.0
REAR_Z0     = 40.0                         # the paper entry gap under it
REAR_TOP    = 100.0

EDGE_R      = 3.0
CORNER_ANG  = 0.14

CASE        = (0.835, 0.815, 0.760)        # platinum, as cad_hd20sc.py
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


# --------------------------------------------------------- the front body

body = (box(X0, 0, 0, X1, BODY_D, BODY_H)
        .edges("|Z").fillet(8.0)
        .edges(">Z or <Z").fillet(EDGE_R))

# The seam across the front and sides.
body = body.cut(box(X0 - 1, -1, SEAM_Z, X1 + 1, BODY_D - 10.0, SEAM_Z + 0.8)
                .cut(box(X0 + 1.2, 1.2, SEAM_Z - 1, X1 - 1.2, BODY_D, SEAM_Z + 2)))

# The lid: a slab sloping down toward the front, its front edge 3 mm proud of
# the body's face. A window at its back opens onto the platen housing.
LID_X0, LID_X1 = X0 + 10.0, X1 - PANEL_W
LID_Y0, LID_Y1 = -3.0, HOUSING_Y - 8.0

lid = (cq.Workplane("YZ")
       .polyline([(LID_Y0, LID_FRONT_Z - LID_T), (LID_Y0, LID_FRONT_Z),
                  (LID_Y1, LID_BACK_Z), (LID_Y1, BODY_H - 2.0), (LID_Y0 + 14.0, BODY_H - 2.0),
                  (LID_Y0 + 14.0, LID_FRONT_Z - LID_T)]).close()
       .extrude(LID_X1 - LID_X0).translate((LID_X0, 0, 0)))
lid = lid.edges("|Y").fillet(4.0)
lid = lid.edges(">Z").fillet(EDGE_R)
# The carriage well: an opening in the lid's rear between the legs, about
# half of the lid's depth, its rear part under the clear cover.
WELL_X0, WELL_X1 = X0 + LEG_W + 6.0, X1 - LEG_W - 6.0
WELL_Y0, WELL_Y1 = 105.0, REAR_Y0
WELL_Z0          = 14.0
opening = box(WELL_X0, WELL_Y0, WELL_Z0, WELL_X1, D, H + 1).edges("|Z").fillet(3.0)
lid     = lid.cut(opening)
body    = body.cut(opening)

# Its dark floor and walls.
m.add("well_floor", box(WELL_X0, WELL_Y0, WELL_Z0 - 1.0, WELL_X1, WELL_Y1, WELL_Z0), WELL)
m.add("well_front", box(WELL_X0, WELL_Y0, WELL_Z0, WELL_X1, WELL_Y0 + 0.6, BODY_H - 1.0), WELL)
m.add("well_rear", box(WELL_X0, WELL_Y1 - 0.6, WELL_Z0, WELL_X1, WELL_Y1, REAR_Z0 + 2.0), WELL)
for k, (xa, xb) in enumerate(((WELL_X0, WELL_X0 + 0.6), (WELL_X1 - 0.6, WELL_X1))):
    m.add(f"well_side{k}", box(xa, WELL_Y0, WELL_Z0, xb, WELL_Y1, BODY_H - 1.0), WELL)

# ----------------------------------------------------- legs and the housing

# Each leg is one rounded form: the cap's circle carried straight down to the
# floor at the front, a flat back, as one profile extruded across the leg.
def leg(xa, outer_x):
    yf = HOUSING_Y - HOUSING_R
    prof = (cq.Workplane("YZ")
            .moveTo(yf, 0).lineTo(D - 2.0, 0).lineTo(D - 2.0, HOUSING_Z)
            .lineTo(HOUSING_Y, HOUSING_Z + HOUSING_R)
            .threePointArc((HOUSING_Y - HOUSING_R * 0.7071, HOUSING_Z + HOUSING_R * 0.7071), (yf, HOUSING_Z))
            .close()
            .extrude(LEG_W).translate((xa, 0, 0)))
    prof = prof.union(xcyl(HOUSING_R, xa, xa + LEG_W, HOUSING_Y, HOUSING_Z))
    prof = prof.edges("|X").edges(">Y").fillet(6.0)
    return prof.faces(outer_x).edges().fillet(5.0)


end_l = leg(X0, "<X")
end_r = leg(X1 - LEG_W, ">X")

# The tractor housing between the legs, grooved front to back.
rear = (box(X0 + LEG_W - 2.0, REAR_Y0, REAR_Z0, X1 - LEG_W + 2.0, D - 2.0, REAR_TOP)
        .edges("|Y").fillet(4.0).edges(">Z").fillet(EDGE_R))
GROOVES  = 30
pitch    = (X1 - X0 - 2 * LEG_W - 20.0) / GROOVES
slots    = None
for i in range(GROOVES + 1):
    gx = X0 + LEG_W + 10.0 + i * pitch
    s  = box(gx - 1.4, REAR_Y0 + 8.0, REAR_TOP - 5.0, gx + 1.4, D - 10.0, REAR_TOP + 1.0)
    slots = slots.union(s) if slots else s
rear = rear.cut(slots)
paper_guide = box(X0 + LEG_W, REAR_Y0 + 10.0, REAR_Z0 - 12.0, X1 - LEG_W, D - 12.0, REAR_Z0)

# The clear window between the caps: a cylindrical shell over the platen
# from the lid's window round to the tractor housing.
COVER_T = 1.5
cover = (xcyl(HOUSING_R, X0 + LEG_W, X1 - LEG_W, HOUSING_Y, HOUSING_Z)
         .cut(xcyl(HOUSING_R - COVER_T, X0 + LEG_W - 1, X1 - LEG_W + 1, HOUSING_Y, HOUSING_Z))
         .cut(box(X0, 0, 0, X1, D, LID_BACK_Z - 6.0))
         .cut(box(X0, HOUSING_Y + 8.0, 0, X1, D, REAR_TOP)))

# ----------------------------------------------------------- the platen knob

KNOB_R = HOUSING_R - 3.0
knob = (xcyl(HOUSING_R - 1.0, X1, X1 + 6.0, HOUSING_Y, HOUSING_Z)
        .union(xcyl(KNOB_R, X1 + 6.0, X1 + KNOB_OUT, HOUSING_Y, HOUSING_Z).faces(">X").edges().fillet(5.0)))

# ------------------------------------------------------------ the mechanism

PX0, PX1 = X0 + LEG_W + 8.0, X1 - LEG_W - 8.0
PCX      = (PX0 + PX1) * 0.5

m.add("platen", xcyl(PLATEN_R, PX0, PX1, PLATEN_Y, PLATEN_Z), RUBBER, angular=0.15)
m.add("platen_shaft", xcyl(4.0, X0 + LEG_W - 2.0, X1 + 1.0, PLATEN_Y, PLATEN_Z), METAL)
# The head travels in front of the platen along the print line, so nothing
# sits within 30 mm in front of the platen's face and 25 mm above or below.
CLEAR_Y0 = PLATEN_Y - PLATEN_R - 30.0
CLEAR_Z0 = PLATEN_Z - 25.0
RAIL_X0, RAIL_X1 = WELL_X0, WELL_X1
m.add("carriage_rail", xcyl(4.0, RAIL_X0, RAIL_X1, CLEAR_Y0 - 6.0, CLEAR_Z0 - 8.0), METAL)
m.add("carriage_rail_rear", xcyl(3.5, RAIL_X0, RAIL_X1, PLATEN_Y - 6.0, CLEAR_Z0 - 8.0), METAL)

# The ribbon cartridge, parked at the left: a low wide black slab with its
# two guide arms reaching back toward the platen under the head's path.
RIB_X0, RIB_X1 = PX0 + 4.0, PX0 + 124.0
RIB_Z0         = WELL_Z0 + 18.0
m.add("ribbon_cartridge", box(RIB_X0, WELL_Y0 + 4.0, RIB_Z0, RIB_X1, CLEAR_Y0 - 14.0, RIB_Z0 + 12.0)
      .edges("|Z").fillet(4.0), DARK)
for k, ax in enumerate((RIB_X0 + 30.0, RIB_X1 - 38.0)):
    m.add(f"ribbon_arm{k}", box(ax, CLEAR_Y0 - 15.0, RIB_Z0 + 4.0, ax + 8.0, PLATEN_Y - PLATEN_R - 2.0, RIB_Z0 + 10.0)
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

# -------------------------------------------------------- the control panel
#
# Low flat keys on the body's top right of the lid, from the back on/off,
# select, print quality, line feed, form feed; lamps at their left.

KEY_W, KEY_D, KEY_H = 15.0, 7.0, 1.2
KEY_X1   = X1 - 8.0
KEY_PITCH = 13.0
KEY_Y_BACK = 112.0
KEYS = ["power", "select", "quality", "linefeed", "formfeed"]
LAMP_W, LAMP_D, LAMP_H = 5.0, 2.4, 0.8
LAMPS = {"power":   [("lamp_error", LAMP_RED), ("lamp_power", LAMP_GREEN)],
         "select":  [("lamp_select", LAMP_GREEN)],
         "quality": [("lamp_quality_0", LAMP_GREEN), ("lamp_quality_1", LAMP_GREEN)]}
lamp_centers = {}

for i, k in enumerate(KEYS):
    y = KEY_Y_BACK - i * KEY_PITCH
    m.add(f"button_{k}",
          box(KEY_X1 - KEY_W, y - KEY_D * 0.5, BODY_H - 0.5, KEY_X1, y + KEY_D * 0.5, BODY_H + KEY_H)
          .edges("|Z").fillet(1.0), KEY)
    lx1 = KEY_X1 - KEY_W - 3.0
    for j, (name, kd) in enumerate(reversed(LAMPS.get(k, []))):
        cx = lx1 - LAMP_W * 0.5 - j * (LAMP_W + 1.5)
        m.add(name, box(cx - LAMP_W * 0.5, y - LAMP_D * 0.5, BODY_H - 0.5, cx + LAMP_W * 0.5, y + LAMP_D * 0.5,
                        BODY_H + LAMP_H), kd)
        lamp_centers[name] = (cx, y, BODY_H + LAMP_H * 0.5)

# ----------------------------------------------------- the badge and legend

BADGE_H, BADGE_X0, BADGE_Z0 = 10.0, X0 + 18.0, SEAM_Z + 12.0
badge(m, BADGE_X0, BADGE_Z0, BADGE_H)

legend = cq.Workplane("XZ").text("ImageWriter II", 7.5, 0.3, font="Times New Roman",
                                 halign="left", valign="bottom").val()
m.add("legend_name", legend.translate(cq.Vector(BADGE_X0 + 16.0, 0.2, BADGE_Z0 + 1.0)), INK)

# ------------------------------------------------------------------ the back
#
# The power inlet on the rear of the right leg; the serial socket on the left.

IEC_AT = (X1 - LEG_W * 0.5, D, 48.0)
end_r = end_r.cut(c14_cut(proud=0.5).translate((IEC_AT[0], D - 2.0, IEC_AT[2])))
c14(m, "iec", lambda solid: solid.translate((IEC_AT[0], D - 2.0, IEC_AT[2])), proud=0.5)
m.add("din8", cq.Workplane("XZ").circle(5.0).extrude(-1.0).translate((X0 + LEG_W * 0.5, D - 2.5, 48.0)), DARK)

# ------------------------------------------------------------ the case parts

m.add("case_body",       body,        CASE, angular=CORNER_ANG)
m.add("case_lid",        lid,         CASE, angular=CORNER_ANG)
m.add("case_end_left",   end_l,       CASE, angular=CORNER_ANG)
m.add("case_end_right",  end_r,       CASE, angular=CORNER_ANG)
m.add("case_rear",       rear,        CASE, angular=CORNER_ANG)
m.add("case_paper_guide", paper_guide, (0.900, 0.900, 0.890))
m.add("platen_knob",     knob,        CASE, angular=0.15)
m.add("cover", cover, SMOKE, tolerance=0.02, angular=0.06)

# ------------------------------------------------------------------- markers

m.add("front_anchor", box(-0.5, 1.5, BODY_H * 0.5, 0.5, 2.5, BODY_H * 0.5 + 1.0), KD["front_anchor"])
m.add("brand_anchor", box(BADGE_X0 + 4.0, 1.5, BADGE_Z0 + 4.0, BADGE_X0 + 5.0, 2.5, BADGE_Z0 + 5.0), KD["brand_anchor"])

# The sheet comes up the platen's front, where the head strikes, and leaves
# it going up at the front tangent.
PAPER_Y = PLATEN_Y - PLATEN_R
m.add("paper_anchor", box(PCX - PAPER_W * 0.5, PAPER_Y - 0.25, PLATEN_Z - 0.25,
                          PCX + PAPER_W * 0.5, PAPER_Y + 0.25, PLATEN_Z + 0.25), PAPER_KD)
m.add("head_anchor",  box(PCX - PRINT_W * 0.5, PAPER_Y - 0.5, PLATEN_Z - 0.2,
                          PCX + PRINT_W * 0.5, PAPER_Y - 0.1, PLATEN_Z + 0.2), HEAD_KD)

# --------------------------------------------------------------------- feet

for k, (fx, fy) in enumerate(((X0 + 15, 15), (X1 - 45, 15), (X0 + 6, D - 40), (X1 - 36, D - 40))):
    m.add(f"foot{k}", box(fx, fy, -FOOT_H, fx + 30.0, fy + 20.0, 0.5).edges("|Z").fillet(3.0), FOOT)

# Everything was built on the case's floor; lift it so the feet rest on z = 0.
for part in m.parts:
    part.solid = part.solid.translate((0, 0, FOOT_H))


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
    print("lamps", {k: tuple(round(c, 1) for c in v) for k, v in lamp_centers.items()})
    print("platen axis y,z", PLATEN_Y, PLATEN_Z, "r", PLATEN_R, "x", PX0, PX1, "pcx", PCX)
