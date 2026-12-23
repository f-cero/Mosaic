# 40 — Two palettes, one per-plane shift, and a waterfall that leaves the walls alone

*`ms_pal.c` (PLAT-036).*

## The two features, and why they are not one

**A shift** moves a whole background plane to a different 16-colour bank. Two
planes can share a tileset and still be different colours, which is what makes a
single set of tiles usable for stone, ice and sand without drawing it three
times. Cost: one add per pixel (`ms_bg_pal_index`).

**A cycle** rotates the colours inside a bank while the game runs. Water flows,
lava pulses, a lamp flickers. It is the one palette feature a cart should never
implement itself: rotating eight numbers from bytecode costs instructions in
every frame of the game's life, forever, to do something the PPU could do in a
dozen instructions once per frame.

The pair answers the question that makes cycling usable at all: **how do I
animate the water without animating the walls?** Give the water its own bank
with a shift, then cycle that bank. Cycling a bank two planes share animates
both, which is correct behaviour and worth knowing before it surprises you.

## From the manifest

```
bg_pal=1,3          ; background plane 1 moves up three banks
cycle=0,240,247,6   ; background bank, entries 240..247, one step every 6 frames
cycle=1,16,31,2     ; sprite bank, entries 16..31, one step every 2 frames
```

Both are cart data, not per-frame decisions, so neither is an opcode. The ISA has
enough in it and every opcode is a thing a cartridge can get wrong forever.

A malformed line is **skipped**, not fatal: a cart that mistypes a palette
animation should still play. Asking for more cycles than fit (`MS_PAL_MAX_CYCLES`
= 8) is a refusal, because that is a cart whose author expected all of them to
run.

## The arithmetic, and the one thing to get right

A rotation of `[first..last]` moves the last entry to the front and shifts
everything up. Nothing outside the range is touched — that is the entire point of
naming a range, and it is asserted, because a cycle that leaks one entry past its
own end is a bug a screenshot will not catch.

A cycle's state is a frame counter (`acc`), not a timestamp. Sixty frames of the
same cycles land on byte-identical palettes on two machines, which is the same
requirement as everything else in this engine and is why the tick is called from
the frame path with no clock in sight.

`8bpp` ignores the plane shift, and that is correct rather than a compromise: a
256-entry plane already addresses the whole table, so there is no bank for it to
move to.

## What is tested

`tools/pal_test.c`, 13 checks:

| group | cases |
|---|---|
| rotation | a range moves and wraps; neighbours outside it are untouched; four rotations of four entries is the identity |
| rate | period 3 rotates exactly three times in nine frames; period 1 moves on the first frame |
| independence | a background cycle and a sprite cycle keep to their own banks |
| refusals | one entry, inverted range, a bank that does not exist, past entry 255 — all refused; a one-entry rotation is a no-op |
| shift | slot 1 + shift 0 and slot 1 + shift 2 land in different banks; 8bpp passes through; the bank wraps inside 16 slots instead of running off the table |
| manifest | `cycle=` / `bg_pal=` parse, comments and junk lines are skipped, over-capacity is a refusal |
| determinism | sixty frames of two cycles on two machines, byte-identical |

## Not done

- **Two banks, not four.** The PPU has a background palette and a sprite palette;
  the third bank a cart might want would be a lie about the hardware.
- **No per-plane copies of a bank.** A shift moves a plane to a bank; it does not
  give it one. Two planes that must animate at different rates need two banks,
  and there are sixteen of those in a 4bpp plane's address space.
- **Colour math stays where it is.** Brightness and the backdrop live in
  `ms_ppu_fx_t` and are not a cycle: they are a per-frame effect, and folding them
  in here would make two ways to dim the screen.
