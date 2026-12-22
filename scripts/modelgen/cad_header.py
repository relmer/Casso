"""The shrouded IDC box header, two rows at 2.54 mm pitch: one part for every
model with a ribbon-cable header, the position count a parameter.

THE DIMENSIONS follow the common box header drawing (3M N2520 series, 2.54 mm
shrouded header, datasheets.com/3m/n2520-5002-ub; TE AMP-LATCH 5103308,
rsdelivers.com), taking the middle of each tolerance:

  - The pins are 0.64 square, 2.54 apart along a row and 2.54 between rows.
  - The shroud's outside length is the pin span plus 10.16:
    2.54 x (positions / 2 - 1) + 10.16, 33.02 for twenty positions.
  - The shroud is 8.9 wide and 8.9 tall above the board. Its walls are
    1.0 thick, and the pins stop 2.5 below its rim.
  - The polarization notch is 4.5 wide, centered in one long wall, cut to
    the board.

The pitch, pin size and length formula are standard. The width, height and
notch width are typical figures for this family and were not checked line
by line against one drawing; the wall thickness and the pins' height are
estimated.

Local frame: X right, Z up, the board's face at y = 0 looking toward +Y (a
back panel's outward direction), the long side along X, the notch at +Z.
"""

import cadquery as cq

PITCH       = 2.54
PIN         = 0.64
WIDTH       = 8.9
TALL        = 8.9
WALL        = 1.0
PIN_BELOW   = 2.5
NOTCH_W     = 4.5

SHROUD      = (0.060, 0.060, 0.065)
FLOOR       = (0.030, 0.030, 0.035)
PINS        = (0.800, 0.700, 0.420)


def length(positions):
    return PITCH * (positions // 2 - 1) + 10.16


def header_cut(positions, behind = 3.0):
    # The opening the host cuts for the shroud.
    return cq.Workplane("XY").box(length(positions) + 0.4, behind + TALL, WIDTH + 0.4,
                                  centered=(True, False, True)).translate((0, -behind, 0))


def box_header(model, prefix, positions, place):
    # Add the header's parts. `place` maps a local solid into the model.
    n      = positions // 2
    shroud = (cq.Workplane("XY").box(length(positions), TALL, WIDTH, centered=(True, False, True))
              .cut(cq.Workplane("XY").box(length(positions) - 2.0 * WALL, TALL, WIDTH - 2.0 * WALL,
                                          centered=(True, False, True)).translate((0, 0.8, 0)))
              .cut(cq.Workplane("XY").box(NOTCH_W, TALL, WALL + 0.2, centered=(True, False, True))
                   .translate((0, 0.8, WIDTH * 0.5 - WALL * 0.5))))
    floor  = cq.Workplane("XY").box(length(positions) - 2.0 * WALL, 0.1, WIDTH - 2.0 * WALL,
                                    centered=(True, False, True)).translate((0, 0.8, 0))
    pins   = []

    for row in (-0.5, 0.5):
        for i in range(n):
            pins.append(cq.Solid.makeBox(PIN, TALL - PIN_BELOW - 0.8, PIN,
                                         cq.Vector((i - (n - 1) * 0.5) * PITCH - PIN * 0.5, 0.8,
                                                   row * PITCH - PIN * 0.5)))

    parts = [(f"{prefix}_shroud", shroud, SHROUD),
             (f"{prefix}_floor", floor, FLOOR),
             (f"{prefix}_pins", cq.Workplane("XY").add(cq.Compound.makeCompound(pins)), PINS)]

    for name, solid, rgb in parts:
        model.add(name, place(solid), rgb)
