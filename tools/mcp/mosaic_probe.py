#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""mosaic_probe — look at a Mosaic frame as numbers instead of pixels.

The engine renders 320x240 (or 160x120 QFA) RGB565. Reading a frame by eye at
that size is how a session gets wasted: a sprite can be present, correctly
placed, and still look wrong. These helpers answer the questions that have a
numeric answer, so the eye is only used for the last one.

  mosaic_probe.py stats  frame.png [--backdrop RRGGBB] [--json]
  mosaic_probe.py diff   a.png b.png [--json]
  mosaic_probe.py zoom   frame.png --box X,Y,W,H --scale 6 -o out.png
  mosaic_probe.py trace  run.jsonl [--json]

Every command prints JSON with --json and is safe to call from an agent.
"""

import argparse
import json
import sys
import warnings

warnings.filterwarnings("ignore", message=".*getdata is deprecated.*")

try:
    from PIL import Image
except ImportError:  # pragma: no cover
    Image = None


def _load(path):
    if Image is None:
        raise SystemExit("Pillow is required: pip install pillow")
    im = Image.open(path)
    if im.mode != "RGB":
        im = im.convert("RGB")
    return im


def _hex(c):
    return "#%02x%02x%02x" % c


def _components(px, w, h, is_bg, min_area=4, limit=48):
    """8-connected regions of non-background pixels, largest first."""
    seen = bytearray(w * h)
    out = []
    stack = []
    for y0 in range(h):
        for x0 in range(w):
            i0 = y0 * w + x0
            if seen[i0] or is_bg(px[i0]):
                continue
            stack.append(i0)
            seen[i0] = 1
            area = 0
            x1, y1, x2, y2 = x0, y0, x0, y0
            hist = {}
            while stack:
                i = stack.pop()
                y, x = divmod(i, w)
                area += 1
                if x < x1: x1 = x
                if x > x2: x2 = x
                if y < y1: y1 = y
                if y > y2: y2 = y
                c = px[i]
                hist[c] = hist.get(c, 0) + 1
                for dy in (-1, 0, 1):
                    ny = y + dy
                    if ny < 0 or ny >= h:
                        continue
                    for dx in (-1, 0, 1):
                        nx = x + dx
                        if nx < 0 or nx >= w:
                            continue
                        j = ny * w + nx
                        if seen[j] or is_bg(px[j]):
                            continue
                        seen[j] = 1
                        stack.append(j)
            if area >= min_area:
                dom = max(hist.items(), key=lambda kv: kv[1])[0]
                out.append({
                    "box": [x1, y1, x2 - x1 + 1, y2 - y1 + 1],
                    "area": area,
                    "fill": round(area / float((x2 - x1 + 1) * (y2 - y1 + 1)), 3),
                    "color": _hex(dom),
                })
    out.sort(key=lambda d: -d["area"])
    return out[:limit]


def stats(path, backdrop=None):
    im = _load(path)
    w, h = im.size
    px = list(im.getdata())
    total = w * h
    if backdrop is None:
        backdrop = px[0]
    else:
        backdrop = ((backdrop >> 16) & 255, (backdrop >> 8) & 255, backdrop & 255)
    hist = {}
    for c in px:
        hist[c] = hist.get(c, 0) + 1
    top = sorted(hist.items(), key=lambda kv: -kv[1])[:10]
    nonbg = total - hist.get(backdrop, 0)
    comps = _components(px, w, h, lambda c: c == backdrop)
    return {
        "file": path,
        "size": [w, h],
        "backdrop": _hex(backdrop),
        "coverage": round(nonbg / float(total), 4),
        "colors": len(hist),
        "palette": [{"color": _hex(c), "pixels": n, "share": round(n / float(total), 4)}
                    for c, n in top],
        "blobs": len(comps),
        "largest": comps[:8],
        "empty": nonbg == 0,
        "flat": len(hist) <= 2,
    }


def diff(a_path, b_path):
    a, b = _load(a_path), _load(b_path)
    if a.size != b.size:
        return {"same_size": False, "a": list(a.size), "b": list(b.size)}
    w, h = a.size
    pa, pb = list(a.getdata()), list(b.getdata())
    changed = 0
    x1, y1, x2, y2 = w, h, -1, -1
    cells = {}
    worst = 0
    for i in range(w * h):
        ca, cb = pa[i], pb[i]
        if ca == cb:
            continue
        changed += 1
        y, x = divmod(i, w)
        if x < x1: x1 = x
        if x > x2: x2 = x
        if y < y1: y1 = y
        if y > y2: y2 = y
        d = max(abs(ca[0] - cb[0]), abs(ca[1] - cb[1]), abs(ca[2] - cb[2]))
        if d > worst: worst = d
        key = (x // 16, y // 16)
        cells[key] = cells.get(key, 0) + 1
    top_cells = sorted(cells.items(), key=lambda kv: -kv[1])[:8]
    return {
        "same_size": True,
        "size": [w, h],
        "changed": changed,
        "share": round(changed / float(w * h), 4),
        "box": [x1, y1, x2 - x1 + 1, y2 - y1 + 1] if changed else None,
        "max_channel_delta": worst,
        "identical": changed == 0,
        "regions": [{"cell": [k[0] * 16, k[1] * 16], "pixels": v} for k, v in top_cells],
    }


def zoom(path, box, scale, out):
    im = _load(path)
    x, y, w, h = box
    crop = im.crop((x, y, x + w, y + h))
    crop = crop.resize((w * scale, h * scale), Image.NEAREST)
    crop.save(out)
    return {"file": out, "box": list(box), "scale": scale, "size": list(crop.size)}


def trace(path):
    frames, ents, events = [], {}, []
    err = None
    prev_n = None
    prev_names = set()
    with open(path) as f:
        for line in f:
            line = line.strip()
            if not line:
                continue
            fr = json.loads(line)
            frames.append(fr)
            if fr.get("err") and not err:
                err = {"frame": fr["f"], "message": fr["err"]}
            names = set()
            for e in fr.get("e", []):
                names.add(e.get("nm") or "?")
                d = ents.setdefault(e.get("nm") or "?", {
                    "first": fr["f"], "last": fr["f"], "x": [e["x"], e["x"]],
                    "y": [e["y"], e["y"]], "pcs": set(), "moved": 0, "seen": 0})
                d["last"] = fr["f"]
                d["x"][0] = min(d["x"][0], e["x"]); d["x"][1] = max(d["x"][1], e["x"])
                d["y"][0] = min(d["y"][0], e["y"]); d["y"][1] = max(d["y"][1], e["y"])
                d["pcs"].add(e["pc"]); d["seen"] += 1
            if prev_n is not None and fr["n"] != prev_n:
                events.append({"f": fr["f"], "n": fr["n"], "was": prev_n})
            if prev_names and names != prev_names:
                events.append({"f": fr["f"], "names": sorted(names),
                               "gained": sorted(names - prev_names),
                               "lost": sorted(prev_names - names)})
            prev_n = fr["n"]
            prev_names = names
    crcs = [fr["crc"] for fr in frames]
    stalled = [n for n, d in ents.items() if len(d["pcs"]) == 1 and d["seen"] > 1]
    return {
        "file": path,
        "frames": len(frames),
        "error": err,
        "entities": {n: {"first": d["first"], "last": d["last"],
                         "x": [round(v, 2) for v in d["x"]],
                         "y": [round(v, 2) for v in d["y"]],
                         "distinct_pc": len(d["pcs"]), "stalled": len(d["pcs"]) == 1}
                     for n, d in ents.items()},
        "stalled_entities": stalled,
        "events": events[:32],
        "distinct_frames": len(set(crcs)),
        "static": len(set(crcs)) == 1,
        "first_crc": crcs[0] if crcs else None,
        "last_crc": crcs[-1] if crcs else None,
    }


def main():
    ap = argparse.ArgumentParser(prog="mosaic_probe")
    # --json lives on each subcommand, not the parent: `stats x.png --json` has
    # to work, and a parent-level flag would only accept `--json stats x.png`.
    common = argparse.ArgumentParser(add_help=False)
    common.add_argument("--json", action="store_true")
    sub = ap.add_subparsers(dest="cmd", required=True)

    s = sub.add_parser("stats", parents=[common]); s.add_argument("png")
    s.add_argument("--backdrop")
    d = sub.add_parser("diff", parents=[common]); d.add_argument("a"); d.add_argument("b")
    z = sub.add_parser("zoom", parents=[common]); z.add_argument("png")
    z.add_argument("--box", required=True); z.add_argument("--scale", type=int, default=6)
    z.add_argument("-o", "--out", required=True)
    t = sub.add_parser("trace", parents=[common]); t.add_argument("jsonl")

    ns = ap.parse_args()
    if ns.cmd == "stats":
        bd = int(ns.backdrop, 16) if ns.backdrop else None
        r = stats(ns.png, bd)
    elif ns.cmd == "diff":
        r = diff(ns.a, ns.b)
    elif ns.cmd == "zoom":
        box = tuple(int(v) for v in ns.box.split(","))
        r = zoom(ns.png, box, ns.scale, ns.out)
    else:
        r = trace(ns.jsonl)

    if ns.json:
        print(json.dumps(r, indent=1))
    else:
        print(json.dumps(r, indent=1))
    return 0


if __name__ == "__main__":
    sys.exit(main())
