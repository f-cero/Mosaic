#!/usr/bin/env python3
"""Regression: an `if` whose condition is a held-button node must emit GETBTN
and an ADDX reachable behind it. Case 19 — both were silently missing."""
import json, os, re, subprocess, sys, tempfile

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
exe = os.path.join(root, "build", "mosaic")
hdr = open(os.path.join(root, "core/include/mosaic/ms_vm.h")).read()
blk = hdr[hdr.index("MSOP_NOP"):]
blk = blk[:blk.index("}")]
names = re.findall(r"MSOP_\w+", blk)
ops = {i: n for i, n in enumerate(names)}

td = tempfile.mkdtemp()
cart = os.path.join(td, "sf.mcart")
r = subprocess.run([exe, "build", os.path.join(root, "examples/starfall/starfall.mpj"),
                    "-o", cart], capture_output=True, text=True)
if r.returncode != 0:
    print("build failed:", r.returncode, r.stderr); sys.exit(1)
if "has no 'cond' input" in r.stderr:
    print("unresolved cond:", r.stderr); sys.exit(1)

def trace(extra):
    ot = os.path.join(td, "ot.jsonl")
    if os.path.exists(ot):
        os.remove(ot)
    subprocess.run([exe, "run", cart, "--frames", "2", "--optrace", ot] + extra,
                   capture_output=True, text=True, check=True)
    return [ops.get(json.loads(l)["op"], "?").replace("MSOP_", "") for l in open(ot)]

idle = trace([])
for need in ("GETBTN", "JZ", "WAIT"):
    if need not in idle:
        print(f"MISSING {need} with no input: {idle}"); sys.exit(1)
# The condition must actually gate: ADDX only runs while RIGHT is held.
right = trace(["--right"])
if "ADDX" not in right:
    print(f"ADDX never reached with RIGHT held: {right}"); sys.exit(1)
if "ADDX" in idle:
    print(f"ADDX ran with no button held: {idle}"); sys.exit(1)
print("ok: idle", " ".join(idle), "| right", " ".join(right))
