# Mosaic VM bytecode (MVM1)

Fixed 4-byte instructions unless noted. Registers are 16 × 32-bit (16.16
fixed point). One context per entity; code is shared. Execution is bounded by
an instruction budget per frame (512) and by `WAIT`.

| Form | Bytes | Layout |
|---|---|---|
| RRR | 4 | op, dst, src1, src2 |
| RI | 4 | op, dst, imm16 (LE) |
| REL | 4 | op, reg, rel16 (signed, from next instruction) |
| LDI32 | 6 | op, dst, imm32 |
| SEED | 6 | op, —, imm32 |
| CELLSET | 4 | op, x, y, value (registers, cell coords) |
| CELLGET | 4 | op, dst, x, y (registers, cell coords) |
| 4R | 5 | op, a, b, c, d (register indices) |

## Opcodes (numeric values are stable)
`NOP, LDI, LDI32, MOV, ADD, SUB, MUL, DIV, MOD, NEG, AND, OR, XOR, NOT, SHL,
SHR, EQ, LT, GT, LE, GE, JMP, JZ, JNZ, CALL, RET, WAIT, HALT, GETBTN, PRESSED,
TOUCHX, TOUCHY, TOUCHON, RAND, SIN, COS, SETX, SETY, SETVX, SETVY, ADDX, ADDY,
SETANIM, SETFRAME, SETPRIO, SHEET, HIDE, PLAYSFX, PLAYSONG, STOPSONG, BGSCROLL,
BGTILE, PALENTRY, FX, SPAWN, DESTROY, SIGNAL, GETSIG, LOADG, STOREG, LOADF,
STOREF, ENTCOUNT, LOADENT, SETVAR, GETVAR, LOADTIMER, LOADFRAME, SEED,
CELLSET, CELLGET, TRKOPEN, TRKSET, TRKGLIDE, TRKCLOSE, GYRO, TILT,
SAVEWR, SAVELD, AIMSTP, AIMADS, AIMRC`.

Comparisons write `1.0` or `0`. `SIN/COS` take turns (1.0 = 360°). Entity
fields: 0 x, 1 y, 2 vx, 3 vy, 4 frame, 5 anim, 6 priority, 8 timer.
Signals are 8 latched bits; `GETSIG` reads one and clears it.

## Tracked voices (PLAT-037)

Four opcodes for sound that is *on* rather than *struck*: an engine, a wind bed,
a reactor hum. `PLAYSFX` is a one-shot — retriggering it to change pitch restarts
the attack, which is the click an engine must not have.

```
TRKOPEN dst, program, hz    ; dst = handle (0..3) or -1; hz is 16.16 Hz
TRKSET  h, hz, vel          ; the per-frame call: pitch and level together
TRKGLIDE h, ms              ; time to double the pitch; 0 = jump
TRKCLOSE h                  ; release from where it is, never a cut
```

The voice is sustained until `TRKCLOSE`, lives in the SFX pool, and is the last
voice stolen. `vel` is 0..127. A frequency of `0` is clamped rather than fatal,
so a cart computing an idle speed from a stopped engine still plays.

```
LDI32 r0, 5          ; program
LDI32 r1, 14417920   ; 220 Hz in 16.16
TRKOPEN r2, r0, r1
; ... each frame
LDI32 r3, 28835840   ; 440 Hz
LDI32 r4, 6553600    ; velocity 100
TRKSET r2, r3, r4
```

## Motion (PLAT-054)

```
GYRO  dst, axis     dst = gyro rate in deg/s, 16.16   (0 x, 1 y, 2 z)
TILT  dst, axis     dst = tilt angle in deg, 16.16    (0 pitch, 1 roll)
```

Both read the frame's conditioned input (`docs/45`), so a cart sees a rate that
has had its bias removed and its samples averaged, and an angle that gravity has
pinned down. An axis index out of range reads 0. On a console with **no IMU
fitted** both are 0 — a cart never has to ask whether the part is there, and one
that never reads either opcode is unaffected.

Sign conventions, which are the player's: `TILT` roll is positive when the right
edge of the console came down, pitch is positive when the top edge came toward
the player. `GYRO` reports the sensor's own right-handed rates about the same
axes, so a rate and its integral agree in sign with no negation.

## Save memory (PLAT-031)

```
SAVEWR dst, slot, count     globals[0..count) -> slot   (little-endian words)
SAVELD dst, slot, count     slot -> globals[0..min(count, words)]
```

RRR form; `slot` and `count` are registers holding integers in 16.16, the way
CELLSET reads a cell coordinate. `dst` is the words moved (>= 0) or the ms_save
error code: `-16` MS_SAVE_E_NOSTORE (no save memory attached), `-6`
MS_SAVE_E_EMPTY, `-8` MS_SAVE_E_BODY, `-7` MS_SAVE_E_SLOT, `-12` MS_SAVE_E_RO,
`-1` MS_SAVE_E_PARAM (count 0). The record is fmt 1 (`MS_SAVE_FMT_VM`), name
`state`. Graph nodes: `savewr`/`saveld` (value = status), `global index=N`,
`setglobal index=N amount=V`. `docs/59`.

## Aim (PLAT-062, docs/60)

```
AIMSTP dst, axis      dst = this frame's turn, 16.16 deg (+ = right)
AIMADS on             1 while aim-down-sights is held; 0 on release
AIMRC reg             recentre on the body's facing in register a (16.16 deg)
```

`axis` is the gyro axis the cart calls yaw (0 X, 1 Y, 2 Z — the mapping is the
cart's, as with GYRO). Encoder detents come from `ms_input_t.enc_delta`, which
the host fills from the encoder's per-frame delta. A cart that never issues
AIMSTP pays nothing. Graph nodes: `aimstp axis=N` (value or statement),
`aimads on=0|1`, `aimrc facing=X` (or a value link). The model: docs/60.

## Deterministic RNG (PLAT-033)

Two opcodes, one generator. `ms_rng.c` is PCG32 (XSH-RR): 64-bit state, 32-bit
output, period 2^64 per stream, seeded as `srandom(seed, stream)` is in the
reference implementation — `state = 0; inc = stream*2+1; next(); state += seed;
next()` — so the published vectors apply unchanged and a port can be checked
against them.

```
SEED imm32      seed the stream. 6 bytes: the seed is the full 32 bits,
                because `SEED 0` is legal and `SEED 65536` is not `SEED 0`.
RAND  dst, imm  dst = uniform in [0, imm). imm <= 0: the whole 32-bit range.
```

`RAND` does **not** use `%`. Modulo makes low values more likely, and a Director
picking one of three encounter types must not quietly favour the first, so the
range comes from Lemire's multiply-and-reject. Both are documented in
`ms_rng.h`; `tools/rng_test.c` checks the reference vectors, 100 000 identical
draws from one seed, divergence from a neighbouring seed, seed 0 as a legal
non-fixed-point, and the uniformity of both the raw output and a
non-power-of-two bound.

The **default seed** when a cart says nothing is `MS_VM_SEED_DEFAULT`
(`0x00C0FFEE`), and it is part of the contract rather than an implementation
detail: two units running the same cart with no `SEED` must produce the same
frames. `mosaic run --seed N` overrides it from the shell, which is also how a
Daily Contract is replayed — the seed string *is* the level.

The stream is a property of the VM, not of an entity, and it advances only when
`RAND` executes. That makes a draw sequence a function of how many draws were
taken, which is what lets a replay reproduce it; it also means a cart that draws
a different number of times on two paths gets different downstream numbers, by
design. Two independent sequences from one seed: `ms_rng_split`. 

## Semantics
* On spawn, `start_pc` runs once (`WAIT` delays it across frames).
* Every frame `update_pc` runs from the top until `WAIT`, `RET` or budget.
* `SPAWN imm` returns a handle (entity index) in the destination register.
* `DESTROY` ends the entity immediately; OAM is rebuilt each frame.

## Compiler mapping (Studio nodes)
`update`/`start` become default handler entry points; entity graphs can also use
`start_<graph>`/`update_<graph>`, falling back to the defaults when no named
handler exists. Exec links become straight-line code; `if` emits `JZ`/`JMP`
with patched relative offsets; value nodes compile to registers 8–15 with
expression recursion; `number` emits `LDI32`. Comparison nodes `eq`, `lt`,
`gt`, `le`, and `ge` emit their matching boolean VM opcodes.

## Addendum — PLAT-063 (2026-12-24): the encoder radial

`RADOPN dst,start`, `RADSTP dst`, `RADIDX dst` (see docs/61). RRR; `dst` is a
register 0..15; `start` is the `imm` of `RADOPN` (16-bit signed; < 0 = resume at
the last committed entry). Results are plain integers: `RADSTP` = committed
index (>= 0), `MS_RADIAL_OPEN` (-1) while lit, `MS_RADIAL_CLOSED` (-2);
`RADOPN`/`RADIDX` = the lit entry or -1. The ring reads `ms_input_t.enc_delta`
and the knob's push level `ms_input_t.enc_push`; the solver is `ms_radial.c`,
the entries are the manifest's `radial=` record.

## Addendum — PLAT-085 (2026-12-24): the bitmap text plane

`TXTCLR`, `TXTCOL imm`, `TXTSHD imm`, `TXTNUM a,digits` are 4-byte RRR/RI
instructions. `TXTCUR a,b` moves the text cursor to cell (a>>16, b>>16).
`TXTPUT` is the ISA's first **variable-length** instruction and the handler
advances pc itself: `op, len, len chars, pad` — total 2+len bytes rounded up to
a multiple of 4 counted from the opcode; the 4-byte fetch above it is not used
to find the next instruction. The text plane is `ms_text.c` (docs/62); the
glyphs are `ms_font_tiles` (ASCII 32..127, plain then shadow).

## Addendum — PLAT-086 (2026-12-24): text sizes, styles and scroll

`TXTSCL imm` picks the face nearest `imm` pixels (8..32). `TXTSTM imm` is a
style mask: bit 0 outline, bit 1 bold. `TXTWAV imm` packs the wave: bits 0..3
amp in pixels, bits 4..7 speed in 1/256 turn per frame, bits 8..11 shift
(wavelength = 1 << shift px). `TXTSCR a,b` scrolls the plane by a,b pixels
(16.16 registers). A text map entry is now tile (bits 0..12) | slot << 13, and
the font comes from the cart's MS_A_FONT asset named by the manifest's
`font=` key when present (docs/63).
