# QFA — why this cart is `qfa=0`

This cart shipped `qfa=1` (160×120 render, integer ×2 upscale) for a while.
That was **not a design decision**: it was a frame-rate experiment on a CYD
(cheap yellow display) board while profiling, and the flag was never meant to
survive into a release. Reverted to `qfa=0` on 2026-12-22.

`mosaic build` now refuses `qfa=1` unless it is passed `--allow-qfa`, so a
profiling build cannot quietly become a shipped cart again (`QUALITY.md`
Rule 1, PLAT-003).

The CYD run still earned its keep: it is the only data we have on running a cart
on weaker hardware than the target console. When PLAT-043 (a runtime half-res
toggle, default off) exists, that measurement is what says whether the option is
worth offering and what it actually buys.
