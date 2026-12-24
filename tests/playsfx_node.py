#!/usr/bin/env python3
"""PLAT-084 — the graph's `playsfx` node must load prog/note as 16.16.

PLAYSFX reads its two source registers as 16.16 (>> 16), and LDI loads a raw
integer, so the node was asking for program 0 note 0. The regression guard is
two-sided:

  * the VM optrace of a scripted press must show LDI32 into regs 9 and 10
    immediately before PLAYSFX (not LDI);
  * two carts that differ only in the node's `note=` must sound different.

Before the fix both carts played program 0 note 0 — same audio energy.
"""
import json
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
BIN = os.environ.get("MOSAIC_BIN") or str(ROOT / "build" / "mosaic")
fails = 0
passes = 0


def check(name, ok, detail=""):
    global fails, passes
    if ok:
        passes += 1
        print("  PASS %s  [%s]" % (name, detail))
    else:
        fails += 1
        print("  FAIL %s  [%s]" % (name, detail))


def run(*args):
    p = subprocess.run([BIN] + [str(a) for a in args], capture_output=True,
                       text=True)
    return p.returncode, (p.stdout or "") + (p.stderr or "")


def opcodes():
    """Index of every MSOP_* in the VM's enum (the order is the numbering)."""
    text = (ROOT / "core/include/mosaic/ms_vm.h").read_text()
    m = re.search(r"enum\s*\{(.*?)\};", text, re.S)
    body = re.sub(r"/\*.*?\*/", "", m.group(1), flags=re.S)
    body = re.sub(r"//[^\n]*", "", body)
    names = []
    for item in body.split(","):
        item = item.strip()
        if not item:
            continue
        nm = item.split("=")[0].strip()
        if nm.startswith("MSOP_"):
            names.append(nm)
    return {n: i for i, n in enumerate(names)}


def main():
    if not os.path.isfile(BIN):
        print("missing %s — build first" % BIN)
        return 2
    ops = opcodes()
    PLAYSFX, LDI32, LDI = ops["MSOP_PLAYSFX"], ops["MSOP_LDI32"], ops["MSOP_LDI"]
    print("playsfx_node  (%s; PLAYSFX=%d LDI32=%d LDI=%d)" % (BIN, PLAYSFX, LDI32, LDI))
    tmp = pathlib.Path(tempfile.mkdtemp(prefix="mosaic-playsfx-"))
    shutil.copytree(ROOT / "examples/starfall", tmp / "starfall")
    src = (tmp / "starfall/starfall.mpj").read_text()
    # no music: the graph's one sfx is then the only thing making sound
    base = "\n".join(l for l in src.splitlines() if not l.startswith("music=")) + "\n"
    (tmp / "starfall/mini.mpj").write_text(base)
    (tmp / "starfall/note48.mpj").write_text(base.replace("note=72", "note=48"))
    script = str(tmp / "press.txt")
    pathlib.Path(script).write_text("0-20 A\n")

    carts = {}
    for name in ("mini", "note48"):
        cart = str(tmp / (name + ".mcart"))
        rc, out = run("build", str(tmp / "starfall" / (name + ".mpj")), "-o", cart)
        check("build %s.mpj" % name, rc == 0 and os.path.isfile(cart),
              out.strip().splitlines()[-1] if out.strip() else "rc %d" % rc)
        carts[name] = cart

    energy = {}
    trace = {}
    for name, cart in carts.items():
        ot = str(tmp / (name + ".jsonl"))
        rc, out = run("run", cart, "--json", "--frames", "90", "--script", script,
                      "--optrace", ot, "--optrace-frames", "0-60")
        j = None
        for line in out.splitlines():
            if line.startswith("{"):
                d = json.loads(line)
                if "audio_energy" in d:      # not the {"prog":...} dump
                    j = d
                    break
        energy[name] = (j or {}).get("audio_energy", -1)
        trace[name] = [json.loads(l) for l in pathlib.Path(ot).read_text().splitlines() if l.strip()]

    t = trace["mini"]
    sfx = [i for i, r in enumerate(t) if r["op"] == PLAYSFX]
    check("a press runs PLAYSFX exactly once in 60 frames", len(sfx) == 1,
          "%d PLAYSFX in trace" % len(sfx))
    ok_ldi32 = ok_not_ldi = ok_regs = False
    detail = "no PLAYSFX"
    if sfx:
        i = sfx[0]
        prev = t[max(0, i - 3):i]
        ok_ldi32 = len(prev) == 3 and prev[1]["op"] == LDI32 and prev[2]["op"] == LDI32
        ok_not_ldi = all(r["op"] != LDI for r in prev)
        ok_regs = ({prev[1]["a"], prev[2]["a"]} <= {9, 10} and
                   {prev[1]["a"], prev[2]["a"]} != {0})
        detail = "ops before PLAYSFX = %s" % [r["op"] for r in prev]
    check("prog and note are loaded with LDI32, not raw LDI", ok_ldi32 and ok_not_ldi, detail)
    check("the two LDI32s target regs 9 and 10 (what PLAYSFX reads)",
          ok_regs, detail)

    check("pressing the button makes sound", energy["mini"] > 0,
          "audio_energy %d" % energy["mini"])
    check("note=48 and note=72 are audibly different (before the fix both were program 0 note 0)",
          energy["mini"] > 0 and energy["note48"] > 0 and energy["mini"] != energy["note48"],
          "note72 energy %d, note48 energy %d" % (energy["mini"], energy["note48"]))

    print("\n%s (%d failure%s)\n%d checks" % ("FAIL" if fails else "all checks passed",
                                               fails, fails == 1 and "" or "s", passes + fails))
    shutil.rmtree(tmp, ignore_errors=True)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
