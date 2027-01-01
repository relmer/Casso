#!/usr/bin/env python3
"""Writes daybreak.inc, the tables for daybreak.a65.

The land and the cassowary are drawn at four times their size and scaled down,
with no library outside Python's, so a CI runner can build them. Each byte of hi-res memory becomes a pair: the bits to keep of
the sky, and the bits to paint over it.

Run it from this folder:  python gen-daybreak-data.py
"""

import math


WIDTH, HEIGHT = 280, 192
COLUMNS       = 40              # bytes in a line
LAND_TOP      = 64              # the first line with land in it
LAND_ALL      = 152             # from here down it is all land
BODY_LINES    = 56              # the sun and the moon
BODY_BYTES    = 9
STEPS         = 49              # bytes across the sky
SHIFTS        = 7               # pictures of the sun and the moon, a pixel apart
SCALE         = 4

# Hi-res colors: (even column, odd column).
COLORS = {
    'k': (0x00, 0x00),          # black
    'v': (0x55, 0x2A),          # violet
    'b': (0xD5, 0xAA),          # blue
    'o': (0xAA, 0xD5),          # orange
}

# Each sky is eight bands of 19 lines, top to bottom: the colors of a band's
# even and odd lines. The first one is the night.
SKIES = [
    'kk kk kk kk kk kk kk kk',
    'kk kk kk kk kv kv vk vv',
    'kk kv kv vv vv vv vo vo',
    'vb vb vb vv vv vv vo vo',
    'bb bb bb bb bb bb bv bv',
    'bb bb bb bb bb bb bb bb',
    'vb vb vb vv vv vo vo oo',
    'kv kv vv vv vv vo vo oo',
    'kk kk kk kv kv kv vv vv',
]

# The sky for each byte the sun crosses.
DAY = [1, 1, 2, 2, 2, 3, 3, 3, 4, 4] + [5] * 27 + [4, 4, 6, 6, 6, 6, 7, 7, 7, 7, 8, 8]

# (line, column)
STARS = [(5, 4), (11, 22), (16, 36), (21, 13), (27, 29), (33, 2), (38, 18),
         (44, 33), (50, 9), (56, 25), (62, 38), (68, 14), (74, 31), (80, 5)]


def back_hill (x):
    return 128 - 16 * math.sin (x / 38 + 0.6) - 7 * math.sin (x / 17)


def front_hill (x):
    return 148 - 20 * math.exp (-((x - 212) / 52) ** 2) + 5 * math.sin (x / 24)


def samples (x, y):
    """The points sampled in one pixel, SCALE across and SCALE down."""
    for j in range (SCALE):
        for i in range (SCALE):
            yield x + (i + 0.5) / SCALE, y + (j + 0.5) / SCALE


def land_shade (x, y):
    """The two hills: 0 is sky, 120 is the back one and 255 the front one."""
    total = 0

    for sx, sy in samples (x, y):
        total += 255 if sy >= front_hill (sx) else 120 if sy >= back_hill (sx) else 0

    return total / SCALE ** 2


def in_oval (oval, x, y):
    left, top, right, bottom = oval
    dx = (2 * x - left - right) / (right - left)
    dy = (2 * y - top - bottom) / (bottom - top)

    return dx * dx + dy * dy <= 1


def in_patch (points, x, y):
    inside = False

    for (x1, y1), (x2, y2) in zip (points, points[1:] + points[:1]):
        if (y1 > y) != (y2 > y) and x < x1 + (y - y1) * (x2 - x1) / (y2 - y1):
            inside = not inside

    return inside


# The cassowary's outline, from the point between its feet.
BIRD_X  = 212
OVALS   = [(-16, -46, 24, -19),                                             # body
           (-24, -69, -11, -58)]                                            # head
PATCHES = [
    [(10, -44), (26, -34), (30, -18), (20, -20), (8, -22)],                 # tail
    [(-13, -40), (-20, -62), (-13, -64), (-4, -44)],                        # neck
    [(-23, -65), (-19, -78), (-12, -76), (-11, -64)],                       # casque
    [(-22, -66), (-35, -60), (-22, -60)],                                   # beak
    [(-20, -58), (-19, -50), (-16, -50), (-15, -58)],                       # wattle
    [(-2, -22), (1, -10), (-2, 1), (1, 1), (5, -10), (5, -22)],             # legs
    [(8, -22), (13, -11), (11, 1), (14, 1), (17, -11), (15, -22)],
    [(-8, 2), (1, -1), (1, 2)],                                             # feet
    [(5, 2), (14, -1), (14, 2)],
]


def is_bird (x, y):
    """Whether at least half of a pixel is inside the cassowary."""
    x, y = x - BIRD_X, y - front_hill (BIRD_X)

    if not (-37 <= x <= 32 and -80 <= y <= 4):
        return False

    hits = sum (any (in_oval (o, sx, sy) for o in OVALS) or any (in_patch (p, sx, sy) for p in PATCHES)
                for sx, sy in samples (x, y))

    return 2 * hits >= SCALE ** 2


def land_tables ():
    keep, paint = [], []

    for y in range (LAND_TOP, HEIGHT):
        for column in range (COLUMNS):
            k, p, green = 0, 0, False

            for bit in range (7):
                x     = column * 7 + bit
                shade = land_shade (x, y)

                if is_bird (x, y):
                    continue

                if shade < 60:
                    k |= 1 << bit
                    continue

                green = True

                #  The back hill has every second line, so it is darker.
                if x & 1 and (shade >= 190 or y % 2 == 0):
                    p |= 1 << bit

            #  Green is a color with bit 7 clear. Other bytes keep the sky's.
            keep.append (k if green else k | 0x80)
            paint.append (p)

    return keep, paint


def body_picture (moon, shift):
    """The sun or the moon, moved right by shift pixels."""
    paint = []

    for y in range (BODY_LINES):
        for column in range (BODY_BYTES):
            p = 0

            for bit in range (7):
                dx, dy = column * 7 + bit - 31.5 - shift, y - 27.5
                inside = dx * dx + dy * dy <= 27.5 ** 2

                if moon and (dx - 13) ** 2 + (dy + 5) ** 2 <= 23 ** 2:
                    inside = False

                if inside:
                    p |= 1 << bit

            #  The sun's bytes have bit 7 set, to match a blue sky.
            paint.append (p | 0x80 if p and not moon else p)

    #  The empty edge erases the last step's picture.
    lines = [paint[i:i + BODY_BYTES] for i in range (0, len (paint), BODY_BYTES)]
    assert not any (lines[0]) and not any (lines[-1])
    assert shift < SHIFTS // 2 or not any (line[0] for line in lines)

    return paint


def main ():
    lines = ['; daybreak.inc -- written by gen-daybreak-data.py']

    def table (label, values):
        lines.append (label)
        for i in range (0, len (values), 16):
            lines.append ('    .byte ' + ','.join (f'${v:02X}' for v in values[i:i + 16]))

    def addresses (label, targets):
        """Two tables, with the low and the high bytes of some addresses."""
        for suffix, half in ('Lo', '<'), ('Hi', '>'):
            lines.append (label + suffix)
            for i in range (0, len (targets), 4):
                lines.append ('    .byte ' + ','.join (f'{half}({t})' for t in targets[i:i + 4]))

    def land_lines (label):
        """The address of each line's land. The first line of a table is empty, for the sky above the land."""
        return [f'{label}+{max (0, r - LAND_TOP + 1) * COLUMNS}' for r in range (LAND_ALL)]

    rows  = [0x2000 + (r & 7) * 0x400 + ((r >> 3) & 7) * 0x80 + (r >> 6) * 0x28 for r in range (HEIGHT)]
    stars = [0xFF] * LAND_ALL

    for line, column in STARS:
        stars[line] = column

    even, odd = [], []

    for sky in SKIES:
        bands = sky.split ()
        for r in range (LAND_ALL):
            color = COLORS[bands[r // 19][r & 1]]
            even.append (color[0])
            odd.append (color[1])

    #  The middle one of the seven is not moved.
    bodies                = [body_picture (moon, shift - SHIFTS // 2) for moon in (False, True) for shift in range (SHIFTS)]
    land_keep, land_paint = land_tables ()
    points                = STEPS * SHIFTS
    arc                   = [int (112 - 98 * math.sin (math.pi * (p + .5) / points)) for p in range (points)]

    assert len (DAY) == STEPS
    assert max (abs (a - b) for a, b in zip (arc, arc[1:])) <= 1

    table ('rowLo',     [r & 255 for r in rows])
    table ('rowHi',     [r >> 8 for r in rows])
    table ('arcY',      arc)
    table ('arcSky',    DAY)
    table ('starCol',   stars)
    addresses ('body',  [f'bodies+{i * BODY_LINES * BODY_BYTES + BODY_BYTES}' for i in range (2 * SHIFTS)])
    table ('lineLo',    [i * BODY_BYTES & 255 for i in range (BODY_LINES)])
    table ('lineHi',    [i * BODY_BYTES >> 8 for i in range (BODY_LINES)])
    table ('bodies',    [value for body in bodies for value in body])
    table ('skyEven',   even)
    table ('skyOdd',    odd)
    addresses ('keep',  land_lines ('landKeep'))
    addresses ('paint', land_lines ('landPaint'))
    table ('landKeep',  [0xFF] * COLUMNS + land_keep[:(LAND_ALL - LAND_TOP) * COLUMNS])
    table ('landPaint', [0x00] * COLUMNS + land_paint)

    with open ('daybreak.inc', 'w', newline='\r\n') as f:
        f.write ('\n'.join (lines) + '\n')


if __name__ == '__main__':
    main ()
