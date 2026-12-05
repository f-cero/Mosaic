# Case 19 — "the player never moves" (Starfall, 2026-12-05)

The first real case for the debug protocol in docs/18. Written down because the
answer only appeared once the tools stopped describing pixels and started
describing instructions.

## Symptom

`examples/starfall` renders its sprite and backdrop, but holding LEFT or RIGHT
for 120 frames leaves `x` at exactly 160.00 and the framebuffer byte-identical
(`distinct_frames: 1`). Reproduced with both `--right` and `--script`.

## Question 1 — did it run?

```
mosaic run build/starfall.mcart --frames 120 --script right.txt --trace t.jsonl
```

Trace: entity `player` exists all 120 frames, `held` shows 8 in the frames the
script applies, `vm_error: null`. So the loop ticks and input arrives.

## Question 2 — did the graph compile?

`build --map out.map.json` (env `MOSAIC_MAP`) records which node produced which
pc. For starfall the map lists **nodes 1, 2, 4, 6, 8, 10, 12, 14** — every
action and every `if`, but **not 3, 7 or 11**, which are the `held`/`pressed`
nodes the conditions depend on.

Compiled size: 76 B. First instruction:

```
  0 JZ      r=9 imm=14
  4 LDI32   r=9 ...
```

`JZ` at pc 0 means the condition emitted *nothing*: `link_src(node, "cond")`
returned -1, so the compiler fell back to register 9, which is zero, so every
`if` jumps to its false branch on every frame. `ADDX` is present and correct —
it is simply unreachable.

## Question 3 — which node fired?

`--optrace` (raw per-instruction stream, join with the map by pc):

```
f1 pc  0 JZ  if#2
f1 pc 18 JZ  if#6
f1 pc 36 JZ  if#10
f1 pc 62 LDI32 wait#14
f1 pc 68 WAIT
```

Three conditionals, three jumps, never an `ADDX`. Identical under LEFT and
RIGHT — the condition does not depend on input because it does not exist.

## Root cause

Link resolution for `if.cond`. The graph is valid (`link 2.cond 3.out`), the
`if` node's input port name is `cond`, but the compiler's `link_src` lookup
finds nothing, so the condition is silently replaced by a zero register.
Silence is the real defect: a missing expression should be a build error, not
an always-false conditional.

## Follow-ups

1. `link_src`/`link_dst` port resolution — add a unit test that compiles
   `if cond <- held(mask=8)` and asserts a `GETBTN` precedes the `JZ`.
2. Make an unresolvable required input a compile error (exit 3).
3. `--optrace-frames A-B` currently filters everything out; use full-range
   `--optrace` and filter offline until that is fixed.

## Resolution

Root cause was **link orientation**, not the lowering. `ms_build.c` read every
link as `producer.port -> consumer.port`, but the corpus writes branch and
expression inputs the other way round:

```
link 2.cond 3.out     # node 2's *input* port "cond" is fed by node 3
```

so `link_src(p, 2, "cond")` searched for a link with `dst == 2` and found none,
for every `if` in every example. Fix: `link_src`/`link_dst` try the
producer-first reading, then the consumer-first one. A missing required input
now prints `mosaic: node N: if has no 'cond' input` to stderr and sets
`ms_build_errors()` instead of silently becoming register 9.

Verified after the fix — with RIGHT held for 30 frames the sprite goes
`x 161.5 -> 182.5` and the op stream contains the `ADDX` that was previously
unreachable:

```
idle   GETBTN JZ GETBTN JZ PRESSED JZ LDI32 WAIT
right  GETBTN JZ GETBTN JZ LDI32 ADDX JMP PRESSED JZ LDI32 WAIT
```

`tests/cond_compile.py` (CTest `mosaic_cond_compile`) locks both halves: the
condition opcode must appear, `ADDX` must run with the button held and must not
run without it.

## Sweep after the fix (all examples, 4 frames, RIGHT held)

| example | nodes | op stream (deduped) | verdict |
|---|---|---|---|
| starfall | 8 | `GETBTN JZ ×2 … LDI32 ADDX JMP … WAIT` | moves |
| starfall2 | 2 | `LDI32 WAIT` | nothing to gate |
| warp | 4 | `LDI32 WAIT ×3` | start chain only |
| hello | 8 | same shape as starfall, `ADDX` gated | fixed too |

`hello` was silently broken by the same bug and nobody had noticed, which is
the lesson: the defect was invisible because a wrong conditional is a *valid*
program. `mosaic build` now refuses to write a cartridge when an input does not
resolve (exit 3, no output file), so this class cannot ship again.
