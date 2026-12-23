/* SPDX-License-Identifier: Apache-2.0 */
/* Checks for ms_occ.c (PLAT-026/030): one raycast, three shapes of world.
 *
 * The cases here are the ones that decide whether the query is trustworthy
 * enough to put a network filter on top of it: a wall one cell thick, a ray
 * that ends exactly on a wall, a target standing on a floor, a ray that grazes
 * a corner, and the polygon case a box test gets wrong. */
#include "mosaic/ms_occ.h"
#include "mosaic/ms_host.h"
#include <stdio.h>
#include <string.h>

static int fails, checks;

static void check(const char *name, int ok, const char *detail)
{
    checks++;
    if (!ok) fails++;
    printf("  %-60s %s   %s\n", name, ok ? "PASS" : "FAIL", detail ? detail : "");
}

/* A 6x3 room of 8 px cells, empty except the wall column given. */
static uint8_t cells[18];
static ms_occ_world_t grid_world(int wall_rows)
{
    memset(cells, 0, sizeof cells);
    for (int r = 0; r < 3; r++) if (wall_rows & (1 << r)) cells[r * 6 + 2] = 1;
    ms_occ_world_t w;
    ms_occ_grid_world(&w, cells, 6, 3, 8, 1u << 1);
    return w;
}

int main(void)
{
    printf("ms_occ: one occlusion query, three shapes of world\n\n");
    ms_occ_hit_t h;
    char buf[160];

    /* 1. an empty world sees everything ---------------------------------- */
    {
        ms_occ_world_t none;
        ms_occ_none(&none);
        check("no occluders: every ray is clear",
              ms_occ_clear(&none, 0, 0, 10000, -5000), "10k px ray");
    }

    /* 2. a wall one cell thick blocks, and reports where ----------------- */
    {
        ms_occ_world_t g = grid_world(7);        /* solid rows 0..2 = column 2 */
        const int blocked = ms_occ_ray(&g, 4, 12, 28, 12, &h);
        snprintf(buf, sizeof buf, "blocked=%d t=%u x=%d", blocked, h.t, h.x);
        check("a one-cell wall blocks, with a hit point", blocked && h.x >= 16 && h.x < 24, buf);
    }

    /* 3. the gap in that wall is a gap ----------------------------------- */
    {
        ms_occ_world_t g = grid_world(3);        /* rows 0,1 only */
        check("a gap in the wall is clear", ms_occ_clear(&g, 4, 20, 28, 20), "through row 2");
    }

    /* 4. a ray that ends exactly on a wall is clear ---------------------- */
    {
        ms_occ_world_t g = grid_world(7);
        check("a target touching a wall is not occluded by it",
              ms_occ_clear(&g, 4, 12, 16, 12), "segment ends on the boundary");
    }

    /* 5. the target's own cell is not an occluder ------------------------ */
    {
        ms_occ_world_t g = grid_world(7);
        check("a body inside geometry is a physics bug, not a sight rule",
              ms_occ_clear(&g, 4, 12, 20, 12), "target cell is solid");
    }

    /* 6. a camera inside a brush cell still sees out --------------------- */
    {
        ms_occ_world_t g = grid_world(7);
        check("the eye's own cell is not an occluder",
              ms_occ_clear(&g, 20, 12, 28, 12), "eye inside the wall's own cell");
    }

    /* 7. outside the world is a wall ------------------------------------- */
    {
        ms_occ_world_t g = grid_world(0);
        check("you cannot see past the edge of the world",
              !ms_occ_clear(&g, 4, 12, -20, 12), "ray leaves the grid");
    }

    /* 8. both directions agree ------------------------------------------- */
    {
        ms_occ_world_t g = grid_world(7);
        ms_occ_rect_t r = { 16, 0, 23, 23 };
        ms_occ_world_t rw;
        ms_occ_rect_world(&rw, &r, 1);
        check("grid and rect worlds agree a wall is a wall",
              !ms_occ_clear(&g, 4, 12, 28, 12) && !ms_occ_clear(&rw, 4, 12, 28, 12) &&
              !ms_occ_clear(&g, 28, 12, 4, 12) && !ms_occ_clear(&rw, 28, 12, 4, 12),
              "one cell thick, both ways");
    }

    /* 9. a rect beside the segment does not block ------------------------ */
    {
        ms_occ_rect_t r = { 40, 40, 60, 60 };
        ms_occ_world_t rw;
        ms_occ_rect_world(&rw, &r, 1);
        check("a box beside the ray does not block it",
              ms_occ_clear(&rw, 0, 0, 100, 0), "miss above the box");
    }

    /* 10. the polygon case a box test gets wrong ------------------------- */
    {
        const int32_t px[3] = { 100, 200, 100 }, py[3] = { 0, 100, 200 };
        (void)px; (void)py;
        ms_occ_world_t pw;
        ms_occ_poly_world(&pw, (const int32_t[]){100,200,100}, (const int32_t[]){0,100,200}, 3);
        ms_occ_rect_t r = { 100, 0, 200, 200 };
        ms_occ_world_t rw;
        ms_occ_rect_world(&rw, &r, 1);
        const int tri_blocks = !ms_occ_clear(&pw, 0, 100, 300, 100);
        const int tri_misses = ms_occ_clear(&pw, 190, -10, 190, 10);
        const int box_blocks = !ms_occ_clear(&rw, 190, -10, 190, 10);
        snprintf(buf, sizeof buf, "triangle %d/%d, its bounding box %d",
                 tri_blocks, tri_misses, box_blocks);
        check("a triangle blocks its middle and misses its box's corner",
              tri_blocks && tri_misses && box_blocks, buf);
    }

    /* 11. winding does not matter ---------------------------------------- */
    {
        ms_occ_world_t a, b;
        ms_occ_poly_world(&a, (const int32_t[]){100,200,100}, (const int32_t[]){0,100,200}, 3);
        ms_occ_poly_world(&b, (const int32_t[]){100,100,200}, (const int32_t[]){200,0,100}, 3);
        check("a convex polygon answers the same in either winding",
              !ms_occ_clear(&a, 0, 100, 300, 100) && !ms_occ_clear(&b, 0, 100, 300, 100),
              "CW and CCW");
    }

    /* 12. determinism: the same question, twice -------------------------- */
    {
        ms_occ_world_t g = grid_world(7);
        ms_occ_hit_t h2;
        const int a = ms_occ_ray(&g, 3, 11, 31, 15, &h);
        const int b = ms_occ_ray(&g, 3, 11, 31, 15, &h2);
        check("the same ray answers the same twice",
              a == b && (!a || (h.t == h2.t && h.x == h2.x && h.y == h2.y)),
              "t and point");
    }

    /* 13. vision cone ----------------------------------------------------- */
    {
        ms_occ_world_t g = grid_world(0);
        const int in = ms_occ_cone(&g, 0, 0, 1, 0, 100, 30, 50, 10);
        const int out_angle = ms_occ_cone(&g, 0, 0, 1, 0, 100, 30, 10, 50);
        const int out_range = ms_occ_cone(&g, 0, 0, 1, 0, 100, 30, 200, 0);
        const int behind = ms_occ_cone(&g, 0, 0, 1, 0, 100, 30, -50, 0);
        snprintf(buf, sizeof buf, "in=%d angle=%d range=%d behind=%d", in, out_angle, out_range, behind);
        check("cone: inside yes; outside angle, range and behind no",
              in && !out_angle && !out_range && !behind, buf);
    }

    /* 14. in the cone but behind a wall ---------------------------------- */
    {
        ms_occ_world_t g = grid_world(7);
        check("in the cone but behind a wall is not visible",
              !ms_occ_cone(&g, 4, 12, 1, 0, 100, 45, 28, 12), "cone + occlusion");
    }

    /* 15. a sprite half behind a pillar is visible ----------------------- */
    {
        ms_occ_rect_t wall = { 16, 0, 23, 9 };
        ms_occ_rect_t body = { 26, 0, 34, 14 };
        ms_occ_world_t rw;
        ms_occ_rect_world(&rw, &wall, 1);
        const int vis = ms_occ_box_visible(&rw, 4, 7, &body);
        check("a shoulder past the pillar counts as visible", vis, "corner ray is clear");
    }

    /* 16. a sprite fully behind a wall is not ---------------------------- */
    {
        ms_occ_rect_t wall = { 16, -40, 23, 40 };
        ms_occ_rect_t body = { 26, 0, 34, 14 };
        ms_occ_world_t rw;
        ms_occ_rect_world(&rw, &wall, 1);
        check("a body fully behind a wall is not visible",
              !ms_occ_box_visible(&rw, 4, 7, &body), "all five rays blocked");
    }

    /* 17. camera pull-in -------------------------------------------------- */
    {
        ms_occ_rect_t wall = { 40, -20, 48, 20 };
        ms_occ_world_t rw;
        ms_occ_rect_world(&rw, &wall, 1);
        int32_t cx = 80, cy = 0;
        ms_occ_pull_in(&rw, 0, 0, &cx, &cy, 4);
        snprintf(buf, sizeof buf, "camera 80 -> %d", cx);
        check("a camera behind a wall is pulled to the near side", cx < 40 && cx > 0, buf);
        check("... and the pulled camera is not inside the wall",
              cx + 4 <= 40 || cx - 4 >= 48, "radius respected");
    }

    /* 18. a clear camera is left alone ----------------------------------- */
    {
        ms_occ_rect_t wall = { 40, 100, 48, 140 };
        ms_occ_world_t rw;
        ms_occ_rect_world(&rw, &wall, 1);
        int32_t cx = 80, cy = 0;
        ms_occ_pull_in(&rw, 0, 0, &cx, &cy, 4);
        check("a camera with a clear line keeps its place", cx == 80 && cy == 0, "unchanged");
    }

    /* 19. pull-in with no occluders --------------------------------------- */
    {
        ms_occ_world_t none;
        ms_occ_none(&none);
        int32_t cx = 80, cy = 0;
        ms_occ_pull_in(&none, 0, 0, &cx, &cy, 4);
        check("pull-in over an empty world is a no-op", cx == 80 && cy == 0, "unchanged");
    }

    /* 20-24. the rule the network filter is made of ---------------------- */
    {
        static uint8_t room[6 * 3];
        memset(room, 0, sizeof room);
        for (int r = 0; r < 3; r++) room[r * 6 + 2] = 1;     /* a wall column */
        ms_occ_world_t w;
        ms_occ_grid_world(&w, room, 6, 3, 8, 1u << 1);

        ms_net_ent_t truth[2], seen[MS_NET_MAX_ENT], out[2];
        uint32_t mask = 0;
        memset(seen, 0, sizeof seen);
        memset(truth, 0, sizeof truth);
        truth[0].id = 0; truth[0].x = 4;  truth[0].y = 14;
        truth[1].id = 1; truth[1].x = 40; truth[1].y = 14;   /* behind the wall */
        truth[1].flags = MS_NET_EF_ALIVE;

        int n = ms_host_filter_view(&w, 4, 6, truth, 2, 0, seen, &mask, out, 2);
        snprintf(buf, sizeof buf, "n=%d unseen=%d x=%d y=%d", n,
                 (out[1].flags & MS_NET_EF_UNSEEN) ? 1 : 0, out[1].x, out[1].y);
        check("a body never seen is served with no position at all",
              n == 2 && (out[1].flags & MS_NET_EF_UNSEEN) && out[1].x == 0 && out[1].y == 0, buf);
        check("your own body is never marked unseen",
              !(out[0].flags & MS_NET_EF_UNSEEN), "self id 0");

        /* walk round the wall: now it is visible, so the truth goes out */
        ms_host_filter_view(&w, 32, 6, truth, 2, 0, seen, &mask, out, 2);
        check("a body in line of sight is served live",
              !(out[1].flags & MS_NET_EF_UNSEEN) && out[1].x == 40, "x=40");

        /* it moves out of sight: what goes out is where it was last visible */
        truth[1].x = 52;
        ms_host_filter_view(&w, 4, 6, truth, 2, 0, seen, &mask, out, 2);
        snprintf(buf, sizeof buf, "served x=%d, live x=%d", out[1].x, truth[1].x);
        check("once seen, only the last visible position is served",
              (out[1].flags & MS_NET_EF_UNSEEN) && out[1].x == 40 && out[1].x != truth[1].x, buf);
    }

    printf("\n  %d checks, %d failures\n", checks, fails);
    if (!fails) printf("  all checks passed (0 failures)\n");
    return fails ? 1 : 0;
}
