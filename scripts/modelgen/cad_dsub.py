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
    at the top seen from the front.
  - The contact pitch is 2.77 along a row and 2.84 between rows; each row
    is centered, so the shorter row sits half a pitch over.

Only the contacts, the flange's width, the mounting holes and the shell's
width come from the table. Everything else matches cad_floppy35.py's DB-19
on the Apple 3.5 Drive and UniDisk 3.5, so the D sockets on the desk look
alike: a metal flange with 1.2 corners, the shell 7.7 high and 3.4 out from
the flange, a 0.7 wall round an insert with 1.4 corners set 1.2 back, and a
hex post at each mounting hole.

The plated parts are a flat metal gray. They do not take the `chrome` name
prefix: the desk scene draws chrome only on the cassette recorder.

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
PITCH           = 2.77
ROW_PITCH       = 2.84

# The rest is cad_floppy35.py's DB-19, so every D socket on the desk is drawn
# alike: the flange's height and corner radius, the shell's height, wall,
# corner radius and projection, the insert's set-back and holes, and the hex
# posts.
FLANGE_T        = 0.8
FLANGE_H        = 10.2
FLANGE_R        = 1.2
SHELL_H         = 7.7
SHELL_OUT       = 3.4
INSERT_R        = 1.4
SHELL_WALL      = 0.7
INSERT_BACK     = 1.2
SOCKET_R        = 0.5
POST_AF         = 4.6
POST_LEN        = 3.6
POST_HOLE_R     = 0.9

METAL           = (0.700, 0.700, 0.700)
INSERT          = (0.740, 0.720, 0.660)
DARK            = (0.070, 0.070, 0.075)


def d_shape(top, offset, y0, y1):
    # The D: one core trapezoid, wider at the top, sides SHELL_ANGLE from
    # vertical, grown by `offset`, so the shell and the insert are concentric.
    # `top` is the shell's outside width at its top.
    grow      = INSERT_R + SHELL_WALL
    core_top  = top - 2.0 * grow
    core_h    = SHELL_H - 2.0 * grow
    core_bot  = core_top - 2.0 * core_h * math.tan(math.radians(SHELL_ANGLE))
    pts       = [(-core_top * 0.5, core_h * 0.5), (core_top * 0.5, core_h * 0.5),
                 (core_bot * 0.5, -core_h * 0.5), (-core_bot * 0.5, -core_h * 0.5)]

    return (cq.Workplane("XZ").polyline(pts).close().offset2D(offset, "arc")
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
    top = SIZES[size][3]

    return d_shape(top, INSERT_R + SHELL_WALL + 0.5, -behind, 1.0)


def dsub(model, prefix, size, place):
    # Add the receptacle's parts. `place` maps a local solid into the model.
    _, fw, holes, top, _, _ = SIZES[size]
    face   = FLANGE_T + SHELL_OUT - INSERT_BACK

    flange = (cq.Workplane("XY").box(fw, FLANGE_T, FLANGE_H, centered=(True, False, True))
              .edges("|Y").fillet(FLANGE_R))
    shell  = (d_shape(top, INSERT_R + SHELL_WALL, FLANGE_T, FLANGE_T + SHELL_OUT)
              .cut(d_shape(top, INSERT_R, FLANGE_T - 0.3, FLANGE_T + SHELL_OUT + 1.0)))
    insert = d_shape(top, INSERT_R, FLANGE_T + 0.8, face)

    for x, z in socket_positions(size):
        insert = insert.cut(cq.Workplane("XZ").circle(SOCKET_R).extrude(-3.0)
                            .translate((x, FLANGE_T + 0.2, z)))

    posts = []

    for side in (-1, 1):
        x    = side * holes * 0.5
        post = (cq.Workplane("XZ").polygon(6, POST_AF).extrude(-POST_LEN)
                .translate((x, FLANGE_T, 0)))
        post = post.cut(cq.Workplane("XZ").circle(POST_HOLE_R).extrude(-2.0)
                        .translate((x, FLANGE_T + POST_LEN - 1.6, 0)))
        posts.append(post)

    parts = [(f"{prefix}_flange", flange, METAL),
             (f"{prefix}_shell", shell, METAL),
             (f"{prefix}_insert", insert, INSERT),
             (f"{prefix}_back", d_shape(top, INSERT_R - 0.1, FLANGE_T, FLANGE_T + 0.8), DARK),
             (f"{prefix}_post_left", posts[0], METAL),
             (f"{prefix}_post_right", posts[1], METAL)]

    for name, solid, rgb in parts:
        model.add(name, place(solid), rgb)
