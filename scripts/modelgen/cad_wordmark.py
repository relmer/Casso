"""The lettering on the Apple ///'s and the Monitor ///'s name plates: "apple",
"monitor", the three slashes, and the Plus's green "plus".

DRAWN FROM MEASUREMENTS, since no installed font has these letters. Each word
is laid out in the pixels of the photograph it was measured in, x right and z
up from the foot of its letters, and scaled to millimeters by the caller:
"monitor" and its slashes from mon3-neck-label-owner.webp, "apple", its
slashes and "plus" from commons\\a3plus.jpg with the plates squared up.

Each function returns a solid from y = 0 back to y = `thick`.
"""

import cadquery as cq


def _poly(points):
    return cq.Workplane("XZ").polyline(points).close().extrude(-1.0)


def _block(x0, z0, x1, z1, tl=0.0, tr=0.0, br=0.0, bl=0.0):
    """A rectangle with a radius for each corner."""
    k  = 0.70710678
    wp = cq.Workplane("XZ").moveTo(x0 + bl, z0).lineTo(x1 - br, z0)

    if br > 0.0:
        wp = wp.threePointArc((x1 - br + br * k, z0 + br - br * k), (x1, z0 + br))
    wp = wp.lineTo(x1, z1 - tr)
    if tr > 0.0:
        wp = wp.threePointArc((x1 - tr + tr * k, z1 - tr + tr * k), (x1 - tr, z1))
    wp = wp.lineTo(x0 + tl, z1)
    if tl > 0.0:
        wp = wp.threePointArc((x0 + tl - tl * k, z1 - tl + tl * k), (x0, z1 - tl))
    wp = wp.lineTo(x0, z0 + bl)
    if bl > 0.0:
        wp = wp.threePointArc((x0 + bl - bl * k, z0 + bl - bl * k), (x0 + bl, z0))

    return wp.close().extrude(-1.0)


def _ring(cx, cz, rx, rz, hole):
    return (cq.Workplane("XZ").center(cx, cz).ellipse(rx, rz).extrude(-1.0)
              .cut(cq.Workplane("XZ").center(cx, cz).circle(hole).extrude(-1.0)))


def _slant(solid, slope):
    """Leans letters to the right by `slope` across per unit up."""
    return cq.Workplane(obj=solid.val().transformGeometry(cq.Matrix([[1.0, 0.0, slope, 0.0],
                                                                     [0.0, 1.0, 0.0,   0.0],
                                                                     [0.0, 0.0, 1.0,   0.0]])))


def _finish(solids, scale, thick):
    """The letters scaled in the plate's plane and set to their thickness."""
    out = []

    for solid in solids:
        for part in solid.solids().vals():
            out.append(part.transformGeometry(cq.Matrix([[scale, 0.0,   0.0,   0.0],
                                                         [0.0,   thick, 0.0,   0.0],
                                                         [0.0,   0.0,   scale, 0.0]])))

    return cq.Workplane(obj=cq.Compound.makeCompound(out))


# "monitor": an x-height of 41, strokes 12.5 wide, and a t that rises as high
# as the slashes. The i has no dot.
MONITOR_W   = 294.0
MONITOR_X_H = 41.0
MONITOR_T_H = 53.0


def monitor(scale, thick):
    S, X, BAR = 12.5, MONITOR_X_H, 10.5

    def arch(x0, x1):
        return _block(x0, 0.0, x1, X, tr=13.0).cut(_block(x0 + S, -1.0, x1 - S, X - BAR, tr=5.5))

    m  = arch(0.0, 41.0).union(_block(42.0, X - 14.0, 60.0, X).union(_block(41.0 - S, 0.0, 41.0, X - 14.0))
                                .union(_block(41.0, 0.0, 69.0, X, tr=13.0).cut(_block(40.0, -1.0, 69.0 - S, X - BAR, tr=5.5))
                                         .cut(_block(40.0, X - 6.0, 42.0, X + 1.0))))
    o1 = _ring( 96.0, X * 0.5, 23.7, 21.6, 11.6)
    n  = arch(123.0, 164.5)
    i  = _block(168.8, 0.0, 181.3, X)
    t  = (_block(186.0, 0.0, 213.0, 30.0, bl=14.0).cut(_block(186.0 + S, 9.5, 214.0, 31.0, bl=5.5))
            .union(_block(186.0, 20.0, 186.0 + S, MONITOR_T_H))
            .union(_block(190.0, X - BAR, 213.0, X)))
    o2 = _ring(240.6, X * 0.5, 23.7, 21.6, 11.6)
    r  = _block(269.5, 0.0, MONITOR_W, X, tl=13.0).cut(_block(269.5 + S, -1.0, MONITOR_W + 1.0, X - BAR, tl=5.5))

    return _finish([m, o1, n, i, t, o2, r], scale, thick)


MONITOR_SLASHES_X = 315.0
MONITOR_SLASHES_W = 110.0


def monitor_slashes(scale, thick):
    """From x = 0; on the plates they start at MONITOR_SLASHES_X of the word."""
    bars = [_poly([(x, 0.0), (x + 17.5, 0.0), (x + 46.0, MONITOR_T_H), (x + 28.5, MONITOR_T_H)]) for x in (0.0, 32.0, 64.0)]

    return _finish(bars, scale, thick)


# "apple": an x-height of 220, strokes 63 wide.
APPLE_W    = 961.0
APPLE_X_H  = 218.0
APPLE_L_H  = 281.0
APPLE_DROP = 64.0         # how far the p goes below the line


def apple(scale, thick):
    X, S, R, HOLE = APPLE_X_H, 63.0, APPLE_X_H * 0.5 - 0.5, 45.5

    def p(x):
        bowl = _block(x + S - 1.0, 0.0, x + 212.0, X, tr=R, br=R).cut(_block(x, S, x + 149.0, X - S, tr=HOLE, br=HOLE))
        return bowl.cut(_block(x, -1.0, x + 81.0, S + 1.0)).union(_block(x, -APPLE_DROP, x + S, X))

    a = (_block(0.0, 0.0, 170.0, X, tl=R, bl=R).cut(_block(S, S, 171.0, X - S, tl=HOLE, bl=HOLE))
           .cut(_block(138.0, -1.0, 171.0, S + 1.0)).union(_block(156.0, 0.0, 218.0, X)))
    l = _block(678.0, 0.0, 740.0, APPLE_L_H)

    # The e's right end is a tongue that slants down to the left, and its
    # lower bar is open above.
    x = 749.0
    e = _block(x, 0.0, APPLE_W, X, tl=R, bl=R).cut(_block(x + S, S, APPLE_W + 1.0, X - S, tl=HOLE, bl=HOLE))
    e = e.union(_poly([(x + 111.0, 85.0), (x + 176.0, 85.0), (APPLE_W, X - 55.0), (APPLE_W, X - 10.0),
                       (x + 145.0, X - 10.0), (x + 145.0, X - S)]))

    return _finish([a, p(236.0), p(458.0), l, e], scale, thick)


SLASHES_W = 400.0
SLASHES_H = 281.0
_SLOPE    = 95.0 / SLASHES_H


def slashes(scale, thick):
    bars = [_poly([(x, 0.0), (x + 72.0, 0.0), (x + 167.0, SLASHES_H), (x + 95.0, SLASHES_H)]) for x in (0.0, 116.5, 233.0)]

    return _finish(bars, scale, thick)


# "plus" is at the right end of the slashes, where the second and the third
# are cut short. Its measurements are in the slashes' pixels, from their left
# end and foot.
PLUS_CUT_Z = 53.0


def plus(scale, thick):
    X, S = 72.0, 15.0

    def word(x):
        p = (_block(x, 0.0, x + 71.0, X, tr=20.0, br=20.0).cut(_block(x + S, S, x + 71.0 - S, X - S, tr=6.0, br=6.0))
               .cut(_block(x - 1.0, -1.0, x + 24.0, S + 1.0)).union(_block(x, -26.0, x + S, X)))
        l = _block(x + 88.0, 0.0, x + 88.0 + S, 92.0)
        u = (_block(x + 119.0, 0.0, x + 182.0, X, bl=20.0).cut(_block(x + 119.0 + S, S, x + 182.0 - S, X + 1.0, bl=6.0)))
        s = (_block(x + 198.0, X * 0.5 - S * 0.5, x + 262.0, X, tl=17.0).cut(_block(x + 198.0 + S, X * 0.5 + S * 0.5, x + 263.0, X - S, tl=4.0))
               .union(_block(x + 198.0, 0.0, x + 262.0, X * 0.5 + S * 0.5, tr=17.0, br=17.0)
                        .cut(_block(x + 197.0, S, x + 262.0 - S, X * 0.5 - S * 0.5, tr=4.0, br=4.0))))
        return p.union(l).union(u).union(s)

    return _finish([_slant(word(104.0).translate((0.0, 0.0, -31.0)), _SLOPE)], scale, thick)


def plus_ground(scale, thick):
    """The bare plate behind "plus", over the ends of the slashes it cuts short."""
    x0, x1, z0, z1 = 114.0, 307.0, -2.0, PLUS_CUT_Z

    return _finish([_poly([(x0 + z0 * _SLOPE, z0), (x1 + z0 * _SLOPE, z0), (x1 + z1 * _SLOPE, z1), (x0 + z1 * _SLOPE, z1)])], scale, thick)


def meshes_cleanly(solid, tolerance=0.05, angular=0.3):
    """Whether the triangles made from a solid enclose the volume it has."""
    volume     = solid.Volume()
    verts, tri = solid.tessellate(tolerance, angular)
    got        = sum(verts[a].dot(verts[b].cross(verts[c])) for a, b, c in tri) / 6.0

    return abs(got - volume) <= 0.03 * abs(volume)


if __name__ == "__main__":
    for word in (monitor, monitor_slashes, apple, slashes, plus):
        for i, part in enumerate(word(0.03, 0.5).solids().vals()):
            bb = part.BoundingBox()
            print(f"{word.__name__} {i}: x {bb.xmin / 0.03:.0f}..{bb.xmax / 0.03:.0f}  z {bb.zmin / 0.03:.0f}..{bb.zmax / 0.03:.0f}",
                  "" if part.isValid() and meshes_cleanly(part) else "  BAD MESH")
