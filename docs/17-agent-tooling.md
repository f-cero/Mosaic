# 17 — Agent tooling: what the MCP server needs to be useful

Status: **plan + tier 1 implemented.** This document is the wishlist, written by
the consumer, and the order it gets built in.

## 0. Why this exists

The suite ships an importer (`swf_*`), an assembler (`ms_*`), and a renderer
(`ppv_render`). All of them **produce**. None of them let the author **perceive**
or **cost** what was produced, so every loop ends with a human looking at a PNG
and saying "the background is black".

The SWF port stalled for one reason: conversion said `240/440 shapes` and there
was no way to ask *which* 200, *where* they stopped, or what the display list
looked like at frame 90. That is a tooling gap, not a decoding problem.

Two principles follow.

1. **Text first, image second.** Every visual tool returns a machine-readable
   summary and optionally a render. `{"coverage":0.117,"blobs":3,"colors":9}` is
   cheaper and more accurate than my reading of a 240×180 sprite crop.
2. **Localise the failure.** An error names the thing, the place, and the likely
   fix. `unknown node type 'playsfx' at line 14` costs one edit; a stack dump
   costs four rounds of guessing.

## 1. Tier 1 — the loop (shipped)

| tool | what it answers |
|---|---|
| `ms_run` | did it run, how many frames, entities, audio energy, error |
| `ms_trace` | per-frame entity state, pc, framebuffer hash, events |
| `ms_frame_stats` | coverage, palette census, connected blobs, bboxes |
| `ms_frame_diff` | did my edit change the frame, and where |
| `ms_zoom` | crop + nearest upscale, for the one region I care about |

CLI behind them: `mosaic run --script --trace --shot FRAME=PATH --json`,
plus `tools/mcp/mosaic_probe.py stats|diff|zoom|trace` for shell use.

## 2. Tier 2 — import surgery

| tool | why it matters |
|---|---|
| `ms_import_report` | bucket every dropped shape by `(tag, offset, last-good state, style context)`; one specimen per bucket. 200 failures are 4–6 causes. |
| `ms_scene_view` | the display list, semantically: depth, char id, resolved to `texture 7` / `shape 42 paths` / `text PLAY` / `button`. Would have shown "the background is a bitmap *character*, not a fill" in one call. |
| `ms_asset_map` | every source character → did it reach the cart, is it orphaned, is it button-only. Answers "1 of 174 bitmaps banked" in seconds. |
| `ms_scene_patch` | declarative edits to a converted cart, so changing one placement is not a re-run of a 440-shape conversion. |
| `ms_avm1_lift` | frame scripts → readable pseudocode. Porting becomes translation, not archaeology. |
| `ms_shape_fix` | one shape id → edge list, the point decoding stopped, the tag bytes. |

## 3. Tier 3 — authoring leverage

| tool | why |
|---|---|
| `ms_scaffold` | spec → a `.mpj` that already builds. Every later edit is a diff against something valid. |
| `ms_test` | assertions over a scripted run (`player.x < 100`, hash stability on double run). |
| `ms_budget` | ROM / VRAM / voices / per-frame instructions, and which budget overruns by how much. |
| `ms_palette`, `ms_sprite`, `ms_tileset` | quantise to the device gamut; wrap `convert` with a report. |
| `ms_golden` | record frame hashes, compare on rebuild. |

## 4. Tier 4 — media

| tool | why |
|---|---|
| `ms_video_plan` | bytes/frame and cart cost before encoding. |
| `ms_video_encode` | production encoder: source-aligned map, `PAN` frames for camera motion, `INTRA` every ≤240, audio as SMF. |
| `ms_video_storyboard` | contact sheet with frame numbers burned in. |
| `ms_music_compose` | brief → SMF honouring 12 melodic + 4 SFX voices, GM-lite programs, channel 9 drums. |
| `ms_music_critic` | polyphony histogram, register collisions, dynamic arc, motif recurrence; then render → re-analyse. |
| `ms_music_loop` | loop seam verification. |

## 5. Tier 5 — platform truth

| tool | why |
|---|---|
| `ms_split` | which module runs on which chip, what crosses the link per frame. |
| `ms_link_sim` | replay a trace through the link model; frames dropped, join cost. |
| `ms_balance` | N simulated playthroughs, success/death curves. |
| `ms_savestate` | save image round-trip through the delta path. |

## 6. Safety

Any tool that writes files writes inside a project-local `artifacts/` directory
and refuses absolute paths outside the project. `ms_run` gets a temp workdir.
`flash_write` keeps its `MOSAIC_MCP_ALLOW_FLASH=1` gate, and so does anything
new that touches hardware.

## Tier 1.5 (added while debugging case 19)

* `--map FILE` on `build` — sidecar `{pc, node, kind, type}` table, so a trace
  can name the node instead of a byte offset.
* `--optrace FILE` on `run` — one JSON line per executed instruction
  (`f, i, pc, op, a, b, c`). Costs one pointer check per op when disabled.
* `ms_vm_set_trace(vm, fn, ud)` — the core hook both of the above sit on.
* Opcode names are not in the binary yet; the reader keeps the table
  (`docs/03` order) and joins on `pc`.
* `--optrace-frames A-B` takes an inclusive window; the old prescan used `atoi`
  on the whole token (`"3-6"` → 3, upper bound 0) and filtered everything out.
