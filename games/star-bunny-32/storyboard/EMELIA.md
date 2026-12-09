# EMELIA.md — canonical character prompt

Every generative render of Emelia — storyboard, tile art, sprite study,
keyframe — MUST start from the block below, unmodified, then append only the
scene-specific SUFFIX. If a render drifts, fix the render, not the canon.

## The canon (do not edit in place — version with the director)

```
Emelia, a 19-year-old anthropomorphic white rabbit girl. Fur is snow
white (pure white, no cream/beige tint). Long layered pink hair falling
just past her shoulders, the layers feathered and voluminous. Two tall
rabbit ears rising from her hair, one ear slightly bent at the tip.
Large calm hazel eyes. Small pink nose.
```

## Style canon (append to every render)

```
16-bit era pixel art, 320x240 handheld console aesthetic, limited palette
of 32 colours, crisp pixel edges, flat shading with one light source,
handheld-consumer CRT look, no anti-aliasing artefacts, no gradients, no
text, no letters, no numbers, no watermarks, no signature.
```

## Scene suffixes

### S-WEDDING (shots 10, 13, 14)
```
Wearing a stunning yet elegant white wedding dress with a fitted bodice,
short veil pinned beneath her ears (the ears poke through the veil), small
pearl details, holding a bouquet of pale pink and white flowers.
```

### S-BRIDE-TEARS (shot 15 viewport overlay)
```
Wearing the wedding dress; eyes brimming with tears, cheeks wet, expression
of helpless devastation; seen through the curved glass of an escape pod
viewport.
```

### S-PILOT (post-intro; sprite/mugshot for gameplay)
```
Wearing a slate-grey flight suit with rolled sleeves, patches removed,
white rabbit fur at the collar, fingerless gloves, headset around her ears.
```

## Consistency checklist (run on every render before accepting)

- [ ] snow-white fur (pure white — director correction 2026-12-08: NOT cream, NOT beige, NOT grey)
- [ ] pink hair, layered, past shoulders — never styled up or shortened
- [ ] ONE ear slightly bent at the tip (the tell)
- [ ] hazel eyes (not blue, not red)
- [ ] ears OUTSIDE/OVER the veil in S-WEDDING
- [ ] 32-colour flat-shaded style; no gradient bloom
- [ ] no text baked into the image

## Known model quirks

- The image model tends to: add jewellery, make the dress strapless-lace
  modern-bridal, render the ears UNDER the veil, give blue eyes, and bake
  shot labels as literal text. The checklist catches all of these.
- Outputs may be JPEG despite a .png filename — verify with
  `magick identify` and re-encode to true PNG.
