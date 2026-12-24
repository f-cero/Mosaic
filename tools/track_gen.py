#!/usr/bin/env python3
"""track_gen.py -- a closed circuit as straights and constant-radius corners.

Why not a spline: a circuit is a polyline of straights and arcs, and a spline
through waypoints gives a radius that wanders through every corner, which makes
the speed profile wrong in a way nobody can point at. A fillet gives an exact
radius, an exact tangent length and an exact arc length -- so the target speed
per entry is sqrt(a_lat * R) on the corner and vmax on the straight, with no
curvature to estimate.

The layout is the Nordschleife's SHAPE OF DRIVING, not its survey: the corner
order and character (long straight, kinks, a hairpin, the Karussell, the ridge
esses, the final sweeper) at a scale where a lap is about fifteen seconds at
300 px/s. A faithful 20.8 km lap is 400 000 px of world, which does not fit in
16.16 and could not be seen from a 320x240 frame anyway.

Output: a uniform arc-length table at FST_STEP px per entry -- position and yaw
-- so the runtime does one shift instead of a spline evaluation.

    ./track_gen.py            # check the layout, print the map and the numbers
    ./track_gen.py --emit     # write tools/fs_track.h
"""
import math
import sys

# The design is drawn at a legible size and scaled once. Scaling the track and
# not the road is deliberate: the same 80 px road on a 4800 px lap reads as a
# circuit instead of a car park.
SCALE = 1.85
HALF = 40.0          # road half width, px -- NOT scaled
STEP = 4.0           # px per emitted table entry
SAMPLE = 1.0         # px between geometry samples while assembling

# name, x, z, corner radius. The polyline is driven in this order and closes.
CORNERS = [
    ("Antoniusbuche",    330.0, -300.0, 150.0),
    ("Hohenrain",        120.0, -318.0, 300.0),
    ("Hatzenbach",       -90.0, -310.0, 320.0),
    ("Flugplatz",       -262.0, -288.0, 240.0),
    ("Schwedenkreuz",   -348.0, -236.0, 130.0),
    ("Aremberg",        -374.0, -172.0, 160.0),
    ("Fuchsroehre",     -338.0, -118.0,  95.0),
    ("AdenauerForst",   -382.0,  -56.0,  85.0),
    ("Metzgesfeld",     -350.0,   14.0, 210.0),
    ("Kallenhard",      -296.0,   58.0,  95.0),
    ("Wehrseifen",      -334.0,  118.0,  75.0),
    ("Breidscheid",     -276.0,  168.0, 115.0),
    ("ExMuehle",        -302.0,  228.0,  85.0),
    ("Bergwerk",        -228.0,  268.0, 210.0),
    ("Kesselchen",      -136.0,  288.0, 270.0),
    ("Klostertal",       -38.0,  292.0, 190.0),
    ("Karussell",         56.0,  278.0,  95.0),
    ("HoheAcht",         142.0,  248.0, 135.0),
    ("Wippermann",       206.0,  202.0, 105.0),
    ("Eschbach",         252.0,  148.0,  85.0),
    ("Bruennchen",       224.0,   92.0,  75.0),
    ("Schwalbenschwanz", 272.0,   44.0,  65.0),
    ("Galgenkopf",       300.0,  -22.0, 115.0),
    ("Doettinger",       262.0,  -84.0, 150.0),
    ("Start",            318.0, -148.0, 260.0),
]


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1])


def length(a):
    return math.hypot(a[0], a[1])


def unit(a):
    l = length(a)
    return (a[0] / l, a[1] / l)


def build():
    """Walk the closed fillet: corner, straight, corner, straight, ..."""
    raw = [(n, (x * SCALE, z * SCALE), r * 1.15) for n, x, z, r in CORNERS]
    n = len(raw)
    entry, exitp, arc = [None] * n, [None] * n, [None] * n

    for i in range(n):
        p0 = raw[(i - 1) % n][1]
        p1 = raw[i][1]
        p2 = raw[(i + 1) % n][1]
        v1 = unit(sub(p1, p0))
        v2 = unit(sub(p2, p1))
        dot = max(-1.0, min(1.0, v1[0] * v2[0] + v1[1] * v2[1]))
        turn = math.atan2(v1[0] * v2[1] - v1[1] * v2[0], dot)
        if abs(turn) < 1e-4:
            entry[i] = exitp[i] = p1
            arc[i] = (p1, p1, 0.0, 0.0, 1.0, 0.0, 0.0)
            continue
        r = raw[i][2]
        t = r * math.tan(abs(turn) / 2.0)
        lim = 0.45 * min(length(sub(p1, p0)), length(sub(p2, p1)))
        if t > lim:
            t = lim
            r = t / math.tan(abs(turn) / 2.0)
        entry[i] = (p1[0] - v1[0] * t, p1[1] - v1[1] * t)
        exitp[i] = (p1[0] + v2[0] * t, p1[1] + v2[1] * t)
        # normal of v1 pointing into the turn: left normal rotated by the sign
        s = 1.0 if turn > 0 else -1.0
        nv = (-v1[1] * s, v1[0] * s)
        c = (entry[i][0] + nv[0] * r, entry[i][1] + nv[1] * r)
        a0 = math.atan2(entry[i][1] - c[1], entry[i][0] - c[0])
        arc[i] = (c, entry[i], r, abs(turn), a0, turn, t)

    # assemble a dense polyline
    pts = []
    for i in range(n):
        prev = (i - 1) % n
        # straight from the previous exit to this entry
        a, b = exitp[prev], entry[i]
        d = length(sub(b, a))
        m = max(1, int(d / SAMPLE))
        for k in range(m):
            pts.append((a[0] + (b[0] - a[0]) * k / m, a[1] + (b[1] - a[1]) * k / m))
        # the arc itself
        c, st, r, sweep, a0, turn, t = arc[i]
        if sweep > 0:
            m = max(2, int(r * sweep / SAMPLE))
            for k in range(m):
                a = a0 + turn * k / m
                pts.append((c[0] + r * math.cos(a), c[1] + r * math.sin(a)))
    return pts, raw, arc


def resample(pts, step):
    """Uniform arc length, closed: the last point is one step before the first."""
    n = len(pts)
    seg = [0.0] * n
    for i in range(n):
        seg[i] = length(sub(pts[(i + 1) % n], pts[i]))
    total = sum(seg)
    out, target, acc, i = [], 0.0, 0.0, 0
    while target < total:
        while acc + seg[i] < target:
            acc += seg[i]
            i = (i + 1) % n
        f = (target - acc) / seg[i] if seg[i] > 0 else 0.0
        a, b = pts[i], pts[(i + 1) % n]
        out.append((a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f))
        target += step
    return out, total


def report(pts, raw, arc):
    n = len(raw)
    radii = sorted(a[2] for a in arc if a[2] > 0)
    total = sum(length(sub(pts[(i + 1) % len(pts)], pts[i])) for i in range(len(pts)))
    print("lap %.0f px, %d corners, radius %.0f .. %.0f px"
          % (total, len(radii), radii[0], radii[-1]))
    print("box x %.0f..%.0f  z %.0f..%.0f"
          % (min(p[0] for p in pts), max(p[0] for p in pts),
             min(p[1] for p in pts), max(p[1] for p in pts)))
    # proximity: sections far apart along the lap must not overlap the road
    worst, worst_at = 1e9, None
    m = len(pts)
    for i in range(0, m, 4):
        for j in range(i + 1, m, 4):
            d = length(sub(pts[i], pts[j]))
            along = min(abs(i - j), m - abs(i - j)) * (total / m)
            if along < 4 * HALF:
                continue
            if d < worst:
                worst, worst_at = d, (pts[i], pts[j])
    ok = worst > 2 * HALF + 8
    print("closest approach between separate sections: %.0f px (need > %.0f) %s"
          % (worst, 2 * HALF + 8, "ok" if ok else "TOO CLOSE"))
    return ok, total


def ascii_map(pts, w=76, h=34):
    xs = [p[0] for p in pts]
    zs = [p[1] for p in pts]
    x0, x1, z0, z1 = min(xs), max(xs), min(zs), max(zs)
    grid = [[' '] * w for _ in range(h)]
    for (x, z) in pts:
        cx = int((x - x0) / (x1 - x0) * (w - 1))
        cy = int((z1 - z) / (z1 - z0) * (h - 1))     # z up the page
        grid[cy][cx] = '#'
    sx = int((pts[0][0] - x0) / (x1 - x0) * (w - 1))
    sy = int((z1 - pts[0][1]) / (z1 - z0) * (h - 1))
    grid[sy][sx] = 'S'
    return "\n".join("".join(r) for r in grid)


def height(s, total):
    """The circuit's elevation, as a closed profile in arc length.

    Two sines whose whole-lap winding numbers are integers: that is what makes the
    height at the start line equal the height a lap later, which a polynomial or a
    filtered random walk does not. Nine px crest to trough is enough that a crest
    hides the road beyond it at a 26 px eye, and small enough that a 14 px rail
    still stands on the ground."""
    return (6.0 * math.sin(2 * math.pi * 3 * s / total + 0.7)
            + 3.0 * math.sin(2 * math.pi * 7 * s / total + 2.1))


def emit(table):
    yaw = []
    n = len(table)
    for i in range(n):
        a, b = table[i], table[(i + 1) % n]
        yaw.append(int(round((math.atan2(b[0] - a[0], b[1] - a[1]) / (2 * math.pi) * 65536.0))) & 0xFFFF)
    out = ["/* SPDX-License-Identifier: Apache-2.0 */",
           "/* Generated by tools/track_gen.py -- do not edit. */",
           "#ifndef FS_TRACK_H", "#define FS_TRACK_H",
           "#define FST_N %d" % n,
           "#define FST_STEP %d" % int(STEP),
           "#define FST_LEN %d" % int(n * STEP),
           "#define FST_HALF %d" % int(HALF)]
    def dump(name, typ, vals):
        out.append("static const %s %s[FST_N] = {" % (typ, name))
        for i in range(0, len(vals), 12):
            out.append("    " + ",".join(str(v) for v in vals[i:i + 12]) + ",")
        out.append("};")
    dump("FST_X", "int16_t", [int(round(p[0])) for p in table])
    dump("FST_Z", "int16_t", [int(round(p[1])) for p in table])
    dump("FST_YAW", "uint16_t", yaw)
    dump("FST_Y", "int16_t", [int(round(height(i * STEP, n * STEP))) for i in range(n)])
    out.append("#endif")
    open("tools/fs_track.h", "w").write("\n".join(out) + "\n")
    print("wrote tools/fs_track.h: %d entries, %.1f KB"
          % (n, len("\n".join(out)) / 1024.0))


def main():
    pts, raw, arc = build()
    table, total = resample(pts, STEP)
    ok, total = report(table, raw, arc)
    if "-q" not in sys.argv:
        print(ascii_map(table))
    if "--emit" in sys.argv and ok:
        emit(table)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
