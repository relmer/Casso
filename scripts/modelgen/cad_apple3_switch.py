"""What an Apple /// Plus has and an Apple /// doesn't: its text interlace
switch, and the green "plus" on its front plate. Both are in the coordinates of
cad_apple3.py's machine, so the scene draws them with its transform.

From figure 3-3 of the Apple III Plus Owner's Guide: a small switch in a vent
of the base's left side, a little ahead of the cover's lowest corner, with a
light O and I plate under it. Pressed toward the keyboard it is on. The scene
moves the `interlace_lever` part between the two positions, and the click
target is round the parts whose names start with `interlace_`."""

import math
import os

import cadquery as cq

from cadkit import Model
import cad_wordmark

SIDE_X         = 0.0      # the base's left side
CENTER_Y       = 45.5     # from the bottom of the front face, back
WELL_W         = 19.0
WELL_Z0        = 23.0
WELL_Z1        = 32.0
PLATE_W        = 21.0
PLATE_Z0       = 10.0
PLATE_Z1       = 21.5
PLATE_PROUD    = 0.6
LEVER_W        = 7.0
LEVER_Z0       = 24.4
LEVER_Z1       = 30.6
LEVER_PROUD    = 5.0
MARK_OFFSET    = 5.0      # O and I, from the plate's middle
MARK_THICK     = 0.15

# The front face and its second plate, as in cad_apple3.py.
FACE_BOT_Z     = 44.8
FACE_TILT_DEG  = math.degrees(math.atan2(56.0, 149.1 - FACE_BOT_Z))
SLASHES_X      = 108.6 + 3.75
MARK_FOOT      = 19.9 + 8.2
MARK_K         = 1.2 / 30.0

BROWN    = (0.300, 0.250, 0.200)
GREEN    = (0.560, 0.760, 0.330)
WELL     = (0.055, 0.055, 0.062)
PLATE    = (0.840, 0.830, 0.790)
INK      = (0.200, 0.200, 0.210)
LEVER    = (0.560, 0.545, 0.510)


def side_box(y0, y1, z0, z1, proud, depth=0.5):
    """A box on the left side, `proud` millimeters out from it."""
    return (cq.Workplane("XY").box(proud + depth, y1 - y0, z1 - z0, centered=(False, False, False))
              .translate((SIDE_X - proud, y0, z0)))


def on_plate(wp, y):
    """Sets lettering on the second plate, its face at y, and leans it back with the front."""
    return (wp.translate((SLASHES_X, y, MARK_FOOT)).rotate((0, 0, 0), (1, 0, 0), -FACE_TILT_DEG)
              .translate((0.0, 0.0, FACE_BOT_Z)))


m = Model()

m.add("interlace_well", side_box(CENTER_Y - WELL_W * 0.5, CENTER_Y + WELL_W * 0.5, WELL_Z0, WELL_Z1, 0.2), WELL)
m.add("interlace_plate", side_box(CENTER_Y - PLATE_W * 0.5, CENTER_Y + PLATE_W * 0.5, PLATE_Z0, PLATE_Z1, PLATE_PROUD), PLATE)

# The machine's front is at the viewer's right, so the I, for on, is toward
# the keyboard.
mark_z = (PLATE_Z0 + PLATE_Z1) * 0.5
mark_x = SIDE_X - PLATE_PROUD - MARK_THICK

m.add("interlace_off_mark", cq.Workplane("YZ").center(CENTER_Y + MARK_OFFSET, mark_z).circle(2.6).circle(1.8)
                              .extrude(MARK_THICK + 0.1).translate((mark_x, 0.0, 0.0)), INK)
m.add("interlace_on_mark", cq.Workplane("YZ").center(CENTER_Y - MARK_OFFSET, mark_z).rect(0.9, 5.2)
                             .extrude(MARK_THICK + 0.1).translate((mark_x, 0.0, 0.0)), INK)

lever = side_box(CENTER_Y - LEVER_W * 0.5, CENTER_Y + LEVER_W * 0.5, LEVER_Z0, LEVER_Z1, LEVER_PROUD)
m.add("interlace_lever", lever.faces("<X").edges().fillet(1.2), LEVER)

m.add("plus_ground", on_plate(cad_wordmark.plus_ground(MARK_K, 0.3), -0.62), BROWN)
m.add("plus_word",   on_plate(cad_wordmark.plus(MARK_K, 0.5), -0.85), GREEN, tolerance=0.03)


if __name__ == "__main__":
    out = os.path.dirname(os.path.abspath(__file__))
    nv, nt = m.emit(os.path.join(out, "Apple3Switch.mesh"), os.path.join(out, "Apple3Switch.mtl"), "Apple3Switch.mtl")
    print(f"Apple3Switch (CAD): {nv} verts, {nt} tris")
