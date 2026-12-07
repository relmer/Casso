"""First Class Peripherals Sider hard disk as a solid model: a tall, narrow,
deep tower standing on a flat base plate, placed beside the Apple II.
X right, Y back, Z up; the base plate's front edge is at y = 0.

DIMENSIONS. The Sider User's Guide (First Class Peripherals, 1985, P/N
106109-01), page 109: 7.5 inches high, 3.4 inches wide and 16.0 inches
deep (190.5 x 86.4 x 406.4 mm), 11 pounds, convection cooled. The guide
covers the 10 MB Sider and the 20 MB Sider //, in one case. The figures
are taken as the overall size, base plate included, so the plate is
86.4 x 406.4 mm and the case stands inset on it.

LOOK. From the guide's title-page drawing: two rows of horizontal vent
slots along the whole top, a row of vertical vent slots along the bottom
of each long side, a raised frame down both vertical edges of the front,
and a recessed dark label in the lower half of the front with the "Sider"
lettering and the First Class Peripherals stripes. A small square activity
lamp sits just above the label's upper left corner.

COLORS ARE ASSUMED: no color photograph was consulted.

BACK. The host cable socket and a power inlet.

Sub-mesh identity is by part NAME and color: `lamp` is the activity lamp in
the drive-lamp color; `front_anchor` is the front plane the scene lines
devices up on.
"""

import os

import cadquery as cq
from cadkit import KD, Model

from cad_iec import c14, c14_cut

W, D, H     = 86.4, 406.4, 190.5        # overall, from the user's guide
PLATE_T     = 5.0
PLATE_R     = 12.0
INSET_X     = 5.0
INSET_Y     = 8.0
CX0, CX1    = INSET_X, W - INSET_X
CY0, CY1    = INSET_Y, D - INSET_Y
CW          = CX1 - CX0
EDGE_R      = 4.0
CORNER_ANG  = 0.14

FRAME_W     = 9.0                        # the raised strips on the front
FRAME_T     = 3.0

CASE        = (0.860, 0.830, 0.740)       # warm beige, assumed
PLATE       = (0.800, 0.770, 0.690)
LABEL       = (0.190, 0.185, 0.180)
LETTER      = (0.900, 0.880, 0.820)
DARK        = (0.060, 0.060, 0.060)
METAL       = (0.650, 0.650, 0.650)
INSERT      = (0.170, 0.170, 0.175)

m = Model()


def glyphs(s, size, font = "Times New Roman", depth = 0.3):
    return cq.Workplane("XY").text(s, size, depth, font=font, halign="left", valign="bottom").val()


def flat(solid, cx, cz, y0):
    # Turn geometry drawn in XY (reading +X, up +Y, raised +Z from 0) onto
    # the front: up becomes +Z, the raise points -Y, and its top is at y0.
    bb = solid.BoundingBox()

    return (solid.translate(cq.Vector(-(bb.xmin + bb.xmax) * 0.5, -(bb.ymin + bb.ymax) * 0.5, 0))
            .rotate(cq.Vector(0, 0, 0), cq.Vector(1, 0, 0), 90)
            .translate(cq.Vector(cx, y0, cz)))


def box(x0, y0, z0, x1, y1, z1):
    return cq.Workplane("XY").box(x1 - x0, y1 - y0, z1 - z0, centered=(False, False, False)).translate((x0, y0, z0))


# ------------------------------------------------------------ the base plate

plate = (cq.Workplane("XY").box(W, D, PLATE_T, centered=(False, False, False))
         .edges("|Z").fillet(PLATE_R)
         .faces(">Z").edges().fillet(1.5))

m.add("base_plate", plate, PLATE, angular=CORNER_ANG)

# ------------------------------------------------------------------ the case

case = (box(CX0, CY0, PLATE_T, CX1, CY1, H)
        .edges("|Y").fillet(EDGE_R))

# The top's vents: two rows of slots across the case, the length of the top.
SLOT_W, SLOT_L, SLOT_PITCH = 5.0, CW * 0.36, 16.0
TOP_Y0, TOP_Y1             = CY0 + 30.0, CY1 - 20.0
ROW_X                      = (CX0 + CW * 0.08, CX0 + CW * 0.56)
top_slots                  = []

y = TOP_Y0

while y + SLOT_W <= TOP_Y1:
    for x in ROW_X:
        top_slots.append((x, y))

    y += SLOT_PITCH

for x, y in top_slots:
    case = case.cut(box(x, y, H - 3.0, x + SLOT_L, y + SLOT_W, H + 1.0))

# The sides' vents: vertical slots along the bottom of each long side.
SIDE_Z0, SIDE_Z1, SIDE_PITCH = PLATE_T + 6.0, PLATE_T + 40.0, 10.0
side_slots                   = []

y = CY0 + 40.0

while y + 3.0 <= CY1 - 15.0:
    side_slots.append(y)
    y += SIDE_PITCH

for y in side_slots:
    case = case.cut(box(CX0 - 1.0, y, SIDE_Z0, CX0 + 3.0, y + 3.0, SIDE_Z1))
    case = case.cut(box(CX1 - 3.0, y, SIDE_Z0, CX1 + 1.0, y + 3.0, SIDE_Z1))

# The label's pocket in the lower half of the front, between the frame strips.
LABEL_X0, LABEL_X1 = CX0 + FRAME_W + 1.0, CX1 - FRAME_W - 1.0
LABEL_Z0, LABEL_Z1 = PLATE_T + 66.0, PLATE_T + 90.0
POCKET             = 1.5

case = case.cut(box(LABEL_X0, CY0 - 1.0, LABEL_Z0, LABEL_X1, CY0 + POCKET, LABEL_Z1))

IEC_CX, IEC_CZ = W * 0.5, PLATE_T + 40.0
case           = case.cut(c14_cut(earth_up = True, proud = 1.5).translate((IEC_CX, CY1, IEC_CZ)))

m.add("case", case, CASE, angular=CORNER_ANG)

# The vents' dark insides.
for i, (x, y) in enumerate(top_slots):
    m.add(f"top_vent_{i}", box(x, y, H - 3.0, x + SLOT_L, y + SLOT_W, H - 2.0), DARK)

for i, y in enumerate(side_slots):
    m.add(f"side_vent_l_{i}", box(CX0 + 2.0, y, SIDE_Z0, CX0 + 3.0, y + 3.0, SIDE_Z1), DARK)
    m.add(f"side_vent_r_{i}", box(CX1 - 3.0, y, SIDE_Z0, CX1 - 2.0, y + 3.0, SIDE_Z1), DARK)

# ---------------------------------------------------------------- the front

for i, x0 in enumerate((CX0, CX1 - FRAME_W)):
    m.add(f"front_frame_{i}",
          box(x0, CY0 - FRAME_T, PLATE_T, x0 + FRAME_W, CY0 + 1.0, H)
            .edges("|Z").fillet(1.2),
          CASE, angular=CORNER_ANG)

LABEL_FACE = CY0 + POCKET - 0.5

m.add("label", box(LABEL_X0, LABEL_FACE, LABEL_Z0, LABEL_X1, LABEL_FACE + 1.0, LABEL_Z1), LABEL)

LABEL_CZ = (LABEL_Z0 + LABEL_Z1) * 0.5

m.add("name_lettering", flat(glyphs("Sider", 13.0), LABEL_X0 + 16.5, LABEL_CZ - 1.0, LABEL_FACE), LETTER)

# The First Class Peripherals stripes, right of the lettering.
for i in range(3):
    z = LABEL_CZ + 3.0 - i * 2.2
    m.add(f"logo_{i}", box(LABEL_X1 - 13.0, LABEL_FACE - 0.3, z, LABEL_X1 - 5.0, LABEL_FACE + 0.1, z + 1.2), LETTER)

LAMP = 4.0

m.add("lamp",
      box(LABEL_X0 + 1.0, CY0 - 0.6, LABEL_Z1 + 3.0, LABEL_X0 + 1.0 + LAMP, CY0 + 0.5, LABEL_Z1 + 3.0 + LAMP),
      KD["drive_lamp"])

# ----------------------------------------------------------------- the back

c14(m, "iec", lambda solid: solid.translate((IEC_CX, CY1, IEC_CZ)), earth_up = True, proud = 1.5)

# The host cable's socket: a D shell and its insert.
DB_CX, DB_CZ = W * 0.5, PLATE_T + 120.0
m.add("db_shell",
      cq.Workplane("XZ").rect(56.0, 13.0).extrude(-1.0).edges("|Y").fillet(1.0)
        .cut(cq.Workplane("XZ").rect(50.0, 9.0).extrude(-1.0))
        .translate((DB_CX, CY1, DB_CZ)),
      METAL)
m.add("db_insert", cq.Workplane("XZ").rect(49.0, 8.0).extrude(-0.6).translate((DB_CX, CY1 - 0.8, DB_CZ)), INSERT)

# ------------------------------------------------------------- the anchors

m.add("front_anchor",
      cq.Workplane("XY").box(1.0, 1.0, 1.0).translate((W * 0.5, CY0 + 10.0, H * 0.5)),
      KD["front_anchor"])


if __name__ == "__main__":
    out = os.path.dirname(os.path.abspath(__file__))
    nv, nt = m.emit(os.path.join(out, "Sider.mesh"),
                    os.path.join(out, "Sider.mtl"), "Sider.mtl")
    print(f"Sider (CAD): {nv} verts, {nt} tris")
