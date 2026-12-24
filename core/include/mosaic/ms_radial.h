/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_radial.h: the encoder-driven radial (PLAT-063, docs/61).
 *
 * A ring of up to 24 entries that a player picks while the game keeps running:
 * the encoder turns the knob to move the highlight, the knob's push commits it.
 * Two games want the same widget with a different payload — Current Conflict's
 * squad orders (CC-8: eight orders) and Open House's phrase chat (OH-4: up to
 * twenty-four phrases) — so the widget is the platform layer and the payload is
 * just the committed index. What index 3 MEANS is the cart's business.
 *
 * There is no menu pause: the ring is drawn over the running game, the cart
 * keeps stepping its own simulation, and it learns the choice on the frame
 * ms_radial_step returns an index instead of MS_RADIAL_OPEN.
 *
 * How a selection commits, in order of preference:
 *
 *   1. a press that is not the press that opened the ring (press, release,
 *      turn, press) — the explicit commit;
 *   2. the knob going still for `idle_frames` (default 45 = 0.75 s) — the
 *      flick-and-let-go commit. The clock is paused while the knob is held
 *      down, so a player thinking with the button down is never timed out.
 *
 * The entries are cart data: a manifest `radial=` record names the sprite
 * frames (in one sprite sheet) the icons are drawn from. The engine draws the
 * ring itself, into the top of the OAM table — the cart's own sprites are
 * capped at MS_MAX_SPRITES - n while the ring is up, so a busy scene can never
 * push the widget off the sprite limit. The lit entry is drawn in palette slot
 * `hipal` (default 1) so one sheet can carry a normal and a highlight variant
 * of every icon.
 */
#ifndef MOSAIC_MS_RADIAL_H
#define MOSAIC_MS_RADIAL_H
#include <stdint.h>

#define MS_RADIAL_MAX 24
#define MS_RADIAL_LABEL_MAX 16    /* label bytes incl. NUL: 15 printable chars  */

/* ms_radial_step's two non-commit answers. A committed index is 0..n-1. */
#define MS_RADIAL_OPEN   (-1)     /* the ring is up; nothing committed yet */
#define MS_RADIAL_CLOSED (-2)     /* no ring is up                            */

#define MS_RADIAL_DETENTS_DEFAULT 1u
#define MS_RADIAL_IDLE_DEFAULT    45u   /* frames: 0.75 s at 60 Hz */

typedef struct {
    uint8_t  n;                      /* entries, 1..MS_RADIAL_MAX                */
    uint8_t  frames[MS_RADIAL_MAX];  /* sprite frame per entry (sheet below)     */
    uint8_t  sheet;                  /* sprite sheet index the frames live in    */
    uint8_t  hipal;                  /* pal_slot of the lit entry (0 = no tint)  */
    uint8_t  detents;                /* knob detents per entry step (1..8)       */
    uint16_t idle_frames;            /* still frames before auto-commit (0 = off) */
    int16_t  cx, cy;                 /* ring centre, px (-1 = screen centre)     */
    int16_t  radius;                 /* ring radius, px                          */
    /* PLAT-063 labels (docs/61): one per entry, drawn by ms_radial_labels on
     * the PPU's overlay text plane. n_labels may be < n or 0 (no labels). */
    uint8_t  n_labels;
    char     labels[MS_RADIAL_MAX][MS_RADIAL_LABEL_MAX];
    uint8_t  lslot;                  /* pal_bg slots: normal lslot, lit lslot+1  */
} ms_radial_cfg_t;

typedef struct {
    uint8_t  open;        /* 1 while the ring is up                            */
    uint8_t  n;           /* entries the open ring was given                   */
    uint8_t  sel;         /* the lit entry                                     */
    uint8_t  last;        /* the last committed entry (the next open starts here) */
    int8_t   acc;         /* detents saved toward the next step                */
    uint8_t  push_ok;     /* the opening press was let go: a press may commit  */
    uint8_t  push_prev;   /* the knob's push on the previous frame             */
    uint16_t idle;        /* frames the knob has been still (and up)           */
} ms_radial_t;

/* The defaults a `radial=` record starts from. */
void ms_radial_defaults(ms_radial_cfg_t *c);

/* The `radial=` manifest record, space-separated key=value tokens:
 *
 *   radial=frames=4,5,6,7,8,9,10,11 sheet=0 radius=56 hipal=1 detents=1 idle=45
 *   radial=frames=0,1,2,3 labels=ATTACK,DEFEND,HOLD,WAIT lslot=2
 *
 * `frames` is required (1..24 frame indices); everything else may be omitted.
 * `labels=` is a comma list, one label per entry (fewer is fine, an empty item
 * is "no label", at most 15 printable ASCII chars, no spaces — more labels
 * than entries is refused). `lslot=0..6` picks the pal_bg slot for normal
 * labels; the lit entry's label uses lslot+1.
 * Returns 0 and writes `c`; an unknown key, a missing frames= or a value out
 * of range returns -1 and leaves `c` untouched. */
int  ms_radial_cfg_parse(ms_radial_cfg_t *c, const char *record);

void ms_radial_init(ms_radial_t *r);

/* Open the ring. `start` is the entry lit first: 0..n-1, or < 0 to resume at
 * the last committed entry. Returns the lit entry, or -1 when the cart's
 * config has no entries (nothing opens). The press that is down on the opening
 * frame is swallowed: it cannot also be the commit press. */
int  ms_radial_open(ms_radial_t *r, const ms_radial_cfg_t *c, int start);

/* Step one frame with this frame's encoder detents and the knob's push level.
 * Returns the committed index (0..n-1) on the frame it commits (the ring
 * closes), MS_RADIAL_OPEN while the ring is still up, or MS_RADIAL_CLOSED. */
int  ms_radial_step(ms_radial_t *r, const ms_radial_cfg_t *c, int16_t enc_delta, uint8_t push);

/* The lit entry, or -1 when no ring is up. */
int  ms_radial_lit(const ms_radial_t *r);

/* Where entry i's centre sits on screen. Entry 0 is at the top, entries run
 * clockwise. Returns 0, or -1 when i is out of range. */
int  ms_radial_xy(const ms_radial_cfg_t *c, int i, int sw, int sh, int16_t *x, int16_t *y);

#endif
