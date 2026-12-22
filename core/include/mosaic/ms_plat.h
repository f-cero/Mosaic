/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_plat.h: the platformer runtime (UB-001 / UB-003, PLAT-035).
 *
 * This is the first gameplay module that is a *game* rather than a demo: it
 * owns a player body, a tile-collision query with the four surface kinds the
 * design needs, and the six verbs Unbalanced is built on.
 *
 * It deliberately knows nothing about the PPU, the synth or the VM. It takes a
 * pad state, steps one 60 Hz frame, and reports what happened as an event mask;
 * the shell decides what a jump sounds like.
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

typedef struct {
    uint16_t w, h;            /* cells                                     */
    uint8_t  cell[40 * 30];   /* w*h flags; fixed cap keeps it cart-sized  */
} ms_room_t;

/* Per-frame events, so the shell can make sound without the physics knowing. */
enum {
    MS_PEV_JUMP     = 1u << 0,
    MS_PEV_DJUMP    = 1u << 1,
    MS_PEV_DASH     = 1u << 2,
    MS_PEV_LAND     = 1u << 3,
    MS_PEV_SHOOT    = 1u << 4,
    MS_PEV_SPIN     = 1u << 5,
    MS_PEV_HURT     = 1u << 6,
    MS_PEV_WALLJUMP = 1u << 7
};

typedef struct {
    ms_fix  x, y;          /* feet centre, 16.16                          */
    ms_fix  vx, vy;
    uint8_t face;          /* 1 = right                                   */
    uint8_t on_ground, jumps, cling, dashing, sliding, spinning;
    uint8_t dash_t, dash_cd, slide_t, spin_t, shoot_cd, invuln;
    uint8_t coyote, buffer, hp, alive;
    ms_fix  dash_dir;
    int16_t spawn_x, spawn_y;   /* pixel coords of the last safe ground    */
} ms_plat_player_t;

typedef struct {
    ms_room_t room;
    ms_plat_player_t p;
    int16_t  cam_x, cam_y;
    uint32_t frame;
    uint16_t events;
} ms_plat_t;

/* Parse a room from text: '#' solid, '-' one-way, '/' '\' slopes, '^' hazard,
 * 'P' spawn, '.' or anything else empty. Rows are newline separated; the
 * largest row width defines w and the row count defines h (padding with empty).
 * Returns 1 when a spawn was found, 0 when only geometry parsed, <0 on error. */
int  ms_room_parse(ms_room_t *r, const char *text, int *spawn_x, int *spawn_y);

/* Packed cart form: u16 w | u16 h | w*h bytes. */
int  ms_room_unpack(ms_room_t *r, const void *data, size_t size,
                    int *spawn_x, int *spawn_y);

void ms_plat_spawn(ms_plat_t *pl, const ms_room_t *room, int px, int py);
void ms_plat_update(ms_plat_t *pl, const ms_input_t *in);

/* PLAT-035 query, exposed for tools: is this pixel inside a blocking cell? */
int  ms_room_solid(const ms_room_t *r, int px, int py);

#endif
