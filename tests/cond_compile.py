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

# Named graphs are per-entity entry points. The title/game sample uses this to
# keep its pilot update loop isolated from other entities. Comparisons are
# executable expressions, not zero-valued placeholder leaves.
proj = os.path.join(td, "named-graph.mpj")
cart2 = os.path.join(td, "named-graph.mcart")
with open(proj, "w", encoding="utf-8", newline="\n") as f:
    f.write("""title=NamedGraphRegression
mode=rich
entity pilot pilot sheet=0 x=80 y=80 anim=0 priority=1
node 1 start_pilot 0 0
node 2 setframe 0 0 id=3
node 3 wait 0 0 frames=1
node 10 update_pilot 0 0
node 11 if 0 0
node 12 timer 0 0
node 13 number 0 0 value=3
node 14 gt 0 0
node 15 setframe 0 0 id=2
node 16 setframe 0 0 id=1
node 17 wait 0 0 frames=1
link 1.next 2.in
link 2.next 3.in
link 10.next 11.in
link 11.cond 14.out
link 11.then 15.in
link 11.else 16.in
link 11.next 17.in
link 14.a 12.out
link 14.b 13.out
""")
r = subprocess.run([exe, "build", proj, "-o", cart2], capture_output=True, text=True)
if r.returncode != 0:
    print("named graph build failed:", r.returncode, r.stderr); sys.exit(1)
ot = os.path.join(td, "named-optrace.jsonl")
r = subprocess.run([exe, "run", cart2, "--frames", "3", "--optrace", ot], capture_output=True, text=True)
if r.returncode != 0:
    print("named graph run failed:", r.returncode, r.stderr); sys.exit(1)
named_ops = [ops.get(json.loads(l)["op"], "?").replace("MSOP_", "") for l in open(ot)]
for need in ("SETFRAME", "GT", "JZ", "WAIT"):
    if need not in named_ops:
        print(f"named graph missing {need}: {named_ops}"); sys.exit(1)
print("ok: named start/update graphs and timer GT", " ".join(named_ops))
