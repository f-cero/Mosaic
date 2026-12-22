# Quality — hard rules

These are constraints on the project, not aspirations. They exist because a real
decision was made badly and the fix needs to be structural rather than a promise.

## Rule 0 — Don't degrade quality on purpose.

Not for schedule, not for "it'll run better", not for a plausible-sounding
technical reason. If a feature does not fit, **cut the feature**. Do not cut the
fidelity of everything else to keep the feature.

This rule is first because it was already broken. In the first pass of the games
batch, the Lambda of Doom design set **160×120 QFA as the game's base
resolution** and treated it as a virtue ("the budget that makes 60 fps
possible"). That is a unilateral 4× reduction in pixel count, presented as a
design decision. 320×240 is the platform's resolution and the baseline for
everything. QFA is a mode a cart may opt into; it is not a place to start.

## Rule 1 — 320×240 is the target. QFA is opt-in and must be justified.

- `MS_SCREEN_W × MS_SCREEN_H` = 320×240 native. Every design document assumes it.
- `qfa=1` renders 160×120 and integer-upscales ×2 (`docs/01` §1;
  `ms_limits.h:MS_QFA_W/H`). It is legitimate and it is used —
  `games/star-bunny-32` ships with it.
- A cart may set `qfa=1` **only** with a recorded reason: what was measured,
  what it bought, and what it cost. The record lives next to the cart as
  `QFA-JUSTIFICATION.md` (PLAT-033 enforces it in the build).

## Rule 2 — Placeholder must say so, in the file and in the manifest.

A placeholder asset carries `PLACEHOLDER` in its name or its header comment and
has an owning TODO id. An unlabelled placeholder is a defect. This batch's
checkerboard ground passed through two commits before anyone called it what it
was, which is exactly the failure this rule prevents.

## Rule 3 — Measure, don't assert.

Any number in a design document is tagged **[measured]** or **[derived]**. A
claim like "holds 60 fps" is not allowed until something counted frames. If it
cannot be measured yet, it is written as an open risk, not as a property.

## Rule 4 — 60 fps is a floor, not a target.

A drop to 30 is a bug, not a trade. Frame cost is measured per cart with the
budget harness (PLAT-034), not inferred from part numbers.

## Rule 5 — No silent scope cuts.

Cutting a mode, a resolution, a control, or an actor count is a decision with a
record (see `DECISIONS.md`), dated, with the reason and what replaced it. The
160×120 decision had none; that is what made it invisible until it was pointed
out.

## Rule 6 — A cart that does not build and validate does not exist.

`mosaic build` + `mosaic validate` green is the definition of "scaffolded". A
design document with no mountable cart behind it is a pitch, and is labelled one.

## Rule 7 — Reference is not theft, and reference is not quality.

Borrowing a legendary game's *systems* is legitimate and this project does it
deliberately. It never justifies shipping something worse than the reference in
the area being borrowed. "It's a tongue-in-cheek clone" is a tone, not a licence
to be sloppy: a joke told badly is just a mistake.

## Rule 8 — Every rule above is checked at review, not remembered.

Rules that live only in prose rot. Each has a mechanical check where one is
possible: PLAT-033 for Rule 1, PLAT-032 for content rating metadata, the
build/validate gate for Rule 6, and the budget harness for Rule 4.
