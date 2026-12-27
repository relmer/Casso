"""The Apple Monitor /// (A3M0039), as a solid model. 436.6 mm wide, 269.9
high and 317.5 deep (the owner's manual, p. 6). X right, Y back, Z up; the
bottom edge of the front face is at y = 0 and the bottom of the feet is at z = 0.

MODELED FROM ITS DESIGN PATENT AND PHOTOGRAPHS. Resources/Models/Monitor3/
README.md has the list of them and what was measured from each.

The case is a cream shell, open at the back, whose front face leans back and
whose sides lean in toward the top. A dark plate is set into the front: the
tube at the left, at the bottom of a deep funnel, and at the right the logo
plates over two pockets, one with the contrast knob and one with the power
lamp and switch. The back is one brown molding, with vents and a hand grip
along its top, the tapered housing of the tube's neck, and a row of three
pockets for the video input and the controls.

THE GLASS AND ITS SKIRT ARE NOT TILTED HERE. The scene finds the tube's
sphere from a sheet that faces straight forward, and turns it by the angle of
the `rest_tilt_anchor` triangle: the lowest corner is the pivot, and the edge
from there to the highest corner leans as the face does. All other parts have
the lean in their geometry.
"""

import math
import os

import cadquery as cq

from cadkit import KD, Model, round_rect_wire, sag_sheet, tube_skirt
from cad_badge import badge, badge_ink

# ---------------------------------------------------------------- dimensions
#
# Overall sizes are the manual's. The side profile is from the patent's
# Fig. 4, scaled to them, and the back from Fig. 5 and the rear photograph.
W          = 436.6
TOP        = 269.9
D          = 317.5

FOOT_H     = 11.0
TIP_Z      = 27.0         # the front face's bottom edge, at y = 0
SHELL_BOT  = 180.0        # the shell's back edge at the bottom and the top
SHELL_TOP  = 165.0
SHELL_BACK_Z = 264.0      # its top is lower at the back
BACK_BOT   = 213.0        # the back molding's rear face at the bottom and the top
BACK_TOP   = 199.5
BACK_TOP_Z = 256.0
TAPER      = 8.5          # how far each side leans in from the bottom to the top

FACE_TILT_DEG = 4.0
TOP_R      = 14.0         # the face into the top
SIDE_R     = 4.0          # the shell's other outside edges

# The front, from the museum's front photograph, in millimeters across the
# case at its middle and up the face.
PLATE_MARGIN = 17.4       # the shell's rim beside the dark plate
PLATE_Z0, PLATE_Z1 = 41.0, 248.6
PLATE_SET  = 2.5          # the plate behind the rim
PLATE_D    = 60.0

# The funnel's front edge and the tube's mouth. The glass has the emulator
# picture's proportions, 35:24, at the width of the real tube's opening.
FUN_X0, FUN_X1 = 34.9, 313.3
FUN_Z0, FUN_Z1 = 49.4, 240.5
GLASS_W    = 246.8
GLASS_H    = GLASS_W * 192.0 / 280.0
GLASS_CX   = 174.5
GLASS_CZ   = 143.5
FUNNEL_D   = 24.0
MOUTH_LAP  = 0.5          # how far the mouth overlaps the glass
MOUTH_R    = 12.5
GLASS_SET  = 4.5          # the glass's corners behind the mouth
FACE_R     = 0.96 * 1.767 * math.hypot(GLASS_W, GLASS_H)

# The logo plates and the pockets under them.
APPLE_X0, APPLE_X1 = 316.7, 334.1
NAME_X0, NAME_X1   = 336.9, 400.7
LOGO_Z0, LOGO_Z1   = 120.5, 136.2
POCKETS            = ((316.7, 358.0), (359.6, 400.7))
POCKET_Z0, POCKET_Z1 = 48.7, 117.7
POCKET_D           = 13.0
KNOB_X, KNOB_Z     = 335.2, 81.0
SWITCH_X, SWITCH_Z = 377.8, 80.9
LAMP_X, LAMP_Z     = 377.8, 105.7

CASE     = (0.905, 0.840, 0.700)    # the Apple ///'s cream
BROWN    = (0.300, 0.250, 0.200)    # its brown
BROWN_DK = (0.235, 0.195, 0.158)    # the logo plates
CAVITY   = (0.060, 0.055, 0.050)
BLACK    = (0.070, 0.070, 0.075)
SLOT_DK  = (0.055, 0.050, 0.045)
WHITE    = (0.920, 0.920, 0.900)
LABEL    = (0.790, 0.785, 0.765)
METAL    = (0.620, 0.625, 0.635)
RUBBER   = (0.120, 0.110, 0.100)
LEGEND   = (0.450, 0.390, 0.320)
LAMP_RED = (0.560, 0.110, 0.090)

FONT_BOLD   = r"C:\Windows\Fonts\GOTHICB.TTF"
FONT_LEGEND = r"C:\Windows\Fonts\GOTHIC.TTF"
FONT_SLASH  = r"C:\Windows\Fonts\arialbi.ttf"

CORNER_ANG  = 0.14


def box(x0, y0, z0, x1, y1, z1):
    return (cq.Workplane("XY")
              .box(x1 - x0, y1 - y0, z1 - z0, centered=(False, False, False))
              .translate((x0, y0, z0)))


def rear_box(u0, z0, u1, z1, y0, y1):
    """A box given from behind: u is from the left as seen there."""
    return box(W - u1, y0, z0, W - u0, y1, z1)


def on_face(wp):
    """Leans a part built against an upright face at y = 0 back with the front."""
    return wp.rotate((0, 0, TIP_Z), (1, 0, TIP_Z), -FACE_TILT_DEG)


def on_back(wp):
    """Leans a part built against an upright plane at BACK_BOT with the back."""
    lean = math.degrees(math.atan2(BACK_BOT - BACK_TOP, BACK_TOP_Z - FOOT_H))

    return wp.rotate((0, BACK_BOT, FOOT_H), (1, BACK_BOT, FOOT_H), lean)


def side_x(z):
    """How far the side has leaned in at a height."""
    return TAPER * (z - FOOT_H) / (TOP - FOOT_H)


def trapezoid(margin, z0, z1, y0, y1):
    """A block through the front whose sides lean as the case's do."""
    a, b = side_x(z0) + margin, side_x(z1) + margin

    return (cq.Workplane("XZ")
              .polyline([(a, z0), (W - a, z0), (W - b, z1), (b, z1)]).close()
              .extrude(-(y1 - y0)).translate((0.0, y0, 0.0)))


def side_profile(points):
    return cq.Workplane("YZ").polyline(points).close().extrude(W)


def text(string, size, x, z, y0, font, width=0.0):
    """Flat text facing the front, centered at (x, z), its face at y0."""
    def make(s):
        return cq.Workplane("XZ").text(string, s, 0.3, fontPath=font, halign="center", valign="center")

    wp = make(size)
    bb = wp.val().BoundingBox()

    if width > 0.0:
        wp = make(size * width / (bb.xmax - bb.xmin))
        bb = wp.val().BoundingBox()

    return wp.translate((x - (bb.xmin + bb.xmax) * 0.5, y0 - bb.ymin, z - (bb.zmin + bb.zmax) * 0.5))


m = Model()

# --------------------------------------------------------------------- shell

lean  = math.tan(math.radians(FACE_TILT_DEG))
outer = side_profile([(0.0, TIP_Z), (7.0, 20.0), (47.0, FOOT_H), (SHELL_BOT, FOOT_H),
                      (SHELL_TOP + 0.6, TOP - 15.0), (SHELL_TOP - 8.0, SHELL_BACK_Z), ((TOP - TIP_Z) * lean, TOP)])
outer = outer.edges(cq.selectors.BoxSelector((-1.0, (TOP - TIP_Z) * lean - 1.0, TOP - 1.0), (W + 1.0, (TOP - TIP_Z) * lean + 1.0, TOP + 1.0))).fillet(TOP_R)
outer = outer.edges(cq.selectors.BoxSelector((-1.0, -1.0, TIP_Z - 1.0), (W + 1.0, 1.0, TIP_Z + 1.0))).fillet(3.0)
outer = outer.intersect(trapezoid(0.0, FOOT_H - 1.0, TOP + 1.0, -5.0, SHELL_BOT + 5.0))

# The long edges round each side: all but those at the shell's open back.
outer = outer.faces("<X or >X").edges(cq.selectors.BoxSelector((-1.0, -5.0, 0.0), (W + 1.0, SHELL_TOP - 9.0, TOP + 5.0), boundingbox=False)).fillet(SIDE_R)

shell = outer.cut(on_face(trapezoid(PLATE_MARGIN, PLATE_Z0, PLATE_Z1, -20.0, 70.0).edges("|Y").fillet(3.0)))
inner = trapezoid(5.0, FOOT_H + 4.0, 250.0, 60.0, SHELL_BOT + 10.0)
shell = shell.cut(inner)
m.add("case", shell, CASE, angular=CORNER_ANG)

# ------------------------------------------------------------ the dark plate

plate = trapezoid(PLATE_MARGIN + 0.7, PLATE_Z0 + 0.7, PLATE_Z1 - 0.7, PLATE_SET, PLATE_SET + PLATE_D)
plate = plate.edges("|Y").fillet(2.4).faces("<Y").edges().fillet(0.8)

GX0, GX1 = GLASS_CX - GLASS_W * 0.5, GLASS_CX + GLASS_W * 0.5
GZ0, GZ1 = GLASS_CZ - GLASS_H * 0.5, GLASS_CZ + GLASS_H * 0.5
MX0, MX1 = GX0 + MOUTH_LAP, GX1 - MOUTH_LAP
MZ0, MZ1 = GZ0 + MOUTH_LAP, GZ1 - MOUTH_LAP
MOUTH_Y  = PLATE_SET + FUNNEL_D

# The funnel's walls are flat and meet at raked corners, which close to a
# rounded opening at the tube.
funnel = cq.Solid.makeLoft([
    round_rect_wire(PLATE_SET - 0.01, FUN_X0, FUN_X1, FUN_Z0, FUN_Z1, 2.0),
    round_rect_wire(MOUTH_Y,          MX0,    MX1,    MZ0,    MZ1,    MOUTH_R),
], True)
plate  = plate.cut(cq.Workplane(obj=funnel))
plate  = plate.cut(cq.Workplane(obj=cq.Solid.makeLoft([
    round_rect_wire(MOUTH_Y - 0.01,   MX0, MX1, MZ0, MZ1, MOUTH_R),
    round_rect_wire(MOUTH_Y + PLATE_D, MX0, MX1, MZ0, MZ1, MOUTH_R),
], True)))

# Each pocket has an upright floor that curves forward to the plate at the
# bottom.
RAMP_R = 19.0

for x0, x1 in POCKETS:
    side = (cq.Workplane("YZ")
              .moveTo(PLATE_SET - 1.0, POCKET_Z0).lineTo(PLATE_SET, POCKET_Z0)
              .threePointArc((PLATE_SET + POCKET_D * 0.62, POCKET_Z0 + RAMP_R * 0.36), (PLATE_SET + POCKET_D, POCKET_Z0 + RAMP_R))
              .lineTo(PLATE_SET + POCKET_D, POCKET_Z1).lineTo(PLATE_SET - 1.0, POCKET_Z1).close()
              .extrude(x1 - x0).translate((x0, 0.0, 0.0)))
    side = side.edges("|Y").fillet(2.0)
    plate = plate.cut(side)

for x0, x1 in ((APPLE_X0, APPLE_X1), (NAME_X0, NAME_X1)):
    plate = plate.cut(box(x0 - 0.7, PLATE_SET - 1.0, LOGO_Z0 - 0.7, x1 + 0.7, PLATE_SET + 1.2, LOGO_Z1 + 0.7))

m.add("faceplate", on_face(plate), BROWN, angular=CORNER_ANG)

# A dark box behind the plate closes the shell where the gap round the plate
# opens into it.
m.add("cavity", on_face(trapezoid(PLATE_MARGIN - 1.5, PLATE_Z0 - 1.5, PLATE_Z1 + 1.5, PLATE_SET + 14.0, PLATE_SET + PLATE_D - 1.0)
                          .cut(trapezoid(PLATE_MARGIN + 1.5, PLATE_Z0 + 1.5, PLATE_Z1 - 1.5, 0.0, 90.0))), CAVITY)

# ------------------------------------------------------------------ the tube

HALF_DIAG = math.hypot(GLASS_W, GLASS_H) * 0.5
GLASS_Y   = MOUTH_Y + GLASS_SET

m.add_triangles("glass", sag_sheet(GX0, GX1, GZ0, GZ1, front_y=GLASS_Y, radius_scale=FACE_R / HALF_DIAG), KD["glass"])
m.add_triangles("tube_skirt", tube_skirt(GX0, GX1, GZ0, GZ1, GLASS_Y, FACE_R, MOUTH_Y + 0.2), CAVITY)

PIVOT_LEN = 100.0
TILT      = math.radians(FACE_TILT_DEG)
m.add_triangles("rest_tilt_anchor",
                [((W * 0.5,       0.0,                        TIP_Z),
                  (W * 0.5 + 1.0, 0.0,                        TIP_Z),
                  (W * 0.5,       PIVOT_LEN * math.sin(TILT), TIP_Z + PIVOT_LEN * math.cos(TILT)))],
                KD["front_anchor"])

# ------------------------------------------------------------- the logo plates

for name, x0, x1 in (("logo_plate", APPLE_X0, APPLE_X1), ("name_plate", NAME_X0, NAME_X1)):
    m.add(name, on_face(box(x0, PLATE_SET + 0.3, LOGO_Z0, x1, PLATE_SET + 1.3, LOGO_Z1)), BROWN_DK)

LOGO_Y        = PLATE_SET + 0.05
MARK_H        = 14.0
ix, iz, iw, ih = badge_ink(MARK_H)
mark          = Model()
badge(mark, (APPLE_X0 + APPLE_X1 - iw) * 0.5 - ix, (LOGO_Z0 + LOGO_Z1 - ih) * 0.5 - iz, MARK_H, y=LOGO_Y)

for part in mark.parts:
    m.add(part.name, on_face(part.solid), part.color)

NAME_Z = (LOGO_Z0 + LOGO_Z1) * 0.5
m.add("name_word",    on_face(text("monitor", 8.0, NAME_X0 + 24.5, NAME_Z, LOGO_Y, FONT_BOLD, 37.0)), WHITE, tolerance=0.05)
m.add("name_slashes", on_face(text("///",     8.0, NAME_X1 - 12.0, NAME_Z, LOGO_Y, FONT_SLASH, 13.0)), WHITE, tolerance=0.05)

# --------------------------------------------------------- knob, switch, lamp

FLOOR = PLATE_SET + POCKET_D

knob = (cq.Workplane("XZ").center(KNOB_X, KNOB_Z).circle(6.6).extrude(13.0).faces("<Y").edges().fillet(1.4)
          .translate((0.0, FLOOR, 0.0)))
m.add("contrast_knob", on_face(knob), BLACK, angular=CORNER_ANG)

frame = box(SWITCH_X - 4.4, FLOOR - 1.2, SWITCH_Z - 12.6, SWITCH_X + 4.4, FLOOR + 1.0, SWITCH_Z + 12.6)
m.add("switch_frame", on_face(frame), BLACK)

# The switch is on: its top is pressed in and its bottom stands out.
rocker = (cq.Workplane("YZ").polyline([(FLOOR, SWITCH_Z - 11.0), (FLOOR - 7.5, SWITCH_Z - 8.0), (FLOOR - 3.2, SWITCH_Z + 1.0),
                                       (FLOOR - 1.8, SWITCH_Z + 11.0), (FLOOR, SWITCH_Z + 11.0)]).close()
            .extrude(6.4).translate((SWITCH_X - 3.2, 0.0, 0.0)))
m.add("switch_rocker", on_face(rocker), (0.045, 0.045, 0.050))

m.add("lamp_frame", on_face(box(LAMP_X - 3.6, FLOOR - 0.4, LAMP_Z - 2.5, LAMP_X + 3.6, FLOOR + 0.5, LAMP_Z + 2.5)), BLACK)
m.add("lamp",       on_face(box(LAMP_X - 2.9, FLOOR - 0.7, LAMP_Z - 1.8, LAMP_X + 2.9, FLOOR + 0.2, LAMP_Z + 1.8)), LAMP_RED)

for name, word, x, z, wide in (("contrast", "CONTRAST", KNOB_X, 96.6, 26.0), ("on", "ON", SWITCH_X, 97.6, 6.6), ("off", "OFF", SWITCH_X, 64.0, 8.6)):
    m.add(f"legend_{name}", on_face(text(word, 4.0, x, z, FLOOR - 0.15, FONT_LEGEND, wide)), LEGEND, tolerance=0.05)

# ---------------------------------------------------------- the back molding

back = side_profile([(SHELL_TOP - 30.0, FOOT_H + 0.6), (BACK_BOT, FOOT_H + 0.6), (BACK_TOP, BACK_TOP_Z), (SHELL_TOP - 30.0, BACK_TOP_Z)])
back = back.intersect(trapezoid(4.5, FOOT_H, BACK_TOP_Z + 1.0, 100.0, BACK_BOT + 5.0))
back = back.edges(cq.selectors.BoxSelector((-1.0, BACK_TOP - 3.0, FOOT_H + 5.0), (W + 1.0, BACK_BOT + 3.0, BACK_TOP_Z - 5.0))).fillet(16.0)
back = back.faces(">Z").edges(">Y").fillet(5.0)

# The hand grip, a notch in the top edge, off center.
GRIP_U0, GRIP_U1 = 147.0, 283.0
back = back.cut(rear_box(GRIP_U0, 220.0, GRIP_U1, BACK_TOP_Z + 5.0, 176.0, 240.0))

# Vents along the top to each side of the grip, and in the grip's floor.
SLOT_W, SLOT_PITCH = 3.0, 6.1
slots = []

for u0, u1 in ((38.0, 139.0), (292.0, 393.0)):
    u = u0
    while u + SLOT_W <= u1:
        for z0, z1 in ((213.0, 231.0), (235.0, 262.0)):
            slots.append(rear_box(u, z0, u + SLOT_W, z1, 183.0, 240.0).val())
        u += SLOT_PITCH

for u0, u1 in ((154.0, 200.0), (230.0, 276.0)):
    u = u0
    while u + SLOT_W <= u1:
        slots.append(rear_box(u, 213.0, u + SLOT_W, 222.0, 181.0, 240.0).val())
        u += SLOT_PITCH

slots = cq.Workplane(obj=cq.Compound.makeCompound(slots))
back  = back.cut(slots)

# The row of three pockets for the controls.
CTRL_Z0, CTRL_Z1 = 27.0, 61.0
CTRLS            = ((28.0, 147.0), (152.0, 266.0), (273.0, 392.0))
CTRL_D           = 7.0

for u0, u1 in CTRLS:
    back = back.cut(on_back(rear_box(u0, CTRL_Z0, u1, CTRL_Z1, BACK_BOT - CTRL_D, BACK_BOT + 20.0)
                              .edges("|Y").fillet(2.0)))

# The housing of the tube's neck: four tapered sides to a flat end.
NECK_U0, NECK_U1, NECK_Z0, NECK_Z1 = 160.0, 358.0, 80.0, 200.0
END_U0,  END_U1,  END_Z0,  END_Z1  = 188.0, 332.0, 102.0, 181.0
NECK_Y = 196.0

neck = cq.Workplane(obj=cq.Solid.makeLoft([
    round_rect_wire(NECK_Y, W - NECK_U1, W - NECK_U0, NECK_Z0, NECK_Z1, 11.0),
    round_rect_wire(D,      W - END_U1,  W - END_U0,  END_Z0,  END_Z1,  7.0),
], True)).faces(">Y").edges().fillet(3.0)
back = back.union(neck)
m.add("back", back, BROWN, angular=CORNER_ANG)

# What the vents and the grip open onto.
m.add("vent_back", rear_box(30.0, 205.0, 400.0, 250.0, 150.0, 178.0).union(rear_box(30.0, 205.0, 145.0, 250.0, 150.0, 181.5))
                     .union(rear_box(288.0, 205.0, 400.0, 250.0, 150.0, 181.5)), SLOT_DK)

m.add("neck_label", rear_box(205.0, 112.0, 315.0, 170.0, D - 0.2, D + 0.3), LABEL)

CTRL_Y = BACK_BOT - CTRL_D


def control(name, u, r, length, color, bore=0.0):
    solid = cq.Workplane("XZ").center(W - u, 41.0).circle(r).extrude(-length).translate((0.0, CTRL_Y, 0.0))

    if bore > 0.0:
        solid = solid.cut(cq.Workplane("XZ").center(W - u, 41.0).circle(bore).extrude(-length - 1.0).translate((0.0, CTRL_Y + 1.0, 0.0)))

    m.add(name, on_back(solid), color, angular=CORNER_ANG)


m.add("input_plate", on_back(rear_box(38.0, 30.0, 100.0, 58.0, CTRL_Y - 0.5, CTRL_Y + 1.5)), BROWN_DK)
control("cord_relief",     58.0, 4.5, 9.0, BLACK)
control("video_input",     87.0, 5.0, 6.5, METAL, 3.4)
control("video_input_pin", 87.0, 1.2, 5.5, METAL)
control("vertical_size",   194.0, 5.0, 13.0, BLACK)
control("vertical_hold",   224.0, 5.0, 13.0, BLACK)
control("brightness",      306.0, 5.0, 13.0, BLACK)
m.add("caution_label", on_back(rear_box(338.0, 29.0, 390.0, 59.0, CTRL_Y - 0.3, CTRL_Y + 0.3)), LABEL)

# ---------------------------------------------------------------------- feet

FEET_X = (12.0, W - 28.0)
FEET_Y = (54.0, 170.0)

for i, fx in enumerate(FEET_X):
    for j, fy in enumerate(FEET_Y):
        foot = box(fx, fy, 0.0, fx + 16.0, fy + 17.0, FOOT_H + 1.0).edges("|Z").fillet(1.5)
        m.add(f"foot_{i}{j}", foot, RUBBER)


if __name__ == "__main__":
    out = os.path.dirname(os.path.abspath(__file__))
    nv, nt = m.emit(os.path.join(out, "Monitor3.mesh"), os.path.join(out, "Monitor3.mtl"), "Monitor3.mtl")
    print(f"Monitor3 (CAD): {nv} verts, {nt} tris")
    print(f"  glass {GLASS_W:.1f} x {GLASS_H:.1f} mm")
