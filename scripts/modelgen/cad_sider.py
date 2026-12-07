"""First Class Peripherals Sider ][ hard disk as a solid model: a 20 MB
full-height 5.25-inch drive and its power supply in a separate case placed
beside the Apple II. X right, Y back, Z up; front face at y = 0.

THE DIMENSIONS ARE PROVISIONAL. The Sider User's Manual's specifications
page was not read (the scan is a large download), and no photograph with a
scale was found. The case is sized from the full-height drive it encloses
(146 x 82.5 x 203 mm) plus a power supply behind it and a wall all round.
See scripts/modelgen/README.md, "Sider ][", for the sources and the open
questions. Replace W, H and D once the manual's page is read.

FRONT. A dark bezel over most of the front with the "SIDER" lettering at
the left and "First Class Peripherals" under it, a red activity lamp at the
right, and a vent grille along the bottom.

TOP. A shallow recessed panel.

BACK. A vent grille, the host cable socket and a power inlet.

BOTTOM. Four rubber feet.

Sub-mesh identity is by part NAME and color: `lamp` is the activity lamp in
the drive-lamp color; `front_anchor` is the front plane the scene lines
devices up on.
"""

import os

import cadquery as cq
from cadkit import KD, Model

from cad_iec import c14, c14_cut

W, D, H     = 190.0, 330.0, 120.0        # provisional, see above
EDGE_R      = 6.0
FRONT_R     = 3.0
CORNER_ANG  = 0.14

CASE        = (0.860, 0.830, 0.740)       # warm beige
BEZEL       = (0.190, 0.185, 0.180)
LETTER      = (0.900, 0.880, 0.820)
DARK        = (0.060, 0.060, 0.060)
METAL       = (0.650, 0.650, 0.650)
INSERT      = (0.170, 0.170, 0.175)
RUBBER      = (0.120, 0.110, 0.100)

m = Model()


def glyphs(s, size, kind = "bold", depth = 0.3):
    return cq.Workplane("XY").text(s, size, depth, kind=kind, halign="left", valign="bottom").val()


def flat(solid, cx, cz, y0):
    # Turn geometry drawn in XY (reading +X, up +Y, raised +Z from 0) onto
    # the front: up becomes +Z, the raise points -Y, and its top is at y0.
    bb = solid.BoundingBox()

    return (solid.translate(cq.Vector(-(bb.xmin + bb.xmax) * 0.5, -(bb.ymin + bb.ymax) * 0.5, 0))
            .rotate(cq.Vector(0, 0, 0), cq.Vector(1, 0, 0), 90)
            .translate(cq.Vector(cx, y0, cz)))


# ------------------------------------------------------------------ the case

case = (cq.Workplane("XY").box(W, D, H, centered=(False, False, False))
        .edges("|Y").fillet(EDGE_R)
        .faces("<Y").edges().fillet(FRONT_R))

# The top's recessed panel.
case = case.cut(cq.Workplane("XY").box(W * 0.80, D * 0.80, 1.5, centered=(False, False, False))
                .edges("|Z").fillet(4.0)
                .translate((W * 0.10, D * 0.10, H - 1.0)))

# The bezel's pocket on the front.
BEZEL_X0, BEZEL_X1 = 12.0, W - 12.0
BEZEL_Z0, BEZEL_Z1 = 30.0, H - 14.0
POCKET             = 2.0

case = case.cut(cq.Workplane("XY").box(BEZEL_X1 - BEZEL_X0, POCKET + 1.0, BEZEL_Z1 - BEZEL_Z0, centered=(False, False, False))
                .edges("|Y").fillet(3.0)
                .translate((BEZEL_X0, -1.0, BEZEL_Z0)))

# The front grille's slots, and the back's.
SLOTS = 14

for i in range(SLOTS):
    x = BEZEL_X0 + 6.0 + i * (BEZEL_X1 - BEZEL_X0 - 12.0) / SLOTS
    case = case.cut(cq.Workplane("XY").box(3.0, 4.0, 10.0, centered=(False, False, False)).translate((x, -1.0, 10.0)))
    case = case.cut(cq.Workplane("XY").box(3.0, 4.0, 40.0, centered=(False, False, False)).translate((x, D - 3.0, H - 60.0)))

IEC_CX, IEC_CZ = W * 0.28, 30.0
IEC_SPACE      = c14_cut(earth_up = True, proud = 1.5).translate((IEC_CX, D, IEC_CZ))
case           = case.cut(IEC_SPACE)

m.add("case", case, CASE, angular=CORNER_ANG)

for i, y in enumerate((1.0, D - 3.0)):
    m.add(f"grille_shadow_{i}",
          cq.Workplane("XY").box(BEZEL_X1 - BEZEL_X0 - 8.0, 0.5, 42.0 if i else 12.0, centered=(False, False, False))
            .translate((BEZEL_X0 + 4.0, y + (2.0 if i == 0 else 0.5), (H - 61.0) if i else 9.0)),
          DARK)

# ---------------------------------------------------------------- the front

BEZEL_FACE = POCKET - 0.5

m.add("bezel",
      cq.Workplane("XY").box(BEZEL_X1 - BEZEL_X0, 1.0, BEZEL_Z1 - BEZEL_Z0, centered=(False, False, False))
        .edges("|Y").fillet(3.0)
        .translate((BEZEL_X0, BEZEL_FACE, BEZEL_Z0)),
      BEZEL)

m.add("name_lettering", flat(glyphs("SIDER", 14.0), BEZEL_X0 + 40.0, BEZEL_Z1 - 20.0, BEZEL_FACE), LETTER)
m.add("maker_lettering", flat(glyphs("First Class Peripherals", 4.0, kind="regular"), BEZEL_X0 + 40.0, BEZEL_Z1 - 34.0, BEZEL_FACE),
      LETTER)
m.add("model_lettering", flat(glyphs("][", 8.0), BEZEL_X0 + 72.0, BEZEL_Z1 - 20.0, BEZEL_FACE), LETTER)

LAMP_CX, LAMP_CZ = BEZEL_X1 - 18.0, BEZEL_Z0 + 12.0

m.add("busy_lettering", flat(glyphs("BUSY", 3.0), LAMP_CX, LAMP_CZ + 7.0, BEZEL_FACE), LETTER)
m.add("lamp",
      cq.Workplane("XZ").circle(2.5).extrude(1.0).translate((LAMP_CX, BEZEL_FACE + 0.6, LAMP_CZ)),
      KD["drive_lamp"])

# ----------------------------------------------------------------- the back

c14(m, "iec", lambda solid: solid.translate((IEC_CX, D, IEC_CZ)), earth_up = True, proud = 1.5)

# The host cable's socket: a D shell and its insert.
DB_CX, DB_CZ = W * 0.68, 30.0
m.add("db_shell",
      cq.Workplane("XZ").rect(56.0, 13.0).extrude(-1.0).edges("|Y").fillet(1.0)
        .cut(cq.Workplane("XZ").rect(50.0, 9.0).extrude(-1.0))
        .translate((DB_CX, D, DB_CZ)),
      METAL)
m.add("db_insert", cq.Workplane("XZ").rect(49.0, 8.0).extrude(-0.6).translate((DB_CX, D - 0.8, DB_CZ)), INSERT)

# ------------------------------------------------------------- the anchors

m.add("front_anchor",
      cq.Workplane("XY").box(1.0, 1.0, 1.0).translate((W * 0.5, 10.0, H * 0.5)),
      KD["front_anchor"])

# ---------------------------------------------------------------- underside

FOOT_R, FOOT_H = 6.0, 3.0

for fx in (W * 0.12, W * 0.88):
    for fy in (D * 0.10, D * 0.90):
        m.add(f"foot_{fx:.0f}_{fy:.0f}",
              cq.Workplane("XY").cylinder(FOOT_H, FOOT_R, centered=(True, True, False))
                .translate((fx, fy, -FOOT_H)),
              RUBBER)


if __name__ == "__main__":
    out = os.path.dirname(os.path.abspath(__file__))
    nv, nt = m.emit(os.path.join(out, "Sider.mesh"),
                    os.path.join(out, "Sider.mtl"), "Sider.mtl")
    print(f"Sider (CAD): {nv} verts, {nt} tris")
