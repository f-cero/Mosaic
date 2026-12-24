# 52 — Palettes are data: eight materials, one texture

*2026-12-22. PLAT-057. The 3D layer stops being one ramp and becomes a bank of
materials, because what separates an object from the wall behind it is chroma, not
brightness.*

## The observation

A 320x240 RGB565 frame has 65 536 colours in it and a texture has 256 indices. That
ratio is the entire reason palettes exist: the same eight bits of art become stone,
or sand, or a lit figure, depending on which 256 entries they are looked up through.
Spending all of it on one ramp is what makes a scene read as camouflage -- twenty-four
shades of a single hue, with the figures drawn from the same shades as the pillars.

The cost of getting that wrong is measurable, and it was measured on the identical
frame with identical geometry, textures, actors and camera:

| | one palette | eight |
|---|---|---|
| mean chroma of the frame | 6.62 / 31 | 11.66 / 31 |
| peak chroma | 8 / 31 | 26 / 31 |
| the figures | the walls' own hue | gold, cyan, magenta |

Chroma is `max(channel) - min(channel)`. A wall at chroma 4 is scenery however
bright it is; a figure at chroma 20 is where the eye lands. Brightness cannot do
this job, which is why a single warm ramp produced frames where a person and a pillar
were the same object with different numbers.

## What a material is

`ms_mat` is a bank of sixteen 256-entry palettes -- 8 KiB of RGB565, about one 64x64
texture (eight until the strip pass needed lit and shadowed ramps for the road, the
kerbs, the roadside and the karts) -- and every surface names the one it reads through:

```c
ms_mat_bank_t bank;                 /* MS_MAT_MAX = 16 palettes             */
uint16_t p[MS_MAT_N], a, b;
ms_mat_rgb8(&a, 0, 24, 28, 38);     /* authored in 8-bit                    */
ms_mat_rgb8(&b, 0, 124, 136, 156);
ms_mat_ramp(p, 1, 20, a, b);        /* 20 shades, one line of intent        */
ms_mat_bank_add(&bank, p);          /* palette 0: stone                     */

w.pal   = &bank.rgb[0][0];          /* one flat bank, as the renderer wants */
w.n_pal = bank.n;
w.tex_pal[0] = 0;                   /* brick reads stone                    */
w.tex_pal[4] = 4;                   /* figure reads gold                    */
```

The payoff that earns the indirection: the three figures in the corridor demo are
**one** 64x64 index mask used three times through three palettes. Three differently
coloured characters for one texture and 4 KiB of colour instead of 12 KiB of art.
Recolouring a whole character is a `memcpy`.

## What it costs

One palette-base load per surface, hoisted out of the pixel loops, so a texel is still
one index load and one colour load. Fill rate and the emitted far plane are identical
between the monochrome and colour runs, frame for frame: this buys colour with
indirection, not with bandwidth.

## The contract — `tools/mat_test.c`, seven checks

| Claim | Its own measurement |
|---|---|
| packing clamps instead of masking | `31/63/31 -> FFFF, 40/70/40 -> FFFF` |
| a ramp hits both ends and never reverses | `ends 1086/E718, 24 entries monotone=1` |
| a tint clamps and leaves index 0 transparent | `idx0 0000, dark->5102, bright->FFFE` |
| a wall is grey and a figure is saturated | `stone chroma <= 4, figure chroma >= 26` |
| every figure fill is far from every lit wall shade | `closest pair 55 apart` |
| a bank fills to `MS_MAT_MAX` (16) and refuses one more | `n=16 of 16, add past cap -> -1` |
| one texture through two palettes is two materials | `41 apart` |

The fill is checked against the lit half of each ramp (entries 6..20), not all 24. In
5/6/5 the dark end of every material is within a few units of the dark end of every
other, and that is not a defect to tune away -- it is why a figure's first palette
entry is an **outline** rather than a colour. The silhouette does that work, and a
1-pixel outline at index 1 costs nothing to draw.

## Three tests that lied before this one told the truth

1. **8-bit numbers into the 5/6/5 packer.** Everything clamped to near-white, every
   material became identical, and the check meant to catch camouflage was itself
   camoflagued. There are now two authoring entry points and the distinction is the
   API's job: `ms_mat_rgb` takes 5/6/5, `ms_mat_rgb8` takes 0..255.
2. **Orange against sand.** A bright orange figure measured 33 units from the lit sand
   pillar; brightening its limbs made it worse (23), because it was competing with the
   pillar for the same hue. The fix was art, not a threshold: the figure became gold
   and now sits 55 units away. An object that could be, must own a hue the
   architecture does not use.
3. **A control that never ran.** `--mono` set every surface to palette 0 *after*
   `ms_r3d_init` had copied the world, so the "one palette" render was secretly the
   eight-palette render and the two videos came out byte-identical. A control that
   silently equals the treatment is not a control.

## Two palette modules, deliberately

`ms_pal` (PLAT-036) is the PPU's: sixteen-colour banks, cycling, per-plane shift, all
declared in the manifest. `ms_mat` is the 3D layer's: 256-entry materials that a
surface names. Different jobs, different lifetimes, separate modules -- this commit
learned that the hard way by overwriting `ms_pal.h` before noticing it existed, which
is a good argument for the separation being real rather than a naming coincidence.

## Not here

- No dithering between palettes: a surface is one palette, and a gradient is a ramp.
- No per-frame tint in the 3D path. A damage flash or a night version is a second
  palette and an index, not a multiply per texel.
- Index 0 stays transparent, and `ms_mat_hue` refuses to tint it, because a tinted
  "transparent" is a coloured box around every sprite.

## Using it

```c
ms_mat_ramp(pal, 1, 20, dark, light);   /* a material, in one line              */
ms_mat_hue(dst, pal, -4, -2, +1);       /* the same wall, in shadow             */
ms_mat_chroma(c);                       /* is this object going to blend in?    */
ms_mat_dist(fig, wall);                 /* how far apart, before anything draws */
```
