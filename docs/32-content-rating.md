# 32 — Content rating: three tiers, self-applied

**Status:** decided in principle, names and iconography TBD. `rating=` is in
the manifest with `red` as the default (implemented 2026-12-22); the launcher
badge is not built yet (PLAT-032).

The project does not submit to the ESRB or PEGI. It applies its own three-tier
label, shown on the cart, in the launcher, and on any listing.

## The three tiers

| Tier | Colour | Working name (TBD) | Meaning |
|---|---|---|---|
| 1 | **Green** | *(TBD)* | Wholesome. Cartoon or slapstick violence only, no blood, no sexual content, no substance use, no gambling. Safe for a child to pick up. |
| 2 | **Yellow** | *(TBD)* | Adultish. Realistic violence without gore, mature themes, crime, references to drugs or alcohol, mild language. Aimed at adults, not concealed from them. |
| 3 | **Red** | *(TBD)* | "Basically porn." Not necessarily sexual: graphic violence, gore, explicit sexual content, or hard-drug use depicted as play. Material whose *appeal is the explicitness*. |

The brief's own framing is the definition: high violence is "basically just a
different kind of porn" — the tier is about **what the work is selling**, not a
checklist of acts. Tier 3 means the explicitness is the point.

Names and iconography are open. Red/yellow/green is the working scheme because
it needs no literacy and no legend.

## Where the current five games land

| Game | Tier | Reason |
|---|---|---|
| Current Conflict | **Yellow** | Realistic military violence, human targets, bleed-out. No gore as shipped. Would become Red if dismemberment or lingering gore is added. |
| Lambda of Doom: Tournament | **Yellow** | Stylised, comedic violence against monsters; the gore is a joke, not a selling point. |
| Full Send | **Yellow** | Crime campaign, drug references, vehicle theft. Racing violence is non-graphic. |
| Unbalanced | **Green** | Cartoon violence, no blood, no themes. |
| Open House | **Green** | Explicitly wholesome by design — no shop, no combat, no scarcity. |

## How the tier is carried

1. **`rating=` in the cart manifest, default `red`.** A cart with no declared
   tier — or an unreadable one — is treated as the most restricted tier. Unknown
   content reads as "assume the worst", never as a blank field.
2. **Nothing is enforced.** The build does not fail, the launcher does not lock,
   there is no PIN gate and no parental control in the platform. The tier is a
   label on a cart, and it renders before the cart boots: full-screen, ≥ 1 s,
   dismissible by any button.
3. A listing, README or storefront that names a game states its tier.
4. The tier is part of the cart's identity: a mod that adds gore changes the
   tier, and changing it is a visible diff in the manifest.

## What this is not

- **It is not enforcement, and it is not a legal shield.** These are advisory
  data points. They do not replace parental care, they do not gate a device, and
  a self-applied tier carries no regulatory weight. Some storefronts and
  jurisdictions require an official rating before distribution; if this project
  ever distributes through one, that requirement sits on top of these tiers
  rather than being replaced by them.
- **The audience is adults.** The tiers exist for the fringe case: a technically
  capable kid builds a console, and the parent looking at that device deserves
  to see what is on it without reading a design document. Red / yellow / green
  needs no legend and no literacy.
- Tier assignment is a judgement, and the rule that keeps it honest: the tier
  describes what the work is *selling*, not the worst frame in it.
- No tier is a promise about who will play it, and no tier substitutes for a
  parent's own look at the screen.
