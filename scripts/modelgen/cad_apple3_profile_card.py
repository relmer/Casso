"""The back end of the Apple ///'s ProFile interface card, as it appears in a
slot opening at the back of the machine: a DB-25 socket on its side in a gold
flange, and the edge of the board beside it. It is in the coordinates of
cad_apple3.py's machine, in slot 4. The scene draws it once for each slot with
the card, SLOT_PITCH to the viewer's right for each lower slot.

From mon3-rear-on-a3-rr3504391.jpg, whose lot included a ProFile. Seen from
behind, slot 4 is the leftmost opening: the Apple III ProFile Owner's Manual
has it at the right looking in from the keyboard side. The photograph is
scaled by the flange, 53.04 mm long."""

import os

import cadquery as cq

from cad_dsub import (SIZES, FLANGE_R, FLANGE_T, INSERT_R, SHELL_OUT, SHELL_WALL, SOCKET_R, d_shape,
                      socket_positions)
from cadkit import Model

# The machine, as in cad_apple3.py.
W              = 444.5
D              = 282.2

SIZE           = "B"
FLANGE_H       = SIZES[SIZE][5]
CENTER_U       = 180.7    # the socket's middle, from the left edge seen from behind
CENTER_Z       = 96.3
FACE_Y         = D - 16.0 # the flange's back; the ribs' faces are at D - 4
SLOT_PITCH     = 25.55    # DeskCardConnector.h has the same figure

BOARD_U        = 188.4
BOARD_T        = 1.6
BOARD_Z0       = 43.4
BOARD_Z1       = 121.0
BOARD_DEEP     = 13.0

SCREW_R        = 2.7
SCREW_T        = 1.4
SCREW_SLOT     = 0.7

GOLD           = (0.730, 0.620, 0.360)    # yellow chromate
BRASS          = (0.560, 0.470, 0.290)
INSERT         = (0.090, 0.088, 0.088)
HOLE           = (0.030, 0.030, 0.032)
BOARD          = (0.070, 0.130, 0.090)


def place(wp):
    """Turns the socket on its side, the longer row to the viewer's left."""
    return wp.rotate((0, 0, 0), (0, 1, 0), 90.0).translate((W - CENTER_U, FACE_Y, CENTER_Z))


def screw(x):
    head = cq.Workplane("XZ").circle(SCREW_R).extrude(-SCREW_T)
    cut  = cq.Workplane("XY").box(SCREW_R * 3.0, 1.0, SCREW_SLOT, centered=(True, False, True))

    return head.cut(cut.translate((0.0, SCREW_T - 0.6, 0.0)).rotate((0, 0, 0), (0, 1, 0), 90.0)).translate((x, FLANGE_T, 0.0))


_, flange_w, holes, top, _, _ = SIZES[SIZE]

flange = (cq.Workplane("XY").box(flange_w, FLANGE_T, FLANGE_H, centered=(True, False, True))
          .edges("|Y").fillet(FLANGE_R))
shell  = (d_shape(top, INSERT_R + SHELL_WALL, FLANGE_T, FLANGE_T + SHELL_OUT)
          .cut(d_shape(top, INSERT_R, FLANGE_T - 0.3, FLANGE_T + SHELL_OUT + 1.0)))
insert = d_shape(top, INSERT_R, FLANGE_T + 0.8, FLANGE_T + SHELL_OUT - 0.6)

for hole_x, hole_z in socket_positions(SIZE):
    insert = insert.cut(cq.Workplane("XZ").circle(SOCKET_R).extrude(-SHELL_OUT - 1.0)
                        .translate((hole_x, FLANGE_T + 0.2, hole_z)))

m = Model()

m.add("card_flange", place(flange), GOLD)
m.add("card_shell",  place(shell), GOLD)
m.add("card_insert", place(insert), INSERT)
m.add("card_holes",  place(d_shape(top, INSERT_R - 0.1, FLANGE_T, FLANGE_T + 0.8)), HOLE)

for i, side in enumerate((-1, 1)):
    m.add(f"card_screw_{i}", place(screw(side * holes * 0.5)), BRASS)

m.add("card_board", cq.Workplane("XY").box(BOARD_T, BOARD_DEEP, BOARD_Z1 - BOARD_Z0, centered=(True, False, False))
                      .translate((W - BOARD_U, FACE_Y - BOARD_DEEP + 1.0, BOARD_Z0)), BOARD)


if __name__ == "__main__":
    out = os.path.dirname(os.path.abspath(__file__))
    nv, nt = m.emit(os.path.join(out, "Apple3ProFileCard.mesh"), os.path.join(out, "Apple3ProFileCard.mtl"), "Apple3ProFileCard.mtl")
    print(f"Apple3ProFileCard (CAD): {nv} verts, {nt} tris")

    for part in m.parts:
        bb = part.solid.val().BoundingBox()
        print(f"  {part.name:14s} u {W - bb.xmax:6.1f}..{W - bb.xmin:6.1f}  y {bb.ymin:6.1f}..{bb.ymax:6.1f}  z {bb.zmin:6.1f}..{bb.zmax:6.1f}  valid {part.solid.val().isValid()}")
