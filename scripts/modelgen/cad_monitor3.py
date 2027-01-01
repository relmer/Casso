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
import cad_wordmark

# ---------------------------------------------------------------- dimensions
#
# Overall sizes are the manual's. The side profile is from the patent's
# Fig. 4, scaled to them, and the back from Fig. 5 and the rear photograph.
W          = 436.6
TOP        = 269.9
D          = 317.5

FOOT_H     = 7.5
TIP_Z      = 21.0         # the front face's bottom edge, at y = 0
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
SHADE    = (0.150, 0.122, 0.096)    # the shadow beside molded lettering
EDGE     = (0.460, 0.390, 0.320)    # and the light on its upper edges
CAVITY   = (0.060, 0.055, 0.050)
BLACK    = (0.070, 0.070, 0.075)
SLOT_DK  = (0.055, 0.050, 0.045)
WHITE    = (0.920, 0.920, 0.900)
LABEL    = (0.790, 0.785, 0.765)
METAL    = (0.620, 0.625, 0.635)
RUBBER   = (0.120, 0.110, 0.100)
SCREW_DK = (0.190, 0.185, 0.180)
INK      = (0.085, 0.085, 0.085)
LAMP_RED = (0.560, 0.110, 0.090)

FONT_BOLD   = r"C:\Windows\Fonts\GOTHICB.TTF"
FONT_PRINT  = r"C:\Windows\Fonts\GOTHIC.TTF"
FONT_NARROW = r"C:\Windows\Fonts\ARIALNB.TTF"
FONT_STAMP  = r"C:\Windows\Fonts\times.ttf"

RELIEF      = 0.6         # how far the molded lettering is raised
EDGE_OFF    = 0.16        # the light edge at its upper left
SHADE_OFF   = 0.32        # a shadow beside it, too fine for the scene to cast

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


def text(string, size, x, z, y0, font, width=0.0, thick=0.3):
    """Text facing the front, centered at (x, z), its face at y0."""
    def make(s):
        return cq.Workplane("XZ").text(string, s, thick, fontPath=font, halign="center", valign="center")

    wp = make(size)
    bb = wp.val().BoundingBox()

    if width > 0.0:
        wp = make(size * width / (bb.xmax - bb.xmin))
        bb = wp.val().BoundingBox()

    return wp.translate((x - (bb.xmin + bb.xmax) * 0.5, y0 - bb.ymin, z - (bb.zmin + bb.zmax) * 0.5))


m = Model()

# --------------------------------------------------------------------- shell

lean  = math.tan(math.radians(FACE_TILT_DEG))
outer = side_profile([(0.0, TIP_Z), (7.0, FOOT_H + 6.5), (47.0, FOOT_H), (SHELL_BOT, FOOT_H),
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
RAMP_R = 14.0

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

# "monitor ///", from the straight-on photograph of the plate: 52.3 mm long, a
# little left of the middle and above it.
NAME_K     = 52.3 / (cad_wordmark.MONITOR_SLASHES_X + cad_wordmark.MONITOR_SLASHES_W)
NAME_LEFT  = NAME_X0 + 5.7
NAME_FOOT  = LOGO_Z0 + 5.3
NAME_THICK = 0.6
NAME_Y     = PLATE_SET + 0.35 - NAME_THICK

m.add("name_word",    on_face(cad_wordmark.monitor(NAME_K, NAME_THICK).translate((NAME_LEFT, NAME_Y, NAME_FOOT))),
      WHITE, tolerance=0.05)
m.add("name_slashes", on_face(cad_wordmark.monitor_slashes(NAME_K, NAME_THICK)
                                .translate((NAME_LEFT + cad_wordmark.MONITOR_SLASHES_X * NAME_K, NAME_Y, NAME_FOOT))),
      WHITE, tolerance=0.05)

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

# Molded into the pockets' floors, so they are the plate's plastic.
for name, word, x, z, wide in (("contrast", "CONTRAST", KNOB_X, 96.6, 26.0), ("on", "ON", SWITCH_X, 97.6, 6.6), ("off", "OFF", SWITCH_X, 65.2, 8.6)):
    m.add(f"legend_{name}", on_face(text(word, 4.0, x, z, FLOOR - RELIEF, FONT_BOLD, wide, RELIEF + 0.2)), BROWN, tolerance=0.05)
    m.add(f"legend_{name}_shade", on_face(text(word, 4.0, x + SHADE_OFF, z - SHADE_OFF, FLOOR - 0.1, FONT_BOLD, wide)), SHADE, tolerance=0.05)
    m.add(f"legend_{name}_edge", on_face(text(word, 4.0, x - EDGE_OFF, z + EDGE_OFF, FLOOR - RELIEF + 0.1, FONT_BOLD, wide, RELIEF)), EDGE, tolerance=0.05)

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
CTRL_Z0, CTRL_Z1 = 25.0, 64.0
CTRLS            = ((28.0, 148.0), (154.0, 270.0), (277.0, 408.0))
CTRL_D           = 7.0

for u0, u1 in CTRLS:
    back = back.cut(on_back(rear_box(u0, CTRL_Z0, u1, CTRL_Z1, BACK_BOT - CTRL_D, BACK_BOT + 20.0)
                              .edges("|Y").fillet(2.0)))

# The housing of the tube's neck: four tapered sides to a flat end. Its
# underside is nearly level, just above the pockets, and its top slopes down.
NECK_U0, NECK_U1, NECK_Z0, NECK_Z1 = 160.0, 358.0, 68.0, 184.0
END_U0,  END_U1,  END_Z0,  END_Z1  = 188.0, 332.0, 72.0, 138.5
NECK_Y = 196.0

neck = cq.Workplane(obj=cq.Solid.makeLoft([
    round_rect_wire(NECK_Y, W - NECK_U1, W - NECK_U0, NECK_Z0, NECK_Z1, 11.0),
    round_rect_wire(D,      W - END_U1,  W - END_U0,  END_Z0,  END_Z1,  7.0),
], True)).faces(">Y").edges().fillet(3.0)
back = back.union(neck)

# The end's shallow recess for the label, with an upright rib near each end.
# Positions on it are the pixels of mon3-neck-label-owner.webp, x from the
# left as seen from behind and y down.
END_K      = (END_U1 - END_U0) / 1895.0
END_SET    = 1.2


def end_u(px):
    return END_U0 + (px - 50.0) * END_K


def end_z(py):
    return END_Z1 - (py - 70.0) * END_K


back = back.cut(rear_box(end_u(108.0), end_z(885.0), end_u(1882.0), end_z(140.0), D - END_SET, D + 1.0).edges("|Y").fillet(1.5))

for px in (262.0, 1712.0):
    back = back.union(rear_box(end_u(px) - 1.1, end_z(886.0), end_u(px) + 1.1, end_z(139.0), D - END_SET - 0.5, D - 0.2))

m.add("back", back, BROWN, angular=CORNER_ANG)

# What the vents and the grip open onto.
m.add("vent_back", rear_box(30.0, 205.0, 400.0, 250.0, 150.0, 178.0).union(rear_box(30.0, 205.0, 145.0, 250.0, 150.0, 181.5))
                     .union(rear_box(288.0, 205.0, 400.0, 250.0, 150.0, 181.5)), SLOT_DK)

# ---------------------------------------------------- the labels on the back

CTRL_Y = BACK_BOT - CTRL_D


def seen_from_behind(wp, y):
    """Turns a part drawn left to right, from y = 0 back, to face the back
    with its rear at `y`."""
    return wp.mirror("YZ").translate((W, y, 0.0))


def printed(string, x0, x1, top, font, high=0.0):
    """A line of print from x0 to x1 with its capitals' tops at `top`, and
    `high` tall if that isn't what the width makes it. Only its face: ink has
    no sides."""
    wp = cq.Workplane("XZ").text(string, 10.0, -0.1, fontPath=font, halign="left", valign="bottom")
    bb = wp.val().BoundingBox()
    k  = (x1 - x0) / (bb.xmax - bb.xmin)
    kz = high / (bb.zmax - bb.zmin) if high > 0.0 else k
    s  = wp.val().transformGeometry(cq.Matrix([[k,   0.0, 0.0, x0 - bb.xmin * k],
                                               [0.0, 1.0, 0.0, 0.0],
                                               [0.0, 0.0, kz,  top - bb.zmax * kz]]))

    return s


def ink(solids, y):
    """Print facing the back at depth y."""
    wp    = seen_from_behind(cq.Workplane(obj=cq.Compound.makeCompound(solids)), y)
    faces = [f for f in wp.val().Faces() if f.normalAt().y > 0.99 and f.Center().y > y - 0.05 + 0.1]

    return cq.Workplane(obj=cq.Compound.makeCompound(faces))


def flat(x0, z0, x1, z1):
    return box(x0, 0.0, z0, x1, 0.1, z1)


LABEL_Y = D - END_SET + 0.3
m.add("neck_recess", rear_box(end_u(108.0), end_z(885.0), end_u(1882.0), end_z(140.0), D - END_SET - 0.3, D - END_SET + 0.05)
                       .edges("|Y").fillet(1.5), BROWN_DK)
m.add("neck_label", rear_box(end_u(290.0), end_z(855.0), end_u(1678.0), end_z(160.0), D - END_SET - 0.2, LABEL_Y)
                      .edges("|Y").fillet(0.8), LABEL)

lines = []

for string, x0, x1, top, font in (
        ("APPLE COMPUTER, INC.",             444.0,  848.0, 283.0, FONT_PRINT),
        ("10260 BANDLEY DRIVE",              446.0,  822.0, 322.0, FONT_PRINT),
        ("CUPERTINO, CA 95014",              444.0,  826.0, 359.0, FONT_PRINT),
        ("MODEL NO. A3M0039",                452.0, 1017.0, 402.0, FONT_PRINT),
        ("SERIAL NO.",                       453.0,  733.0, 504.0, FONT_PRINT),
        ("Y1L",                              813.0,  914.0, 482.0, FONT_STAMP),
        ("018898",                          1005.0, 1247.0, 485.0, FONT_STAMP),
        ("RATING: 120 VAC, 60 Hz, 0.3A",     455.0, 1226.0, 574.0, FONT_PRINT),
        ("MANUFACTURED:",                    457.0,  895.0, 655.0, FONT_PRINT),
        ("DECEMBER",                        1176.0, 1376.0, 678.0, FONT_NARROW),
        ("1981",                            1420.0, 1530.0, 673.0, FONT_NARROW),
        ("MADE FOR APPLE COMPUTER, INC. BY", 458.0, 1108.0, 710.0, FONT_PRINT),
        ("HITACHI, LTD.",                    458.0,  676.0, 750.0, FONT_PRINT),
        ("MADE IN JAPAN",                    459.0,  728.0, 789.0, FONT_PRINT),
        ("FCC ID :",                        1138.0, 1290.0, 213.0, FONT_PRINT),
        ("ABL9671200D",                     1322.0, 1538.0, 208.0, FONT_PRINT),
        ("APPLE",                           1140.0, 1230.0, 255.0, FONT_PRINT),
        ("MONITOR III",                     1285.0, 1500.0, 251.0, FONT_PRINT),
        ("MADE",                            1140.0, 1235.0, 295.0, FONT_PRINT),
        ("IN",                              1285.0, 1315.0, 293.0, FONT_PRINT),
        ("JAPAN",                           1358.0, 1468.0, 290.0, FONT_PRINT),
        ("LISTED",                          1522.0, 1622.0, 368.0, FONT_NARROW),
        ("U",                               1538.0, 1577.0, 435.0, FONT_NARROW),
        ("L",                               1584.0, 1620.0, 458.0, FONT_NARROW),
        ("R",                               1551.0, 1563.0, 518.0, FONT_NARROW),
        ("512Z",                            1538.0, 1610.0, 571.0, FONT_NARROW),
        ("4671741",                         1498.0, 1634.0, 798.0, FONT_PRINT),
        ("TM",                               880.0,  910.0, 205.0, FONT_PRINT),
        ("R",                                399.0,  407.0, 279.0, FONT_NARROW)):
    # The two letters of the mark are taller than their widths make them.
    high = {"U": 72.0, "L": 72.0}.get(string, 0.0) * END_K
    lines.append(printed(string, end_u(x0), end_u(x1), end_z(top), font, high))

for px, py, r, stroke in ((1579.0, 483.0, 71.0, 5.0), (1557.0, 526.0, 14.0, 2.5), (403.0, 284.0, 9.0, 1.8)):
    lines.append(cq.Workplane("XZ").center(end_u(px), end_z(py)).circle(r * END_K).circle((r - stroke) * END_K)
                   .extrude(-0.1).val())

for px0, py0, px1, py1 in ((1085.0, 193.0, 1632.0, 196.0), (1085.0, 335.0, 1632.0, 338.0),
                           (1085.0, 196.0, 1088.0, 335.0), (1629.0, 196.0, 1632.0, 335.0)):
    lines.append(flat(end_u(px0), end_z(py1), end_u(px1), end_z(py0)).val())

WORD_AT = (end_u(440.0), 0.0, end_z(260.0))
lines.append(cad_wordmark.monitor(END_K, 0.1).translate(WORD_AT).val())
lines.append(cad_wordmark.monitor_slashes(END_K, 0.1)
               .translate((end_u(440.0 + cad_wordmark.MONITOR_SLASHES_X), 0.0, end_z(258.0))).val())

m.add("neck_label_print", ink(lines, LABEL_Y + 0.05), INK, tolerance=0.03, angular=0.5)

# Casso's silhouette in place of the logo, in the label's black.
NECK_MARK_H    = 103.0 * END_K
nx, nz, nw, nh = badge_ink(1.0)
mark_h         = NECK_MARK_H / nh
neck_mark      = Model()
badge(neck_mark, end_u(353.0) - (nx + nw * 0.5) * mark_h, end_z(293.0) - nz * mark_h, mark_h, y=0.0, prefix="neck_mark", color=INK)

for part in neck_mark.parts:
    m.add(part.name, seen_from_behind(cq.Workplane(obj=part.solid), LABEL_Y - 0.35), part.color)

# --------------------------------------------------- the controls on the back


def relief(name, word, u0, u1, z, y):
    """Molded lettering on the back, from u0 to u1, its middle at height z."""
    wp = text(word, 4.0, (u0 + u1) * 0.5, z, 0.0, FONT_BOLD, u1 - u0, RELIEF + 0.2)
    m.add(name, on_back(seen_from_behind(wp, y - 0.2)), BROWN, tolerance=0.05)
    wp = text(word, 4.0, (u0 + u1) * 0.5 + SHADE_OFF, z - SHADE_OFF, 0.0, FONT_BOLD, u1 - u0, 0.3)
    m.add(f"{name}_shade", on_back(seen_from_behind(wp, y - 0.2)), SHADE, tolerance=0.05)
    wp = text(word, 4.0, (u0 + u1) * 0.5 - EDGE_OFF, z + EDGE_OFF, 0.0, FONT_BOLD, u1 - u0, RELIEF)
    m.add(f"{name}_edge", on_back(seen_from_behind(wp, y - 0.1)), EDGE, tolerance=0.05)


def rear_disc(u, z, r, y0, y1):
    return cq.Workplane("XZ").center(W - u, z).circle(r).extrude(-(y1 - y0)).translate((0.0, y0, 0.0))


def knob_shaft(name, u):
    """A ribbed shaft with a screwdriver slot, in a dark hole."""
    shaft = rear_disc(u, 40.5, 3.6, CTRL_Y - 0.5, CTRL_Y + 11.0)

    for i in range(16):
        a     = 2.0 * math.pi * i / 16.0
        shaft = shaft.cut(rear_disc(u + 3.8 * math.cos(a), 40.5 + 3.8 * math.sin(a), 0.42, CTRL_Y - 1.0, CTRL_Y + 12.0))

    shaft = shaft.cut(rear_box(u - 4.0, 40.0, u + 4.0, 41.0, CTRL_Y + 9.8, CTRL_Y + 12.0))
    m.add(f"{name}_hole", on_back(rear_disc(u, 41.0, 5.0, CTRL_Y - 0.5, CTRL_Y + 0.1)), SLOT_DK, angular=CORNER_ANG)
    m.add(name, on_back(shaft), BLACK, angular=CORNER_ANG)


PLATE_Y = CTRL_Y + 1.5
JACK_U, JACK_Z = 87.0, 47.5

m.add("input_plate", on_back(rear_box(36.0, 35.0, 102.0, 62.5, CTRL_Y - 0.5, PLATE_Y).edges("|Y").fillet(1.5)), BROWN)
m.add("input_plate_gap", on_back(rear_box(35.0, 34.0, 103.0, 63.4, CTRL_Y - 0.5, CTRL_Y + 0.15).edges("|Y").fillet(2.0)), SLOT_DK)
m.add("cord_relief",     on_back(rear_disc(61.0, 42.0, 4.2, CTRL_Y, PLATE_Y + 7.0)), BLACK, angular=CORNER_ANG)
m.add("video_input",     on_back(rear_disc(JACK_U, JACK_Z, 5.0, CTRL_Y, PLATE_Y + 6.0)
                                   .cut(rear_disc(JACK_U, JACK_Z, 3.4, PLATE_Y + 0.5, PLATE_Y + 7.0))), METAL, angular=CORNER_ANG)
m.add("video_input_insul", on_back(rear_disc(JACK_U, JACK_Z, 3.4, PLATE_Y, PLATE_Y + 4.5)
                                     .cut(rear_disc(JACK_U, JACK_Z, 1.4, PLATE_Y + 1.5, PLATE_Y + 5.0))), BLACK, angular=CORNER_ANG)
relief("legend_video_in", "VIDEO IN", 76.6, 99.0, 57.0, PLATE_Y)

# The Phillips screw to the right of the plate, in its round recess.
SCREW_U, SCREW_Z = 109.5, 48.5
cross = (rear_box(SCREW_U - 2.3, SCREW_Z - 0.45, SCREW_U + 2.3, SCREW_Z + 0.45, CTRL_Y + 0.6, CTRL_Y + 3.0)
           .union(rear_box(SCREW_U - 0.45, SCREW_Z - 2.3, SCREW_U + 0.45, SCREW_Z + 2.3, CTRL_Y + 0.6, CTRL_Y + 3.0)))
m.add("input_screw_recess", on_back(rear_disc(SCREW_U, SCREW_Z, 5.4, CTRL_Y - 0.5, CTRL_Y + 0.12)), SLOT_DK, angular=CORNER_ANG)
m.add("input_screw", on_back(rear_disc(SCREW_U, SCREW_Z, 4.1, CTRL_Y - 0.5, CTRL_Y + 1.6).faces(">Y").edges().fillet(0.7).cut(cross)),
      SCREW_DK, angular=CORNER_ANG)

for name, word, u, wide in (("vertical_size", "V.SIZE", 196.7, 17.6), ("vertical_hold", "V.HOLD", 228.3, 20.8), ("brightness", "BRIGHTNESS", 312.4, 30.0)):
    knob_shaft(name, u)
    relief(f"legend_{name}", word, u - wide * 0.5, u + wide * 0.5, 52.5, CTRL_Y)

# The caution label. Its print's positions are in fractions of its width from
# its left edge, and in lines from the first.
CAUTION_U0, CAUTION_U1 = 345.0, 400.0
CAUTION_Z0, CAUTION_Z1 = 27.0, 62.5
CAUTION_LINE           = 2.93
m.add("caution_label", on_back(rear_box(CAUTION_U0, CAUTION_Z0, CAUTION_U1, CAUTION_Z1, CTRL_Y - 0.3, CTRL_Y + 0.3)
                                 .edges("|Y").fillet(0.8)), LABEL)

CU    = CAUTION_U0 + 3.8
lines = [printed("CAUTION-WARNING", CU, CU + 41.5, CAUTION_Z1 - 3.4, FONT_BOLD)]

for i, (string, wide) in enumerate((("TO PREVENT ELECTRICAL SHOCK, DO", 47.5), ("NOT REMOVE COVER.  NO USER-", 47.4),
                                    ("SERVICEABLE PARTS INSIDE. REFER", 47.4), ("SERVICING TO QUALIFIED SERVICE", 47.4),
                                    ("PERSONNEL.  THIS PRODUCT COM-", 47.4), ("PLIES WITH DHHS RULES 21 CFR SUB-", 47.2),
                                    ("CHAPTER J APPLICABLE AT DATE OF", 47.2), ("MANUFACTURE.", 19.0))):
    lines.append(printed(string, CU, CU + wide, CAUTION_Z1 - 9.3 - i * CAUTION_LINE, FONT_PRINT, 1.95 if "," in string or "J" in string else 1.75))

lines.append(printed("4633651", CAUTION_U1 - 11.5, CAUTION_U1 - 2.5, CAUTION_Z0 + 3.6, FONT_PRINT))
m.add("caution_label_print", on_back(ink(lines, CTRL_Y + 0.35)), INK, tolerance=0.03, angular=0.5)

# ---------------------------------------------------------------------- feet

FOOT_W = 20.0
FEET_X = (30.0, W - 30.0 - FOOT_W)
FEET_Y = (54.0, 170.0)

for i, fx in enumerate(FEET_X):
    for j, fy in enumerate(FEET_Y):
        foot = box(fx, fy, 0.0, fx + FOOT_W, fy + FOOT_W, FOOT_H + 1.0).edges("|Z").fillet(1.5)
        m.add(f"foot_{i}{j}", foot, RUBBER)


if __name__ == "__main__":
    for part in m.parts:
        for solid in cq.Workplane(obj=part.solid.val() if hasattr(part.solid, "val") else part.solid).solids().vals():
            if not cad_wordmark.meshes_cleanly(solid, part.tolerance, part.angular):
                print(f"  BAD MESH: {part.name}")

    out = os.path.dirname(os.path.abspath(__file__))
    nv, nt = m.emit(os.path.join(out, "Monitor3.mesh"), os.path.join(out, "Monitor3.mtl"), "Monitor3.mtl")
    print(f"Monitor3 (CAD): {nv} verts, {nt} tris")
    print(f"  glass {GLASS_W:.1f} x {GLASS_H:.1f} mm")
