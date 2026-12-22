# 32 — Content rating: three tiers, self-applied

**Status:** decided in principle, names and iconography TBD. No code, no
manifest field yet (PLAT-032).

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

## Enforcement

1. A `rating=` field in the cart manifest, with no default. A cart that omits it
   fails to build (PLAT-032). No silent "unrated" state: the absence of a value
   is the bug.
2. The launcher renders the tier before the cart boots, full-screen, ≥ 1 s,
   dismissible by any button.
3. A listing, README or storefront that names a game must state its tier.
4. The tier is part of the cart's identity, so a mod that adds gore changes the
   tier, and changing the tier is a visible diff.

## Honest limits

- A self-applied tier is a **courtesy label, not a legal shield.** Some
  storefronts, consoles and jurisdictions require an official rating before
  distribution; if this project ever distributes through one, that requirement
  sits on top of these tiers rather than being replaced by them.
- Tier assignment is a judgement, and judgements get argued. The rule that keeps
  it honest: the tier describes what the work is *marketing*, not the worst
  frame in it.
- No tier is a promise about who will play it. Parental controls are a platform
  feature (a PIN gate on Tier 3 carts), not a rating.
