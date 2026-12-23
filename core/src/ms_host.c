/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_host.c: see ms_host.h. */
#include <string.h>
#include "mosaic/ms_host.h"
#include "mosaic/ms_occ.h"
#include "mosaic/ms_plat.h"

int ms_host_open(ms_host_t *h, const uint8_t *cart_bytes, size_t len,
                 uint16_t *fb, void *arena, size_t arena_bytes)
{
    if (!h || !cart_bytes || !fb) return -1;
    memset(h, 0, sizeof(*h));

    const int mrc = ms_cart_mount(&h->cart, cart_bytes, len);
    if (mrc != MS_CART_OK) return mrc;

    ms_config_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.audio_hz = MS_AUDIO_HZ;
    cfg.voices = 16; cfg.music_voices = 12; cfg.sfx_voices = 4;
    if (ms_core_init(&h->core, &cfg, fb, arena, arena_bytes) != 0) return -1;

    /* The manifest can change the video mode and the QFA policy, and both are
     * baked into the core at init. So: load once to read the manifest, re-init
     * with it, then load again — the same two-pass dance `mosaic run` uses. */
    int rc = ms_game_load(&h->game, &h->cart, &h->core.ppu, &h->core.synth);
    if (rc != 0) return rc;
    cfg.mode = h->game.man.mode;
    cfg.qfa  = h->game.man.qfa;
    ms_core_shutdown(&h->core);
    if (ms_core_init(&h->core, &cfg, fb, arena, arena_bytes) != 0) return -1;
    h->core.ppu = h->game.ppu[0];
    rc = ms_game_load(&h->game, &h->cart, &h->core.ppu, &h->core.synth);
    if (rc != 0) return rc;

    ms_net_host_init(&h->net);
    return 0;
}

void ms_host_close(ms_host_t *h)
{
    if (!h) return;
    ms_game_free(&h->game);
    ms_core_shutdown(&h->core);
    memset(h, 0, sizeof(*h));
}

int ms_host_packet(ms_host_t *h, const uint8_t *buf, size_t len,
                   uint8_t *reply, size_t cap, size_t *reply_len)
{
    if (!h) return MS_NET_SHORT;
    return ms_net_host_recv(&h->net, buf, len, reply, cap, reply_len);
}

int ms_host_clients(const ms_host_t *h)
{
    int n = 0;
    if (!h) return 0;
    for (int i = 0; i < MS_NET_MAX_CLIENTS; i++) if (h->net.slot[i].connected) n++;
    return n;
}

const ms_input_t *ms_host_pad(const ms_host_t *h, int slot)
{
    if (!h || slot < 0 || slot >= MS_NET_MAX_CLIENTS) return NULL;
    return &h->pad[slot];
}

int ms_host_snapshot(const ms_host_t *h, ms_net_ent_t *ent, int cap)
{
    if (!h || !ent || cap <= 0) return -1;
    memset(ent, 0, sizeof(ms_net_ent_t) * (size_t)cap);
    int n = 0;

    if (h->game.has_plat) {
        const ms_plat_t *pl = &h->game.plat;
        const ms_plat_player_t *p = &pl->p;
        ms_net_ent_t *e = &ent[n++];
        e->id = (uint8_t)n - 1;
        e->x = (int16_t)(p->x >> 16);
        e->y = (int16_t)(p->y >> 16);
        e->flags = (uint8_t)((p->alive ? MS_NET_EF_ALIVE : 0) |
                             (p->face ? MS_NET_EF_FACE_R : 0) |
                             (p->on_ground ? MS_NET_EF_GROUND : 0));
        e->anim = p->anim_key;
        e->hp = p->hp;
        for (int i = 0; i < pl->n_act && n < cap; i++) {
            const ms_actor_t *a = &pl->act[i];
            if (!a->alive) continue;
            ms_net_ent_t *ea = &ent[n];
            ea->id = (uint8_t)n;
            ea->x = (int16_t)(a->x >> 16);
            ea->y = (int16_t)(a->y >> 16);
            ea->flags = (uint8_t)(MS_NET_EF_ALIVE |
                                  (a->face ? MS_NET_EF_FACE_R : 0) |
                                  (a->state == MS_ACT_STRIKE ? MS_NET_EF_HURTS : 0));
            ea->anim = a->state;
            ea->hp = a->t;
            n++;
        }
        return n;
    }

    /* Not a platformer: publish the arcade-style player the demo carts use. The
     * host knows no more about it than where it is and what mode it is in. */
    ms_net_ent_t *e = &ent[0];
    e->id = 0;
    e->x = h->game.player_x;
    e->y = h->game.player_y;
    e->flags = MS_NET_EF_ALIVE;
    e->anim = h->game.gameplay_mode;
    e->hp = 0;
    return 1;
}

void ms_host_world(const ms_host_t *h, ms_occ_world_t *w)
{
    if (!w) return;
    if (h && h->game.has_plat) {
        const ms_room_t *r = &h->game.plat.room;
        ms_occ_grid_world(w, r->cell, (int)r->w, (int)r->h, 8, 1u << MS_CELL_SOLID);
    } else {
        ms_occ_none(w);
    }
}

int ms_host_filter_view(const ms_occ_world_t *w, int32_t eye_x, int32_t eye_y,
                        const ms_net_ent_t *in, int n, int self_id,
                        ms_net_ent_t *seen, uint32_t *seen_mask,
                        ms_net_ent_t *out, int cap)
{
    if (!in || !out || n < 0) return 0;
    if (n > cap) n = cap;

    for (int i = 0; i < n; i++) {
        const ms_net_ent_t *s = &in[i];
        ms_net_ent_t *d = &out[i];
        const unsigned id = (unsigned)s->id & (unsigned)(MS_NET_MAX_ENT - 1);
        *d = *s;

        if ((int)s->id == self_id) {           /* your own body is your own */
            d->flags &= (uint8_t)~MS_NET_EF_UNSEEN;
            continue;
        }

        ms_occ_rect_t body;
        body.x0 = (int32_t)s->x - MS_HOST_BODY_W / 2;
        body.x1 = (int32_t)s->x + MS_HOST_BODY_W / 2;
        body.y0 = (int32_t)s->y - MS_HOST_BODY_H;
        body.y1 = (int32_t)s->y;

        const int vis = w ? ms_occ_box_visible(w, eye_x, eye_y, &body) : 1;
        if (vis) {
            if (seen) seen[id] = *s;
            if (seen_mask) *seen_mask |= 1u << id;
            d->flags &= (uint8_t)~MS_NET_EF_UNSEEN;
        } else if (seen && seen_mask && (*seen_mask & (1u << id))) {
            *d = seen[id];                     /* where you last saw it    */
            d->flags |= MS_NET_EF_UNSEEN;
        } else {
            /* Never seen: the record exists so the set of ids is honest, and
             * carries no position at all. Zero with UNSEEN means "no idea". */
            memset(d, 0, sizeof *d);
            d->id = s->id;
            d->flags = MS_NET_EF_UNSEEN;
        }
    }
    return n;
}

/* One seat's view. Today every seat sees from the player's eyes, because seats
 * 1..3 have no body of their own, and a seat with no body has no privacy
 * boundary. When a cart puts characters in those seats, this is the one place
 * that changes: the eye and the self id become the seat's own. */
static int host_view(ms_host_t *h, int seat, const ms_net_ent_t *in, int n,
                     ms_net_ent_t *out, int cap)
{
    ms_occ_world_t w;
    ms_host_world(h, &w);

    int32_t ex = 0, ey = 0;
    if (h->game.has_plat) {
        ex = (int32_t)(h->game.plat.p.x >> 16);
        ey = (int32_t)(h->game.plat.p.y >> 16) - MS_HOST_EYE_Y;
    }
    if (seat < 0 || seat >= MS_NET_MAX_CLIENTS) seat = 0;
    return ms_host_filter_view(&w, ex, ey, in, n, 0, h->seen[seat],
                               &h->seen_mask[seat], out, cap);
}

int ms_host_frame(ms_host_t *h, ms_host_view_t *views, int cap, int *n_views)
{
    if (n_views) *n_views = 0;
    if (!h || !views || cap <= 0) return 0;
    if (ms_host_clients(h) == 0) return 0;

    for (int s = 0; s < MS_NET_MAX_CLIENTS; s++) {
        if (!h->net.slot[s].connected) continue;
        const ms_net_input_t *ri = &h->net.slot[s].in;
        /* Edges are derived against the slot's own previous frame, so a held A
         * is one press however many packets carry it, and a lost packet reads
         * as "still held" (the netcore keeps the last input for exactly this). */
        ms_input_edge(&h->pad[s], ri->pad);
        h->pad[s].touch_x = ri->tx;
        h->pad[s].touch_y = ri->ty;
        h->pad[s].touch_active = (ri->flags & 1u) ? 1u : 0u;
        h->pad[s].pad_count = (uint8_t)(s + 1);
    }

    ms_core_run_frame(&h->core, &h->game, &h->pad[0]);
    h->frame++;

    ms_net_ent_t ent[MS_NET_MAX_ENT];
    const int n = ms_host_snapshot(h, ent, (int)MS_NET_MAX_ENT);

    uint8_t flags;
    if (!ms_net_host_tick(&h->net, &flags)) {
        ms_net_host_expire(&h->net, (uint16_t)MS_HOST_SILENT_FRAMES);
        return 1;
    }

    int made = 0;
    for (int s = 0; s < MS_NET_MAX_CLIENTS && made < cap; s++) {
        if (!h->net.slot[s].connected) continue;
        ms_net_ent_t view[MS_NET_MAX_ENT];
        const int vn = host_view(h, s, ent, n, view, (int)MS_NET_MAX_ENT);

        for (int i = 0; i < vn; i++) if (view[i].flags & MS_NET_EF_UNSEEN) h->hidden++;

        ms_host_view_t *o = &views[made];
        o->slot = (uint8_t)s;
        o->len = ms_net_build_state(o->bytes, sizeof o->bytes, (uint8_t)s,
                                    h->net.out_seq, h->net.frame, flags,
                                    view, (uint8_t)(vn > 0 ? vn : 0));
        if (o->len) {
            memcpy(h->last_sent[s], view, (size_t)vn * sizeof(ms_net_ent_t));
            h->last_count[s] = (uint8_t)vn;
            made++;
        }
    }
    /* One seq per state, shared by every seat: each client sees a stream with no
     * gaps of its own, which is what the desync check expects. */
    if (made) {
        h->net.out_seq++;
        h->states_sent++;
    }
    if (n_views) *n_views = made;

    ms_net_host_expire(&h->net, (uint16_t)MS_HOST_SILENT_FRAMES);
    return 1;
}
