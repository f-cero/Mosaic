#!/usr/bin/env python3
"""mosaic room — the headless room author (PLAT-069, docs/65).

Drives the real CLI: new -> set -> fill -> check -> show -> render, the
refusals, the round trip on a shipped room, and a build of a project whose room
was edited with the tool. Run from anywhere; MOSAIC_BIN overrides build/mosaic.
"""
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
BIN = os.environ.get("MOSAIC_BIN") or str(ROOT / "build" / "mosaic")
fails = 0
passes = 0


def run(*args):
    p = subprocess.run([BIN] + [str(a) for a in args], capture_output=True,
                       text=True)
    return p.returncode, (p.stdout or "") + (p.stderr or "")


def check(name, ok, detail=""):
    global fails, passes
    if ok:
        passes += 1
        print("  PASS %s  [%s]" % (name, detail))
    else:
        fails += 1
        print("  FAIL %s  [%s]" % (name, detail))


def room(*args):
    return run("room", *args)


def grid(path):
    return pathlib.Path(path).read_text().splitlines()


def main():
    if not os.path.isfile(BIN):
        print("missing %s — build first" % BIN)
        return 2
    tmp = pathlib.Path(tempfile.mkdtemp(prefix="mosaic-room-"))
    print("room_cli  (%s)" % BIN)

    # --- new: shape, floor, spawn -----------------------------------------
    r = str(tmp / "a.txt")
    rc, out = room("new", r, "--w", "24", "--h", "14")
    g = grid(r)
    check("new 24x14 writes 14 rows, none wider than 24",
          rc == 0 and len(g) == 14 and max(len(l) for l in g) <= 24,
          "rc %d rows %d width %d" % (rc, len(g), max(len(l) for l in g)))
    check("new puts walls, a two-row floor and P",
          all(l[0] == "#" for l in g) and g[13].strip("#") == "" and
          g[12].strip("#") == "" and any("P" in l for l in g[:12]),
          "row 13 = %r, P at row %d" % (g[13], next(i for i, l in enumerate(g) if "P" in l)))
    rc, out = room("check", r)
    check("a fresh room passes check", rc == 0, out.strip().splitlines()[-1] if out else "")

    # --- info --------------------------------------------------------------
    rc, out = room("info", r)
    check("info reports the size and the spawn",
          rc == 0 and "24 x 14 cells" in out and "spawn:  P at pixel" in out,
          " | ".join(out.strip().splitlines()[:2]))

    # --- set / fill --------------------------------------------------------
    rc, _ = room("set", r, "5", "5", "#")
    g = grid(r)
    check("set paints one cell", rc == 0 and g[5][5] == "#", "row 5 col 5 = %r" % g[5][5])
    rc, _ = room("fill", r, "2", "2", "4", "1", "-")
    g = grid(r)
    check("fill paints a rectangle", rc == 0 and g[2][2:6] == "----", "row 2[2:6] = %r" % g[2][2:6])
    rc, out = room("info", r)
    check("info census follows the edits", rc == 0 and "oneway 4" in out and "solid 1" not in out.replace("solid 1 ", "solid 1 "),
          [l for l in out.splitlines() if l.startswith("cells:")][0])

    # --- P is unique; E is a table ----------------------------------------
    rc, _ = room("set", r, "4", "4", "P")
    g = grid(r)
    nP = sum(l.count("P") for l in g)
    check("setting P again moves the one spawn", rc == 0 and nP == 1 and g[4][4] == "P",
          "%d P markers, at row4 col4 %r" % (nP, g[4][4]))
    room("set", r, "4", "4", ".")
    rc, out = room("check", r)
    check("a room with no P fails check", rc == 1 and "no P marker" in out, out.strip().splitlines()[-1])

    rc, out = None, None
    ecount = 0
    for i in range(17):
        rc, out = room("set", r, 1 + (i % 20), 3 + (i // 20), "E")
        if rc == 0:
            ecount += 1
    check("E stops at the 16-actor table", ecount == 16 and rc == 2 and "limit" in out,
          "%d accepted, 17th rc %d: %s" % (ecount, rc, out.strip().splitlines()[-1]))

    # --- refusals ----------------------------------------------------------
    rc, out = room("set", r, "99", "1", "#")
    check("set outside the grid is refused", rc == 2 and "outside" in out, out.strip().splitlines()[-1])
    rc, out = room("fill", r, "1", "1", "2", "2", "P")
    check("fill refuses P and E (they are single cells)", rc == 2 and "use set" in out, out.strip().splitlines()[-1])
    rc, out = room("set", r, "3", "3", "x")
    check("set refuses a non-cell char", rc == 2 and "not a cell char" in out, out.strip().splitlines()[-1])
    rc, out = room("new", str(tmp / "b.txt"), "--w", "6")
    check("new refuses a room under 8x8", rc == 2 and "out of range" in out, out.strip().splitlines()[-1])
    rc, out = room("new", str(tmp / "b.txt"), "--w", "50")
    check("new refuses a room over 40 wide", rc == 2 and "out of range" in out, out.strip().splitlines()[-1])
    rc, out = room("frob", r)
    check("an unknown verb is refused", rc == 2 and "unknown verb" in out, out.strip().splitlines()[-1])

    # --- the shipped room round-trips --------------------------------------
    src = ROOT / "games/unbalanced/demo/assets/room.txt"
    rc, out = run("room", "show", str(src))
    orig = src.read_text().splitlines()
    shown = out.splitlines()
    check("show on unbalanced's room.txt is identical to the file",
          rc == 0 and shown == orig, "%d rows, %d cols" % (len(shown), len(shown[0])))
    rc, out = run("room", "check", str(src))
    check("unbalanced's room passes check", rc == 0 and "1 actor" in out, out.strip().splitlines()[-1])

    # --- render: 320x240 PPM, colours by kind ------------------------------
    ppm = str(tmp / "view.ppm")
    rc, out = room("render", str(src), ppm)
    data = pathlib.Path(ppm).read_bytes()
    head = data.split(b"\n", 3)
    body = head[3]

    def px(x, y):
        i = (y * 320 + x) * 3
        return tuple(body[i:i + 3])

    check("render writes a 320x240 P6 PPM",
          rc == 0 and head[0] == b"P6" and head[1] == b"320 240" and len(body) == 320 * 240 * 3,
          "header %r %r body %d" % (head[0], head[1], len(body)))
    check("render paints the border solid grey", px(4, 4) == (118, 122, 138), "px(4,4)=%r" % (px(4, 4),))
    prow = next(i for i, l in enumerate(grid(src)) if "P" in l)
    pcol = grid(src)[prow].index("P")
    check("render paints P green where the marker is",
          px(pcol * 8 + 3, prow * 8 + 3) == (56, 208, 120), "P at col %d row %d px=%r" % (pcol, prow, px(pcol * 8 + 3, prow * 8 + 3)))

    # --- the edit reaches a cart -------------------------------------------
    demo = tmp / "demo"
    shutil.copytree(ROOT / "games/unbalanced/demo", demo)
    rc, out = room("fill", str(demo / "assets/room.txt"), "10", "20", "3", "1", "-")
    ok_fill = rc == 0
    rc, out = run("build", str(demo / "unbalanced.mpj"), "-o", str(tmp / "edited.mcart"))
    check("a room edited with the tool still builds a cart",
          ok_fill and rc == 0 and "built" in out,
          (out.strip().splitlines()[-1] if out.strip() else "rc %d" % rc))
    rc2, out2 = run("build", str(ROOT / "games/unbalanced/demo/unbalanced.mpj"), "-o", str(tmp / "base.mcart"))
    if rc2 == 0:
        same = pathlib.Path(str(tmp / "edited.mcart")).read_bytes() == pathlib.Path(str(tmp / "base.mcart")).read_bytes()
        check("and the edit changes the cart (the room asset is really packed)",
              not same, "identical" if same else "carts differ")

    print("\n%s (%d failure%s)\n%d checks" % ("FAIL" if fails else "all checks passed",
                                               fails, fails == 1 and "" or "s", passes + fails))
    shutil.rmtree(tmp, ignore_errors=True)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
