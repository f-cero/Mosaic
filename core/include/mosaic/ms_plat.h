/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_plat.h: the platformer runtime (UB-001 / UB-003 / UB-004).
 *
 * This is the first gameplay module that is a *game* rather than a demo: it
 * owns a player body, a tile-collision query with the four surface kinds the
 * design needs, the six verbs Unbalanced is built on, and one actor.
 *
 * It deliberately knows nothing about the PPU, the synth or the VM. It takes a
 * pad state, steps one 60 Hz frame, and reports what happened as an event mask;
 * the shell decides what a jump sounds like and what a husk looks like.
 */
#ifndef MOSAIC_MS_PLAT_H
#define MOSAIC_MS_PLAT_H
#include "mosaic/ms_types.h"
#include "mosaic/ms_input.h"

/* Cell kinds. One byte per 8x8 cell, authored as text (`room=` in the project). */
enum {
    MS_CELL_EMPTY   = 0,
    MS_CELL_SOLID   = 1,   /* blocks from every side                        */
    MS_CELL_ONEWAY  = 2,   /* stand on it, pass through it from below/side  */
    MS_CELL_SLOPE_R = 3,   /* surface rises to the right (walk right = up)   */
    MS_CELL_SLOPE_L = 4,   /* surface rises to the left                      */
    MS_CELL_HAZARD  = 5    /* spikes: not solid, hurts on contact            */
};

/* Actor kinds. One for now: UB-004 asks for one enemy, and a second kind is a
 * new behaviour, not a new number. */
enum { MS_ACT_HUSK = 0 };

#define MS_ROOM_MAX_ACTORS 16

/* An actor's spawn, in cell coordinates. Authored as 'E' in the room text, so
 * placement lives in the same grid as the collision it has to respect. */
/* UB-002 / FR-2: an actor declares its track instead of C picking a frame.
 * `anim_base` points into the cart's MS_A_ANIM table and the states are stored
 * consecutively in MS_ACT_* order, so state N is record anim_base + N. 0xFF
 * means "no track": the drawing side falls back to a static frame. */
#define MS_ANIM_NONE 0xFF
typedef struct { uint8_t x, y, kind, dir, anim_base, sheet; } ms_actor_spawn_t;

/* ---- frame events (FR-2, second layer) ---------------------------------- *
 * A track can say what a frame *means*: this one is a footstep, this one opens
 * the window where a committed move may be cancelled. Events are keyed on
 * (animation record, frame index) because a frame index is the thing an animator
 * can point at; the clock that reaches it stays the runtime's business.
 *
 * An event fires on the frame *becoming* current, so it fires once per arrival -
 * a track that holds one frame fires once, not every tick. A single-frame track
 * therefore cannot carry an event at all, which is a property, not a bug: there
 * is no frame change to hang it on.
 */
enum {
    MS_TEV_FOOTSTEP     = 1u << 0,   /* a foot is planted: play the step     */
    MS_TEV_CANCEL_OPEN  = 1u << 1,   /* committed move may now be cancelled  */
    MS_TEV_CANCEL_CLOSE = 1u << 2,   /* and now it may not                   */
    MS_TEV_HIT          = 1u << 3    /* the frame that deals damage          */
};
typedef struct { uint8_t anim, frame, event, res; } ms_anim_event_t;

typedef struct {
    uint16_t w, h;            /* cells                                     */
    uint8_t  cell[40 * 30];   /* w*h flags; fixed cap keeps it cart-sized  */
    uint8_t  n_spawn;
    uint8_t  player_anim;     /* the player's track base (UB-002)          */
    uint8_t  player_sheet;
    ms_actor_spawn_t spawn[MS_ROOM_MAX_ACTORS];
} ms_room_t;

/* ---- actor behaviour states ---------------------------------------------- */
enum {
    MS_ACT_WALK    = 0,   /* patrol: walk, turn at walls, ledges, spikes    */
    MS_ACT_WINDUP  = 1,   /* the telegraph: stands still, flares, 30 frames */
    MS_ACT_STRIKE  = 2,   /* the lunge: committed, hurts on contact         */
    MS_ACT_RECOVER = 3,   /* the punish window: harmless, cannot hurt       */
    MS_ACT_DEAD    = 4    /* 12-frame death, then it is gone                */
};

/* UB-004's readability contract, as numbers rather than adjectives. Published
 * here so the test asserts them and a HUD can draw its read-bar from the same
 * source instead of a copy that drifts. */
#define MS_ACT_SIGHT          56   /* px. Within this, a husk commits      */
#define MS_ACT_WINDUP_FRAMES  30   /* 0.5 s of warning before it moves     */
#define MS_ACT_STRIKE_FRAMES  14   /* lunge length: 14 * 3.4 px = 48 px    */
#define MS_ACT_RECOVER_FRAMES 36   /* 0.6 s where hitting it is free       */
/* Reading of the three visual states, which is the whole of UB-004:
 *   grey body, red eyes  = walking, cannot hurt you
 *   amber body           = winding up, will lunge in 30 frames
 *   body, eyes dark      = exposed, free to hit
 * Only the lunge deals damage. Contact with a husk that did not flash is safe. */

typedef struct {
    ms_fix  x, y;          /* feet centre, 16.16                          */
    ms_fix  vx;
    uint8_t kind, state, face, t, alive;
    uint8_t anim_base, sheet;
    uint8_t anim_t;        /* frames spent in the current state            */
} ms_actor_t;

/* Per-frame events, so the shell can make sound without the physics knowing. */
enum {
    MS_PEV_JUMP     = 1u << 0,
    MS_PEV_DJUMP    = 1u << 1,
    MS_PEV_DASH     = 1u << 2,
    MS_PEV_LAND     = 1u << 3,
    MS_PEV_SHOOT    = 1u << 4,
    MS_PEV_SPIN     = 1u << 5,
    MS_PEV_HURT     = 1u << 6,
    MS_PEV_WALLJUMP = 1u << 7,
    MS_PEV_KILL     = 1u << 8,
    MS_PEV_CANCEL   = 1u << 9    /* a committed move was cancelled early  */
};

typedef struct {
    ms_fix  x, y;          /* feet centre, 16.16                          */
    ms_fix  vx, vy;
    uint8_t face;          /* 1 = right                                   */
    uint8_t on_ground, jumps, cling, dashing, sliding, spinning;
    uint8_t dash_t, dash_cd, slide_t, spin_t, spin_cd, shoot_cd, invuln;
    uint8_t coyote, buffer, hp, alive;
    uint8_t anim_t, anim_key;   /* animation clock, and which track it is   */
    uint8_t anim_frame;         /* frame the clock last reported (0xFF = none) */
    uint8_t ev;                 /* MS_TEV_* that fired this frame           */
    uint8_t cancel_ok;          /* inside an open cancel window             */
    ms_fix  dash_dir;
    int16_t spawn_x, spawn_y;   /* pixel coords of the last safe ground    */
} ms_plat_player_t;

typedef struct {
    ms_room_t room;
    ms_plat_player_t p;
    ms_actor_t act[MS_ROOM_MAX_ACTORS];
    uint8_t  n_act, player_anim, player_sheet;  /* copied from the room */
    const ms_anim_t *anims; uint16_t anim_count;      /* the cart's table */
    const ms_anim_event_t *evs; uint8_t ev_count;     /* its event list  */
    int16_t  cam_x, cam_y;
    uint32_t frame;
    uint16_t events;
} ms_plat_t;

/* Parse a room from text: '#' solid, '-' one-way, '/' '\' slopes, '^' hazard,
 * 'P' spawn, 'E' an actor, '.' or anything else empty. Rows are newline
 * separated; the largest row width defines w and the row count defines h
 * (padding with empty). P and E are markers: they occupy no cell, so the
 * collision grid and the art grid stay the same grid.
 * Returns 1 when a spawn was found, 0 when only geometry parsed, <0 on error. */
int  ms_room_parse(ms_room_t *r, const char *text, int *spawn_x, int *spawn_y);

/* Packed cart form. Three shapes decode, told apart by size alone:
 *   v0  u16 w|u16 h|u16 sx|u16 sy|cells                                  (no actors)
 *   v1  ... | u8 n | n*(x,y,kind,dir)                                    (4-byte records)
 *   v2  ... | u8 player_anim|u8 player_sheet|u8 n | n*(x,y,kind,dir,anim_base,sheet)
 * v2 is what the build writes; v0/v1 still decode so older carts keep playing. */
int  ms_room_unpack(ms_room_t *r, const void *data, size_t size,
                    int *spawn_x, int *spawn_y);

void ms_plat_spawn(ms_plat_t *pl, const ms_room_t *room, int px, int py);

/* Hand the runtime the cart's animation table and event list. Both are borrowed,
 * not copied: cart data outlives the run. Without them a track still animates
 * (the room carries the base) but no frame can mean anything. */
void ms_plat_set_tracks(ms_plat_t *pl, const ms_anim_t *anims, uint16_t count);
void ms_plat_set_events(ms_plat_t *pl, const ms_anim_event_t *evs, uint8_t count);
void ms_plat_update(ms_plat_t *pl, const ms_input_t *in);

/* PLAT-035 query, exposed for tools: is this pixel inside a blocking cell? */
int  ms_room_solid(const ms_room_t *r, int px, int py);

/* ---- mutable cells (PLAT-034) -------------------------------------------- *
 * The room is COPIED into ms_plat_t at spawn, so pl->room.cell is a RAM shadow
 * of the level. That copy was not written for this feature, but it is what
 * makes the feature possible at all: on hardware the cart's room asset sits in
 * flash and cannot be written, so a door that opens has to live in the copy or
 * it cannot exist. Nothing here writes to the cart.
 *
 * `ms_plat_cell_set` is the ONE mutation point, and it is one on purpose. Three
 * things read a cell and must never disagree: collision (ms_room_solid), sight
 * (the husk, and the host's per-seat filter, both via ms_occ over this same
 * array), and the level's own logic. Two mutation points would eventually
 * produce a door that blocks movement but not bullets.
 *
 * Returns the value the cell had, or -1 for "I did not write that": out of
 * bounds, or a value that is not one of MS_CELL_*. A cart cannot invent a cell
 * kind, because nothing downstream would know how to be a wall for it.
 *
 * Closing a cell on somebody is legal and it does not kill them: the runtime
 * pushes any body whose box overlaps the newly solid cell out along its
 * shallowest axis, and leaves it there if all four ways are blocked. A crushed
 * body would need a death rule, and a death rule that fires because a level
 * designer moved a door is a bug report, not a mechanic.
 */
int  ms_plat_cell_get(const ms_plat_t *pl, int cx, int cy);
int  ms_plat_cell_set(ms_plat_t *pl, int cx, int cy, int value);

/* ---- work counters (PLAT-004 follow-up) ---------------------------------- *
 * `mosaic budget` has to answer "what does this frame cost" for a cart whose
 * logic is the platformer runtime rather than bytecode. VM instructions do not
 * exist for such a cart, so the runtime reports its own work instead: cells
 * read (every collision and sight query goes through one reader), one-pixel
 * movement substeps resolved, actor-frames stepped, and the sprite blits the
 * shell performs on the runtime's behalf.
 *
 * Sprite cost is not here: plat_draw pushes OAM entries and the PPU's own
 * coverage counters already see every pixel it tests and writes.
 *
 * These are counters, not costs: the per-unit cost table lives in
 * tools/budget_main.c, where it can be argued with in one place. Counters are
 * observational only — nothing in the runtime reads them, so a counter cannot
 * change what a frame does, and two runs still produce the same world.
 *
 * One runtime per process is the assumption, and it holds for every caller:
 * budget, run, validate and the host each step one ms_plat_t. */
typedef struct {
    uint64_t probe;    /* cells read                           */
    uint64_t sweep;    /* one-pixel movement substeps resolved */
    uint64_t actor;    /* actor-frames stepped                 */
} ms_plat_stat_t;

void ms_plat_stat_reset(void);
ms_plat_stat_t ms_plat_stat_get(void);

/* The same write, addressed in world pixels, for a cartridge that collides a
 * bullet rather than knowing the grid: -1 when the pixel is outside the level. */
int  ms_plat_cell_set_px(ms_plat_t *pl, int px, int py, int value);

#endif
