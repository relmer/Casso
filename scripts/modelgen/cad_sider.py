"""First Class Peripherals Sider hard disk as a solid model: a tall, narrow,
deep tower standing on a low plinth, placed beside the Apple II.
X right, Y back, Z up; the front ribs' faces are at y = 0.

DIMENSIONS. The Sider User's Guide (First Class Peripherals, 1985, P/N
106109-01), page 109: 7.5 inches high, 3.4 inches wide and 16.0 inches
deep (190.5 x 86.4 x 406.4 mm). The guide covers the 10 MB Sider and the
20 MB Sider //, in one case. The figures are the overall size: the plinth
is the full width, and the case is a millimeter narrower each side.

LOOK. From photographs of a 10 MB Sider, model 9710H, in an eBay listing
viewed 2026-12-06. The case is a U of sheet metal (top and both long sides)
between a molded front end cap and a flat back plate, with seams at the
joints. The front cap has a raised rib down each vertical edge; between
the ribs, the face is flat, and its lower part is a separate panel with a
thin gap round it. The blue badge is at the top of that panel, and the
small red lamp is above the panel at its left end. Two rows of narrow
slots cross the top along its length, and one row of vertical slots runs
along the bottom of each side. The plinth is a low rail with rounded ends,
stopping short of the case's ends, on six rubber feet.

COLORS AND FINISH. Picked from the photographs: a warm off-white cap
(#D9D6CC), the body a little grayer, the back plate a lighter gray. The
cap's heavy stucco grain and the body's fine one are not modeled: the
scene's pebble finish is a black-plastic marker whose color the scene
replaces with its matte black, so it cannot mark an off-white part.

BADGE. A royal blue plate with raised silver lettering: "The" in Garamond
Italic over "Sider" in Garamond Bold narrowed to the photograph's
proportions (the badge's face is ITC Garamond Bold Condensed in
character), and the First Class Peripherals logo: three bars forming a
left-pointing chevron, "FIRST" over "CLASS" in wide Arial Bold capitals,
and "PERIPHERALS" in Arial Bold Italic between them. The logo's capitals
are outlined on the badge; the model has them solid.

BACK. A plate with four Phillips screws; from the top, a window onto a
DIP switch, two DC-37 sockets (cad_dsub.py), and a black panel with the
power switch, the rating lettering and an IEC C14 inlet (cad_iec.py).
The switch is a KCD11-style mini snap-in rocker, its bezel 15 x 10 mm,
matched to the photograph's proportions; its figures are estimated from
the common KCD11 drawing. The DIP switch has the standard 2.54 pitch;
its actuators' size and the housing's length are estimated. Positions on
the back are measured from the straight-on photograph.

Sub-mesh identity is by part NAME and color: `lamp` is the activity lamp in
the drive-lamp color; `front_anchor` is the front plane the scene lines
devices up on.
"""

import math
import os

import cadquery as cq
from cadkit import KD, Model

from cad_dsub import dsub, dsub_cut
from cad_iec import c14, c14_cut

W, D, H     = 86.4, 406.4, 190.5        # overall, from the user's guide
CX0, CX1    = 1.0, W - 1.0
CW          = CX1 - CX0
CZ0         = 6.0                        # the case's bottom, on the plinth
CAP_D       = 12.0                       # the front cap's depth
EDGE_R      = 3.0
SEAM        = 0.6
ANG         = 0.14

RIB_W       = 8.0
RIB_T       = 2.0                        # the ribs' height above the face
FACE_Y      = RIB_T
XL, XR      = CX0 + RIB_W, CX1 - RIB_W
PANEL_GAP   = 0.7
PANEL_TOP   = H - 67.0

CAP         = (0.851, 0.839, 0.800)      # #D9D6CC
BODY        = (0.816, 0.812, 0.788)      # #D0CFC9
PLINTH      = (0.851, 0.843, 0.808)
BACK_PLATE  = (0.870, 0.870, 0.855)
FOOT        = (0.420, 0.420, 0.430)
DARK        = (0.060, 0.060, 0.065)
MESH        = (0.200, 0.200, 0.210)
BADGE       = (0.184, 0.357, 0.690)      # #2F5BB0
SILVER      = (0.700, 0.710, 0.735)
SCREW       = (0.760, 0.765, 0.780)
PANEL_BLACK = (0.045, 0.045, 0.050)
WHITE       = (0.920, 0.920, 0.910)
ROCKER      = (0.780, 0.080, 0.090)
DIP_BODY    = (0.060, 0.060, 0.060)
DIP_KEY     = (0.850, 0.800, 0.680)

m = Model()


def box(x0, y0, z0, x1, y1, z1):
    return cq.Workplane("XY").box(x1 - x0, y1 - y0, z1 - z0, centered=(False, False, False)).translate((x0, y0, z0))


def compound(solids):
    return cq.Workplane("XY").add(cq.Compound.makeCompound([s.val() if hasattr(s, "val") else s for s in solids]))


def glyphs(s, font, kind = "regular", path = None, depth = 0.4):
    if path:
        return cq.Workplane("XY").text(s, 10.0, depth, fontPath=path, halign="left", valign="bottom").val()

    return cq.Workplane("XY").text(s, 10.0, depth, font=font, kind=kind, halign="left", valign="bottom").val()


def fitted(g, x0, x1, top, bottom):
    # Scale lettering drawn in XY so its box spans x0..x1 and top..bottom
    # (millimeters across and down in the plane it lands on).
    bb = g.BoundingBox()
    sx = (x1 - x0) / (bb.xmax - bb.xmin)
    sy = (top - bottom) / (bb.ymax - bb.ymin)
    g  = g.translate(cq.Vector(-bb.xmin, -bb.ymin, 0))
    g  = g.transformGeometry(cq.Matrix([[sx, 0, 0, 0], [0, sy, 0, 0], [0, 0, 1, 0]]))

    return g.translate(cq.Vector(x0, bottom, 0))


def on_front(g, y):
    # XY lettering onto the front: up becomes +Z, the raise points -Y from y.
    return g.rotate(cq.Vector(0, 0, 0), cq.Vector(1, 0, 0), 90).translate(cq.Vector(0, y, 0))


def on_back(g, cx, cz, y):
    # XY lettering centered at (cx, cz) on the back, raised toward +Y from y
    # and reading left to right from behind.
    bb = g.BoundingBox()
    g  = g.translate(cq.Vector(-(bb.xmin + bb.xmax) * 0.5, -(bb.ymin + bb.ymax) * 0.5, 0))

    return (g.rotate(cq.Vector(0, 0, 0), cq.Vector(1, 0, 0), 90)
            .rotate(cq.Vector(0, 0, 0), cq.Vector(0, 0, 1), 180)
            .translate(cq.Vector(cx, y, cz)))


def back_text(s, size, cx, cz, y, font = "Arial", kind = "regular"):
    g = cq.Workplane("XY").text(s, size, 0.2, font=font, kind=kind, halign="center", valign="center").val()

    return on_back(g, cx, cz, y)


# ---------------------------------------------------------------- the plinth

PL_Y0, PL_Y1 = 14.0, D - 14.0
FOOT_H       = 1.2

plinth = (box(0.0, PL_Y0, FOOT_H, W, PL_Y1, CZ0)
          .edges("|Z").fillet(W * 0.25)
          .faces(">Z").edges().fillet(1.2))

m.add("plinth", plinth, PLINTH, angular=ANG)

feet = [cq.Solid.makeCylinder(5.0, FOOT_H + 0.5, cq.Vector(x, y, 0.0))
        for y in (PL_Y0 + 14.0, (PL_Y0 + PL_Y1) * 0.5, PL_Y1 - 14.0)
        for x in (10.0, W - 10.0)]

m.add("feet", compound(feet), FOOT)

# ------------------------------------------------------------------ the body

body = (box(CX0, CAP_D, CZ0, CX1, D, H)
        .edges("|Y and >Z").fillet(EDGE_R))

# The seam at the front cap.
body = body.cut(box(CX0 - 1.0, CAP_D, CZ0 - 1.0, CX1 + 1.0, CAP_D + SEAM, H + 1.0)
                .cut(box(CX0 + 0.5, CAP_D - 1.0, CZ0 - 2.0, CX1 - 0.5, CAP_D + SEAM + 1.0, H - 0.5)))

# The back plate's notch; the gap round the plate is the seam.
BP_X0, BP_X1 = CX0 + 2.6, CX1 - 2.6
BP_Z0, BP_Z1 = CZ0 + 2.6, H - 2.6
BP_T         = 3.0

body = body.cut(box(BP_X0 - SEAM, D - BP_T, BP_Z0 - SEAM, BP_X1 + SEAM, D + 1.0, BP_Z1 + SEAM))

# The top's vents: two rows of narrow slots across the width, the length
# of the top, with a dark mesh under them.
TV_W, TV_L, TV_PITCH = 1.6, 26.0, 3.5
TV_X                 = (W * 0.5 - 16.0 - TV_L * 0.5, W * 0.5 + 16.0 - TV_L * 0.5)
TV_Y0, TV_Y1         = CAP_D + 18.0, D - 20.0
TV_DEEP              = 2.0
top_slots            = []
y                    = TV_Y0

while y + TV_W <= TV_Y1:
    for x in TV_X:
        top_slots.append(box(x, y, H - TV_DEEP, x + TV_L, y + TV_W, H + 1.0).val())

    y += TV_PITCH

body = body.cut(compound(top_slots))

# The sides' vents: one row of vertical slots along the bottom of each side.
SV_W, SV_Z0, SV_Z1, SV_PITCH = 1.6, CZ0 + 3.0, CZ0 + 16.0, 3.5
SV_Y0, SV_Y1                 = CAP_D + 8.0, D - 12.0
SV_DEEP                      = 2.0
side_slots                   = []
y                            = SV_Y0

while y + SV_W <= SV_Y1:
    side_slots.append(box(CX0 - 1.0, y, SV_Z0, CX0 + SV_DEEP, y + SV_W, SV_Z1).val())
    side_slots.append(box(CX1 - SV_DEEP, y, SV_Z0, CX1 + 1.0, y + SV_W, SV_Z1).val())
    y += SV_PITCH

body = body.cut(compound(side_slots))

# ---------------------------------------------------------------- the back

# Positions measured on the straight-on photograph, down from the top.
BCX          = W * 0.5
DIP_Z        = H - 16.5
SCREW_X      = 23.0
SCREW_Z      = (H - 27.0, CZ0 + 15.5)
DSUB_Z       = (H - 41.0, H - 70.0)
PNL_X0       = BCX - 24.5
PNL_X1       = BCX + 24.5
PNL_Z0       = H - 163.0
PNL_Z1       = H - 98.0
ROCKER_Z     = H - 114.0
IEC_Z        = H - 148.0
BACK_Y       = D

for z in DSUB_Z:
    body = body.cut(dsub_cut("C").translate((BCX, BACK_Y, z)))

body = body.cut(c14_cut(earth_up = True, proud = 0.6, behind = 3.0).translate((BCX, BACK_Y, IEC_Z)))

m.add("body", body, BODY, angular=ANG)
m.add("top_mesh", compound([box(x, TV_Y0, H - TV_DEEP - 0.1, x + TV_L, TV_Y1, H - TV_DEEP).val() for x in TV_X]), MESH)
m.add("side_vents", compound([box(CX0 + SV_DEEP - 0.1, SV_Y0, SV_Z0, CX0 + SV_DEEP, SV_Y1, SV_Z1).val(),
                              box(CX1 - SV_DEEP, SV_Y0, SV_Z0, CX1 - SV_DEEP + 0.1, SV_Y1, SV_Z1).val()]), DARK)

# The plate, set into the body's notch.
DIP_W, DIP_H = 30.0, 10.0
plate        = box(BP_X0, D - BP_T - 0.5, BP_Z0, BP_X1, D, BP_Z1)
plate        = plate.cut(box(BCX - DIP_W * 0.5, D - 2.0, DIP_Z - DIP_H * 0.5, BCX + DIP_W * 0.5, D + 1.0, DIP_Z + DIP_H * 0.5))

for z in DSUB_Z:
    plate = plate.cut(dsub_cut("C").translate((BCX, BACK_Y, z)))

plate = plate.cut(c14_cut(earth_up = True, proud = 0.6, behind = 3.0).translate((BCX, BACK_Y, IEC_Z)))

m.add("back_plate", plate, BACK_PLATE, angular=ANG)
m.add("back_seam", box(BP_X0 - SEAM, D - BP_T - 0.1, BP_Z0 - SEAM, BP_X1 + SEAM, D - BP_T, BP_Z1 + SEAM), DARK)

# Four pan-head Phillips screws.
screws = []

for sx in (-SCREW_X, SCREW_X):
    for z in SCREW_Z:
        head = (cq.Workplane("XZ").circle(3.2).extrude(-1.6).faces(">Y").edges().fillet(1.0)
                .cut(box(-2.2, 0.9, -0.35, 2.2, 2.0, 0.35))
                .cut(box(-0.35, 0.9, -2.2, 0.35, 2.0, 2.2))
                .translate((BCX + sx, D, z)))
        screws.append(head.val())

m.add("screws", compound(screws), SCREW)

# The DIP switch in its window: eight positions at the standard 2.54 pitch.
DIP_N       = 8
DIP_PITCH   = 2.54
DIP_LEN     = DIP_N * DIP_PITCH + 1.3
m.add("dip_body", box(BCX - DIP_LEN * 0.5, D - 2.0, DIP_Z - 3.6, BCX + DIP_LEN * 0.5, D - 1.2, DIP_Z + 3.6), DIP_BODY)
m.add("dip_floor", box(BCX - DIP_W * 0.5, D - 2.1, DIP_Z - DIP_H * 0.5, BCX + DIP_W * 0.5, D - 2.0, DIP_Z + DIP_H * 0.5), DARK)
m.add("dip_keys",
      compound([box(BCX + (i - (DIP_N - 1) * 0.5) * DIP_PITCH - 0.6, D - 1.2, DIP_Z,
                    BCX + (i - (DIP_N - 1) * 0.5) * DIP_PITCH + 0.6, D - 0.6, DIP_Z + 1.6).val()
                for i in range(DIP_N)]),
      DIP_KEY)

for i, z in enumerate(DSUB_Z):
    dsub(m, f"host_{i}", "C", lambda solid, z = z: solid.translate((BCX, BACK_Y, z)))

# The black power panel.
panel = box(PNL_X0, D, PNL_Z0, PNL_X1, D + 0.6, PNL_Z1).edges("|Y").fillet(1.0)
panel = panel.cut(c14_cut(earth_up = True, proud = 0.6, behind = 3.0).translate((BCX, BACK_Y, IEC_Z)))

ROCKER_W, ROCKER_H = 15.0, 10.0
panel = panel.cut(box(BCX - ROCKER_W * 0.5 + 1.0, D - 1.0, ROCKER_Z - ROCKER_H * 0.5 + 1.0,
                      BCX + ROCKER_W * 0.5 - 1.0, D + 1.0, ROCKER_Z + ROCKER_H * 0.5 - 1.0))
m.add("power_panel", panel, PANEL_BLACK, angular=ANG)

c14(m, "iec", lambda solid: solid.translate((BCX, BACK_Y, IEC_Z)), earth_up = True, proud = 0.6)

# The rocker: a bezel and the rocker tilted in it, the "I" side pressed.
bezel = (box(BCX - ROCKER_W * 0.5, D + 0.6, ROCKER_Z - ROCKER_H * 0.5, BCX + ROCKER_W * 0.5, D + 1.8, ROCKER_Z + ROCKER_H * 0.5)
         .edges("|Y").fillet(1.0)
         .cut(box(BCX - ROCKER_W * 0.5 + 1.2, D, ROCKER_Z - ROCKER_H * 0.5 + 1.2,
                  BCX + ROCKER_W * 0.5 - 1.2, D + 3.0, ROCKER_Z + ROCKER_H * 0.5 - 1.2)))
rocker = (box(-ROCKER_W * 0.5 + 1.3, -1.0, -ROCKER_H * 0.5 + 1.3, ROCKER_W * 0.5 - 1.3, 1.6, ROCKER_H * 0.5 - 1.3)
          .rotate((0, 0, 0), (0, 0, 1), -6.0)
          .translate((BCX, D + 1.0, ROCKER_Z)))
m.add("rocker_bezel", bezel, ROCKER)
m.add("rocker", rocker, ROCKER)

# From behind, +X is to the viewer's left: the "O" half is at +X.
m.add("rocker_marks",
      compound([back_text("O", 2.6, BCX + 3.0, ROCKER_Z, D + 2.75, kind = "bold"),
                back_text("I", 2.6, BCX - 3.0, ROCKER_Z, D + 2.35, kind = "bold")]),
      WHITE)

LETTER_Y = D + 0.6
m.add("panel_lettering",
      compound([back_text("INTERNALLY FUSED", 2.0, BCX, H - 101.5, LETTER_Y),
                back_text("POWER", 2.2, BCX, H - 107.0, LETTER_Y, kind = "bold"),
                back_text("PRESET 115VAC 50/60 HZ", 2.2, BCX, H - 123.5, LETTER_Y),
                back_text("3.0 AMP 45W", 2.2, BCX, H - 127.5, LETTER_Y),
                back_text("A/C INPUT", 2.2, BCX, H - 131.5, LETTER_Y)]),
      WHITE)

# ----------------------------------------------------------------- the front

cap = (box(CX0, 0.0, CZ0, CX1, CAP_D, H)
       .edges("|Y and >Z").fillet(EDGE_R)
       .faces("<Y").edges("|Z").fillet(1.0))

# The flat face between the ribs, and the lower panel's pocket in it.
cap = cap.cut(box(XL, -1.0, CZ0 - 1.0, XR, FACE_Y, H + 1.0))
cap = cap.cut(box(XL, FACE_Y - 0.5, CZ0 - 1.0, XR, FACE_Y + 1.5, PANEL_TOP + PANEL_GAP))

LAMP_W, LAMP_H = 8.0, 4.0
LAMP_X0        = XL + 2.5
LAMP_Z0        = PANEL_TOP + 3.5

cap = cap.cut(box(LAMP_X0, FACE_Y - 0.5, LAMP_Z0, LAMP_X0 + LAMP_W, FACE_Y + 1.0, LAMP_Z0 + LAMP_H))

m.add("front_cap", cap, CAP, angular=ANG)
m.add("panel_gap", box(XL, FACE_Y + 1.4, CZ0, XR, FACE_Y + 1.5, PANEL_TOP + PANEL_GAP), DARK)
m.add("front_panel", box(XL + PANEL_GAP, FACE_Y, CZ0, XR - PANEL_GAP, FACE_Y + 1.4, PANEL_TOP), CAP, angular=ANG)
m.add("lamp", box(LAMP_X0, FACE_Y, LAMP_Z0, LAMP_X0 + LAMP_W, FACE_Y + 1.0, LAMP_Z0 + LAMP_H), KD["drive_lamp"])

# The badge: measured on the close-up as millimeters across from its left
# edge and down from its top.
BG_X0, BG_X1 = XL + 6.5, XR - 6.5
BG_W         = BG_X1 - BG_X0
BG_H         = 16.0
BG_Z1        = PANEL_TOP - 3.0
BG_T         = 1.5
BG_FACE      = FACE_Y - BG_T
S            = BG_W / 55.4                # the close-up's badge is 55.4 mm wide

m.add("badge",
      box(BG_X0, BG_FACE, BG_Z1 - BG_H, BG_X1, FACE_Y + 0.1, BG_Z1).edges("|Y").fillet(1.8),
      BADGE, angular=ANG)


def badge_fit(g, a, b, top, bottom):
    return fitted(g, BG_X0 + a * S, BG_X0 + b * S, BG_Z1 - top, BG_Z1 - bottom)


letters = [badge_fit(glyphs("Sider", "Garamond", "bold"), 2.3, 27.0, 2.1, 12.6),
           badge_fit(glyphs("The", "Garamond", "italic", depth = 0.7), 8.1, 12.8, 1.7, 5.0),
           badge_fit(glyphs("FIRST", "Arial", "bold"), 40.5, 53.1, 1.7, 3.8),
           badge_fit(glyphs("PERIPHERALS", None, path = "C:/Windows/Fonts/arialbi.ttf"), 40.7, 53.8, 4.2, 5.4),
           badge_fit(glyphs("CLASS", "Arial", "bold"), 40.5, 53.1, 5.6, 7.6)]

# The logo's chevron: three bars, the middle one reaching farthest left.
for i, (top, inset) in enumerate(((1.7, 1.2), (3.9, 0.0), (6.1, 1.2))):
    bar = (cq.Workplane("XY").polyline([(inset, 0.0), (7.6, 0.0), (7.6, 1.4), (inset + 0.7, 1.4)])
           .close().extrude(0.4).val())
    letters.append(badge_fit(bar, 32.9 + inset, 40.0, top, top + 1.4))

m.add("badge_lettering", compound([on_front(g, BG_FACE) for g in letters]), SILVER)

# ------------------------------------------------------------- the anchors

m.add("front_anchor",
      cq.Workplane("XY").box(0.5, 0.5, 0.5).translate((W * 0.5, FACE_Y + 0.5, H * 0.5)),
      KD["front_anchor"])


if __name__ == "__main__":
    out = os.path.dirname(os.path.abspath(__file__))
    nv, nt = m.emit(os.path.join(out, "Sider.mesh"),
                    os.path.join(out, "Sider.mtl"), "Sider.mtl")
    print(f"Sider (CAD): {nv} verts, {nt} tris")
