"""The D-subminiature receptacle with socket contacts, standard density, in
shell sizes E (9), A (15), B (25), C (37) and D (50): one part for every
model with a panel-mounted D-sub socket.

THE DIMENSIONS are the standard-density D-sub outline of MIL-DTL-24308, as
listed in the manufacturers' tables for the female receptacle (Cinch D
Subminiature catalog, peigenesis.com, "cinch connectivity solutions d
subminiature connector catalog.pdf", panel mounting and shell tables; ITT
Cannon D series, mouser.com ittcd00029). The middle of each tolerance:

  shell  contacts   flange   mounting   shell width   shell    flange
                    width    holes      at its top    height   height
  E      5 + 4      30.81    24.99      16.33         7.90     12.55
  A      8 + 7      39.14    33.32      24.66         7.90     12.55
  B      13 + 12    53.04    47.04      38.38         7.90     12.55
  C      19 + 18    69.32    63.50      54.84         7.90     12.55
  D      17+16+17   66.93    61.11      52.40         10.72    15.37

  - The shell's sides are 10 degrees from vertical, the wide side of the D
    at the top seen from the front. It projects 6.0 in front of the flange.
  - The contact pitch is 2.77 along a row and 2.84 between rows; each row
    is centered, so the shorter row sits half a pitch over.
  - The 4-40 jack screws at the mounting holes are 3/16 inch (4.76) hex.

The 37-position socket is shell C (DC-37), not D: D is the three-row
50-position shell.

The insert's face sits 0.5 back from the shell's mouth, and each socket's
entry is a 1.0 hole with a dark floor. The shell's corner radius, wall and
the jack screw's length are estimated.

The plated shell and jack screws take a `chrome` name prefix, so the desk
scene draws them as polished metal.

Local frame: X right, Z up, the panel's face at y = 0 looking toward +Y (a
back panel's outward direction). The flange lies on the panel from y = 0
and the shell projects toward +Y.
"""

import math

import cadquery as cq

# shell: (rows of contacts, flange width, mounting hole spacing, shell width
#         at its top, shell height, flange height)
SIZES = {
    "E": ((5, 4),       30.81, 24.99, 16.33, 7.90,  12.55),
    "A": ((8, 7),       39.14, 33.32, 24.66, 7.90,  12.55),
    "B": ((13, 12),     53.04, 47.04, 38.38, 7.90,  12.55),
    "C": ((19, 18),     69.32, 63.50, 54.84, 7.90,  12.55),
    "D": ((17, 16, 17), 66.93, 61.11, 52.40, 10.72, 15.37),
}

SHELL_ANGLE     = 10.0
SHELL_OUT       = 6.0
FLANGE_T        = 0.8
FLANGE_R        = 1.0
SHELL_R         = 1.0
SHELL_WALL      = 0.5
INSERT_BACK     = 0.5
PITCH           = 2.77
ROW_PITCH       = 2.84
SOCKET_D        = 1.0
SOCKET_DEEP     = 1.5
HEX_AF          = 4.76
HEX_LEN         = 4.8
HEX_HOLE_D      = 2.2

METAL           = (0.780, 0.780, 0.790)
INSERT          = (0.740, 0.720, 0.660)
SOCKET          = (0.050, 0.050, 0.055)
HEX             = (0.700, 0.705, 0.720)


def d_outline(top, height, r, y0, y1):
    # The D: a trapezoid, wider at the top, sides SHELL_ANGLE from vertical,
    # grown from a core by `r` so outlines with the same core are concentric.
    tan       = math.tan(math.radians(SHELL_ANGLE))
    core_top  = top - 2.0 * r
    core_h    = height - 2.0 * r
    core_bot  = core_top - 2.0 * core_h * tan
    pts       = [(-core_top * 0.5, core_h * 0.5), (core_top * 0.5, core_h * 0.5),
                 (core_bot * 0.5, -core_h * 0.5), (-core_bot * 0.5, -core_h * 0.5)]

    return (cq.Workplane("XZ").polyline(pts).close().offset2D(r, "arc")
            .extrude(-(y1 - y0)).translate((0, y0, 0)))


def socket_positions(size):
    # Each contact's (x, z), the top row first, every row centered.
    rows = SIZES[size][0]
    out  = []

    for i, n in enumerate(rows):
        z = ((len(rows) - 1) * 0.5 - i) * ROW_PITCH

        for k in range(n):
            out.append(((k - (n - 1) * 0.5) * PITCH, z))

    return out


def dsub_cut(size, behind = 10.0):
    # The opening the host cuts in its panel for the shell and the body
    # behind it.
    _, _, _, top, height, _ = SIZES[size]

    return d_outline(top + 1.0, height + 1.0, SHELL_R + 0.5, -behind, 1.0)


def dsub(model, prefix, size, place):
    # Add the receptacle's parts. `place` maps a local solid into the model.
    _, fw, holes, top, height, fh = SIZES[size]

    flange = (cq.Workplane("XY").box(fw, FLANGE_T, fh, centered=(True, False, True))
              .edges("|Y").fillet(FLANGE_R))
    shell  = (d_outline(top, height, SHELL_R, 0.0, SHELL_OUT)
              .cut(d_outline(top - 2.0 * SHELL_WALL, height - 2.0 * SHELL_WALL,
                             SHELL_R - SHELL_WALL, -1.0, SHELL_OUT + 1.0)))
    face   = SHELL_OUT - INSERT_BACK
    insert = d_outline(top - 2.0 * SHELL_WALL, height - 2.0 * SHELL_WALL,
                       SHELL_R - SHELL_WALL, 0.0, face)
    floors = []

    for x, z in socket_positions(size):
        insert = insert.cut(cq.Workplane("XZ").circle(SOCKET_D * 0.5).extrude(-(SOCKET_DEEP + 1.0))
                            .translate((x, face - SOCKET_DEEP, z)))
        floors.append(cq.Solid.makeCylinder(SOCKET_D * 0.5, 0.2, cq.Vector(x, face - SOCKET_DEEP, z),
                                            cq.Vector(0, 1, 0)))

    posts = None

    for side in (-1, 1):
        post = (cq.Workplane("XZ").polygon(6, HEX_AF / math.cos(math.radians(30)))
                .extrude(-HEX_LEN)
                .cut(cq.Workplane("XZ").circle(HEX_HOLE_D * 0.5).extrude(-(HEX_LEN + 1.0)).translate((0, 1.0, 0)))
                .translate((side * holes * 0.5, FLANGE_T, 0)))
        posts = posts.union(post) if posts else post

    parts = [(f"chrome_{prefix}_shell", flange.union(shell), METAL),
             (f"{prefix}_insert", insert, INSERT),
             (f"{prefix}_sockets", cq.Workplane("XY").add(cq.Compound.makeCompound(floors)), SOCKET),
             (f"chrome_{prefix}_jack_screws", posts, HEX)]

    for name, solid, rgb in parts:
        model.add(name, place(solid), rgb)
