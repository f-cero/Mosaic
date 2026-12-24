/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic â€” ms_build.c: project parser, node-graph compiler, PNG asset
 * pipeline and cartridge packer. Pure C99 + stb_image. */
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#include "stb/stb_image.h"
#include "stb/stb_image_write.h"
#include "mosaic/ms_build.h"
#include "mosaic/ms_font.h"
#include "mosaic/ms_plat.h"
#include "mosaic/ms_cart.h"
#include "mosaic/ms_vm.h"
#include "mosaic/ms_save.h"
#include "mosaic/ms_aim.h"
#include "mosaic/ms_radial.h"
#include "mosaic/ms_game.h"      /* PLAT-028: ms_parallax_parse */
#include "mosaic/ms_video.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>

/* ---------------- project model ---------------- */
typedef struct { char key[24], val[96]; } prop_t;
typedef struct { int id, x, y; char type[24]; prop_t p[6]; int np; } node_t;
typedef struct { int src, dst; char sp[12], dp[12]; } link_t;
typedef struct {
    char name[32]; char path[192]; int gw, gh, bpp;
} sheetdef_t;
typedef struct {
    char name[32]; int sheet, x, y, anim, priority; char graph[32];
} entdef_t;
typedef struct {
    char title[33], author[33], mode[12], level[192], level2[192], music[192], voice[192], intro[192], title_clip[192], demo[192], project_dir[192];
    char tracks[192];              /* tracks.txt (UB-002) */
    char back[192], parallax[64];  /* PLAT-028: far layer image, `parallax=` record */
    unsigned back_bpp;
    char room[192];
    int qfa, voices, mv, sv;
    /* PLAT-031: the save declaration (0 = none) and the identity a save image
     * binds to: dev = studio, save_id = the save (not the game). */
    int save_bytes, save_slots, save_where;
    char dev[33], save_id[25], dev_key[33], save_reads[128];
    /* PLAT-062: the aim ramp's tuning (`detent=.. accel=.. cap=..`), or empty. */
    char aim[128];
    /* PLAT-063: the encoder radial's entries (`frames=.. radius=..`), or empty. */
    char radial[512];                /* PLAT-063: frames, radius, labels= ... */
    char font[192];                 /* PLAT-086: a cart-supplied FNT1 font (docs/63) */
    char rating[8]; unsigned backdrop, level_bpp, level2_bpp;
    sheetdef_t sheets[8]; int nsheets;
    entdef_t ents[16]; int nents;
    node_t nodes[160]; int nnodes;
    link_t links[320]; int nlinks;
} project_t;

static const char *prop(const node_t *n, const char *k, const char *def)
{
    for (int i = 0; i < n->np; i++) if (!strcmp(n->p[i].key, k)) return n->p[i].val;
    return def;
}
static node_t *find_node(project_t *p, int id)
{
    for (int i = 0; i < p->nnodes; i++) if (p->nodes[i].id == id) return &p->nodes[i];
    return NULL;
}
/* Link lines are written "<a>.<aport> <b>.<bport>", but the corpus does not
   agree on which end is the producer: control flow writes "1.next 2.in"
   (producer first) while expression/branch inputs write "2.cond 3.out"
   (consumer first, port is the *consumer's* pin). Resolve by trying the
   producer-first reading, then the consumer-first one, and only then give up. */
static int link_dst(project_t *p, int src, const char *pin)
{
    for (int i = 0; i < p->nlinks; i++)
        if (p->links[i].src == src && !strcmp(p->links[i].sp, pin)) return p->links[i].dst;
    for (int i = 0; i < p->nlinks; i++)
        if (p->links[i].dst == src && !strcmp(p->links[i].dp, pin)) return p->links[i].src;
    return -1;
}
static int link_src(project_t *p, int dst, const char *pin)
{
    for (int i = 0; i < p->nlinks; i++)
        if (p->links[i].dst == dst && !strcmp(p->links[i].dp, pin)) return p->links[i].src;
    for (int i = 0; i < p->nlinks; i++)
        if (p->links[i].src == dst && !strcmp(p->links[i].sp, pin)) return p->links[i].dst;
    return -1;
}
/* A required expression input that does not resolve used to become register 9
   (always zero) in silence, which is how every `if` in the corpus compiled to
   an unconditional jump. Say it out loud instead. */
static int g_berr;
static int req_src(project_t *p, int id, const char *pin, const char *what)
{
    int r = link_src(p, id, pin);
    if (r < 0) { fprintf(stderr, "mosaic: node %d: %s has no '%s' input\n", id, what, pin); g_berr++; }
    return r;
}

static int parse_project(const char *path, project_t *p)
{
    memset(p, 0, sizeof(*p));
    strcpy(p->mode, "rich"); p->voices = MS_VOICES; p->mv = 12; p->sv = 4;
    p->backdrop = 0x0841; p->level_bpp = 4; p->level2_bpp = 4; p->back_bpp = 4;
    strcpy(p->rating, "red");   /* advisory default: unknown content reads as most restricted */
    const char *slash = strrchr(path, '/');
    size_t dl = slash ? (size_t)(slash - path) : 0;
    if (dl >= sizeof(p->project_dir)) return -1;
    if (!slash) { strcpy(p->project_dir, "."); }
    else { memcpy(p->project_dir, path, dl); p->project_dir[dl] = 0; }

    FILE *f = fopen(path, "rb");
    if (!f) return -2;
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        char *s = line;
        while (*s == ' ' || *s == '\t') s++;
        char *nl = strpbrk(s, "\r\n"); if (nl) *nl = 0;
        if (!*s || *s == '#') continue;
        if (!strncmp(s, "title=", 6)) sscanf(s + 6, "%32[^\n]", p->title);
        else if (!strncmp(s, "author=", 7)) sscanf(s + 7, "%32[^\n]", p->author);
        else if (!strncmp(s, "mode=", 5)) sscanf(s + 5, "%11s", p->mode);
        else if (!strncmp(s, "qfa=", 4)) p->qfa = atoi(s + 4);
        else if (!strncmp(s, "rating=", 7)) { sscanf(s + 7, "%7s", p->rating); if (!p->rating[0]) strcpy(p->rating, "red"); }
        else if (!strncmp(s, "voices=", 7)) p->voices = atoi(s + 7);
        else if (!strncmp(s, "music_voices=", 13)) p->mv = atoi(s + 13);
        else if (!strncmp(s, "sfx_voices=", 11)) p->sv = atoi(s + 11);
        else if (!strncmp(s, "backdrop=", 9)) p->backdrop = (unsigned)strtoul(s + 9, NULL, 0);
        else if (!strncmp(s, "save=", 5)) {
            /* PLAT-031: `save=bytes slots console|cart|both`. A cart home is the
             * cartridge's own SRAM, 512..8192 bytes; the console home is the
             * device store. The declaration says what the cart expects; where
             * the bytes actually live is the device's business. */
            char where[16] = "console";
            p->save_bytes = (int)MS_SAVE_BYTES; p->save_slots = (int)MS_SAVE_SLOTS;
            if (sscanf(s + 5, "%d %d %15s", &p->save_bytes, &p->save_slots, where) < 1) {
                fprintf(stderr, "mosaic: save=: want `save=bytes slots console|cart|both`\n");
                fclose(f); return -3;
            }
            if (p->save_bytes < (int)MS_SAVE_BYTES_MIN || p->save_bytes > (int)MS_SAVE_BYTES ||
                p->save_slots < 1 || p->save_slots > (int)MS_SAVE_SLOTS_MAX) {
                fprintf(stderr, "mosaic: save=%d %d: a cart home is %d..%d bytes and 1..%d slots\n",
                        p->save_bytes, p->save_slots, (int)MS_SAVE_BYTES_MIN, (int)MS_SAVE_BYTES,
                        (int)MS_SAVE_SLOTS_MAX);
                fclose(f); return -3;
            }
            p->save_where = !strcmp(where, "cart") ? MS_SAVE_DECL_CART
                          : !strcmp(where, "both") ? (MS_SAVE_DECL_CONSOLE | MS_SAVE_DECL_CART)
                          : MS_SAVE_DECL_CONSOLE;
        }
        else if (!strncmp(s, "dev=", 4)) sscanf(s + 4, "%32s", p->dev);
        else if (!strncmp(s, "save_id=", 8)) sscanf(s + 8, "%24s", p->save_id);
        else if (!strncmp(s, "dev_key=", 8)) sscanf(s + 8, "%32s", p->dev_key);
        else if (!strncmp(s, "save_reads=", 11)) sscanf(s + 11, "%127s", p->save_reads);
        else if (!strncmp(s, "aim=", 4)) {
            /* PLAT-062: the aim ramp's tuning. Refused at build time, not
             * ignored at run time: a typo in a key is a mistake the author can
             * see now (`mosaic build` fails) rather than a silent default. */
            ms_aim_cfg_t tc;
            if (strlen(s + 4) >= sizeof(p->aim) || ms_aim_cfg_parse(&tc, s + 4) != 0) {
                fprintf(stderr, "mosaic: aim=: unknown key or bad value in `%s`\n"
                        "  keys: detent accel cap gyro gyro_max ads_enc ads_gyro (degrees / gains)\n",
                        s + 4);
                fclose(f); return -3;
            }
            snprintf(p->aim, sizeof(p->aim), "%s", s + 4);
        }
        else if (!strncmp(s, "radial=", 7)) {
            /* PLAT-063: the encoder radial's entries. Refused at build time so a
             * bad frame list is the author's to see now, not a missing ring. */
            ms_radial_cfg_t rc;
            if (strlen(s + 7) >= sizeof(p->radial) || ms_radial_cfg_parse(&rc, s + 7) != 0) {
                fprintf(stderr, "mosaic: radial=: bad record `%s`\n"
                        "  e.g. frames=4,5,6,7 radius=56 hipal=1 detents=1 idle=45\n", s + 7);
                fclose(f); return -3;
            }
            snprintf(p->radial, sizeof(p->radial), "%s", s + 7);
        }
        else if (!strncmp(s, "parallax=", 9)) {
            /* PLAT-028: one scroll rate per BG layer, validated here so a bad
             * record fails the build rather than scrolling wrong in silence. */
            ms_manifest_t pm;
            memset(&pm, 0, sizeof pm);
            if (ms_parallax_parse(s + 9, &pm) != 0) {
                fprintf(stderr, "mosaic: parallax=: bad record `%s`\n"
                        "  one rate per BG layer, 0..4.0 (x or x:y), at most %u items\n",
                        s + 9, (unsigned)MS_MAX_BG);
                return -3;
            }
            snprintf(p->parallax, sizeof(p->parallax), "%s", s + 9);
        }
        else if (!strncmp(s, "font=", 5)) {
            /* PLAT-086: a cart-supplied font, written from the project as
             * `font=fonts/name.fnt` (an FNT1 blob, tools/font_import.py). */
            sscanf(s + 5, "%191s", p->font);
        }
        else if (!strncmp(s, "level=", 6)) sscanf(s + 6, "%191s %u", p->level, &p->level_bpp);
        else if (!strncmp(s, "level2=", 7)) sscanf(s + 7, "%191s %u", p->level2, &p->level2_bpp);
        else if (!strncmp(s, "room=", 5)) sscanf(s + 5, "%191s", p->room);
        else if (!strncmp(s, "tracks=", 7)) sscanf(s + 7, "%191s", p->tracks);
        else if (!strncmp(s, "music=", 6)) sscanf(s + 6, "%191s", p->music);
        else if (!strncmp(s, "voice=", 6)) sscanf(s + 6, "%191s", p->voice);
        else if (!strncmp(s, "intro=", 6)) sscanf(s + 6, "%191s", p->intro);
        else if (!strncmp(s, "title_clip=", 11)) sscanf(s + 11, "%191s", p->title_clip);
        else if (!strncmp(s, "demo=", 5)) sscanf(s + 5, "%191s", p->demo);
        else if (!strncmp(s, "sheet ", 6)) {
            sheetdef_t *sh = &p->sheets[p->nsheets];
            if (p->nsheets >= 8) { fclose(f); return -3; }
            if (sscanf(s + 6, "%31s %191s %d %d %d", sh->name, sh->path, &sh->gw, &sh->gh, &sh->bpp) < 3) { fclose(f); return -3; }
            if (sh->gw <= 0) sh->gw = 16;
            if (sh->gh <= 0) sh->gh = sh->gw;
            if (sh->bpp != 8) sh->bpp = 4;
            p->nsheets++;
        } else if (!strncmp(s, "entity ", 7)) {
            entdef_t *e = &p->ents[p->nents];
            if (p->nents >= 16) { fclose(f); return -3; }
            memset(e, 0, sizeof(*e));
            char nm[32] = "", gr[32] = ""; int sh = 0;
            if (sscanf(s + 7, "%31s %31s sheet=%d x=%d y=%d anim=%d priority=%d", nm, gr, &sh, &e->x, &e->y, &e->anim, &e->priority) < 2) { fclose(f); return -3; }
            strcpy(e->name, nm); strcpy(e->graph, gr); e->sheet = sh;
            p->nents++;
        } else if (!strncmp(s, "node ", 5)) {
            node_t *n = &p->nodes[p->nnodes];
            if (p->nnodes >= 160) { fclose(f); return -3; }
            memset(n, 0, sizeof(*n));
            if (sscanf(s + 5, "%d %23s %d %d", &n->id, n->type, &n->x, &n->y) < 4) { fclose(f); return -3; }
            char *rest = s + 5;
            int fields = 4;
            for (int i = 0; i < fields; i++) { while (*rest && !isspace((unsigned char)*rest)) rest++; while (isspace((unsigned char)*rest)) rest++; }
            while (*rest && n->np < 6) {
                char *eq = strchr(rest, '=');
                if (!eq) break;
                char key[24]; int kl = 0;
                char *ks = rest;
                while (ks < eq && kl < 23) key[kl++] = *ks++;
                key[kl] = 0;
                /* A value is a bare token, or "quoted" for text with spaces
                 * (PLAT-085: txtstr text="PRESS START"). */
                char *vs = eq + 1, *ve = vs;
                int quoted = 0;
                if (*vs == '"') { quoted = 1; vs++; ve = vs; while (*ve && *ve != '"') ve++; }
                else while (*ve && !isspace((unsigned char)*ve)) ve++;
                int vl = (int)(ve - vs); if (vl > 95) vl = 95;
                memcpy(n->p[n->np].key, key, (size_t)kl + 1);
                memcpy(n->p[n->np].val, vs, (size_t)vl); n->p[n->np].val[vl] = 0;
                n->np++;
                rest = quoted ? ve + (*ve ? 1 : 0) : ve;
                while (isspace((unsigned char)*rest)) rest++;
            }
            p->nnodes++;
        } else if (!strncmp(s, "link ", 5)) {
            link_t *l = &p->links[p->nlinks];
            if (p->nlinks >= 320) { fclose(f); return -3; }
            int a, b; char pa[12], pb[12];
            if (sscanf(s + 5, "%d.%11s %d.%11s", &a, pa, &b, pb) != 4) { fclose(f); return -3; }
            l->src = a; l->dst = b; strcpy(l->sp, pa); strcpy(l->dp, pb);
            p->nlinks++;
        }
    }
    fclose(f);
    return 0;
}

/* ---------------- bytecode emitter ---------------- */
typedef struct { uint8_t *b; size_t len, cap; int err; } emitter_t;
static void e8(emitter_t *e, int v) { if (e->len < e->cap) e->b[e->len++] = (uint8_t)v; }
static void e16(emitter_t *e, int v) { e8(e, v & 255); e8(e, (v >> 8) & 255); }
static void eldi32(emitter_t *e, int r, int32_t v)
{
    e8(e, MSOP_LDI32); e8(e, r);
    e8(e, v & 255); e8(e, (v >> 8) & 255); e8(e, (v >> 16) & 255); e8(e, (v >> 24) & 255);
}
static size_t eop(emitter_t *e, int op, int a, int b, int c)
{
    size_t at = e->len;
    e8(e, op); e8(e, a); e8(e, b); e8(e, c);
    return at;
}
static void patch16(emitter_t *e, size_t at, int rel)
{
    if (at + 3 >= e->cap) return;
    e->b[at + 2] = (uint8_t)(rel & 255);
    e->b[at + 3] = (uint8_t)((rel >> 8) & 255);
}
static int imm_of(const node_t *n, const char *k, int def)
{ const char *v = prop(n, k, NULL); return v ? atoi(v) : def; }
static int fix_of(const node_t *n, const char *k, int def)
{
    const char *v = prop(n, k, NULL);
    return v ? (int)(atof(v) * 65536.0) : def;
}

static int compile_expr(project_t *p, int id, emitter_t *e, int depth);

static int compile_leaf(project_t *p, node_t *n, emitter_t *e)
{
    int r = 8 + (int)(e->len % 8);   /* rotate temps 8..15 */
    const char *t = n->type;
    if (!strcmp(t, "number")) { eldi32(e, r, fix_of(n, "value", 0)); }
    else if (!strcmp(t, "held") || !strcmp(t, "pressed")) {
        e8(e, !strcmp(t, "held") ? MSOP_GETBTN : MSOP_PRESSED); e8(e, r); e16(e, imm_of(n, "mask", MS_BTN_A));
    } else if (!strcmp(t, "random")) {
        e8(e, MSOP_RAND); e8(e, r); e16(e, imm_of(n, "max", 100));
    } else if (!strcmp(t, "timer")) eop(e, MSOP_LOADTIMER, r, 0, 0);
    else if (!strcmp(t, "touchx")) eop(e, MSOP_TOUCHX, r, 0, 0);
    else if (!strcmp(t, "touchy")) eop(e, MSOP_TOUCHY, r, 0, 0);
    else if (!strcmp(t, "global")) {
        /* PLAT-031: a cart's persistent variable. The globals block is what
         * SAVEWR writes and SAVELD restores, so a graph has to read one. */
        e8(e, MSOP_LOADG); e8(e, r); e16(e, imm_of(n, "index", 0));
    }
    else if (!strcmp(t, "savewr") || !strcmp(t, "saveld")) {
        /* PLAT-031: the node's value is the opcode's status — words moved, or
         * the negative ms_save error code. slot and count are plain integers. */
        /* LDI32 with the shift: the opcode reads its operands as 16.16
         * integers (like CELLSET's coordinates), and LDI stores a raw one. */
        eldi32(e, 12, imm_of(n, "slot", 0) << 16);
        eldi32(e, 13, imm_of(n, "count", 8) << 16);
        eop(e, !strcmp(t, "savewr") ? MSOP_SAVEWR : MSOP_SAVELD, r, 12, 13);
    }
    else if (!strcmp(t, "aimstp")) {
        /* PLAT-062: one frame of the stepped-encoder aim, as a value. The node's
         * value is the turn it produced this frame, 16.16 degrees (+ = right);
         * `axis` picks the gyro axis the cart calls yaw (0 X, 1 Y, 2 Z). */
        eop(e, MSOP_AIMSTP, r, imm_of(n, "axis", 1), 0);
    }
    else if (!strcmp(t, "radstp") || !strcmp(t, "radidx")) {
        /* PLAT-063: the radial as a value. radstp steps one frame and returns
         * the committed entry (>= 0), MS_RADIAL_OPEN (-1) while lit, or -2
         * closed; radidx is the lit entry, or -1. Plain integers, not 16.16. */
        eop(e, !strcmp(t, "radstp") ? MSOP_RADSTP : MSOP_RADIDX, r, 0, 0);
    }
    else if (!strcmp(t, "sin") || !strcmp(t, "cos")) {
        int src = link_src(p, n->id, "value");
        int sr = src >= 0 ? compile_expr(p, src, e, 0) : 9;
        if (src < 0) eldi32(e, sr, fix_of(n, "value", 0));
        eop(e, !strcmp(t, "sin") ? MSOP_SIN : MSOP_COS, r, sr, 0);
    } else eop(e, MSOP_LDI, r, 0, 0);
    return r;
}

static int compile_expr(project_t *p, int id, emitter_t *e, int depth)
{
    node_t *n = find_node(p, id);
    if (!n || depth > 12) return 8;
    const char *t = n->type;
    int a = link_src(p, id, "a"), b = link_src(p, id, "b");
    if (!strcmp(t, "add") || !strcmp(t, "sub") || !strcmp(t, "mul") || !strcmp(t, "div") ||
        !strcmp(t, "eq") || !strcmp(t, "lt") || !strcmp(t, "gt") || !strcmp(t, "le") || !strcmp(t, "ge")) {
        int ra = a >= 0 ? compile_expr(p, a, e, depth + 1) : 9;
        int rb = b >= 0 ? compile_expr(p, b, e, depth + 1) : 10;
        if (a < 0) eldi32(e, ra, fix_of(n, "a", 0));
        if (b < 0) eldi32(e, rb, fix_of(n, "b", 0));
        int op = !strcmp(t, "add") ? MSOP_ADD : !strcmp(t, "sub") ? MSOP_SUB :
                 !strcmp(t, "mul") ? MSOP_MUL : !strcmp(t, "div") ? MSOP_DIV :
                 !strcmp(t, "eq") ? MSOP_EQ : !strcmp(t, "lt") ? MSOP_LT :
                 !strcmp(t, "gt") ? MSOP_GT : !strcmp(t, "le") ? MSOP_LE : MSOP_GE;
        int r = 8 + (depth & 3);
        eop(e, op, r, ra, rb);
        return r;
    }
    return compile_leaf(p, n, e);
}

/* --- compile map: which node produced which pc (dev tooling, not the cart) --- */
static struct { int pc, node; char kind, type[16]; } g_map[512];
static int g_map_n;
static void map_add(int pc, int node, char kind, const char *type)
{
    if (g_map_n >= 512) return;
    g_map[g_map_n].pc = pc; g_map[g_map_n].node = node;
    g_map[g_map_n].kind = kind;
    snprintf(g_map[g_map_n].type, sizeof(g_map[g_map_n].type), "%s", type ? type : "");
    g_map_n++;
}
static void map_dump(const char *project)
{
    const char *mp = getenv("MOSAIC_MAP");
    if (!mp || !mp[0]) return;
    FILE *f = fopen(mp, "w");
    if (!f) return;
    fprintf(f, "{\"project\":\"%s\",\"nodes\":[", project);
    for (int i = 0; i < g_map_n; i++)
        fprintf(f, "%s{\"pc\":%d,\"node\":%d,\"kind\":\"%c\",\"type\":\"%s\"}",
                i ? "," : "", g_map[i].pc, g_map[i].node, g_map[i].kind, g_map[i].type);
    fprintf(f, "]}\n");
    fclose(f);
}

typedef struct { project_t *p; emitter_t *e; int label; } cc_t;
static void compile_chain(cc_t *c, int id, int depth);

static void compile_action(cc_t *c, node_t *n, int *stop)
{
    const char *t = n->type;
    emitter_t *e = c->e;
    map_add((int)e->len, n->id, 'a', t);
    int a = link_src(c->p, n->id, "value");
    int r = a >= 0 ? compile_expr(c->p, a, e, 0) : 9;
    if (a < 0 && (strstr(t, "x") || strstr(t, "y") || !strcmp(t, "setanim") || !strcmp(t, "wait")))
        { eldi32(e, r, fix_of(n, "amount", imm_of(n, "value", 0))); }
    if (!strcmp(t, "setx")) eop(e, MSOP_SETX, r, 0, 0);
    else if (!strcmp(t, "sety")) eop(e, MSOP_SETY, r, 0, 0);
    else if (!strcmp(t, "addx")) eop(e, MSOP_ADDX, r, 0, 0);
    else if (!strcmp(t, "addy")) eop(e, MSOP_ADDY, r, 0, 0);
    else if (!strcmp(t, "setvx")) eop(e, MSOP_SETVX, r, 0, 0);
    else if (!strcmp(t, "setvy")) eop(e, MSOP_SETVY, r, 0, 0);
    else if (!strcmp(t, "brightness")) eop(e, MSOP_FX, 0, r, 0);
    else if (!strcmp(t, "bgscrollx")) eop(e, MSOP_BGSCROLL, imm_of(n, "layer", 0), r, 10);
    else if (!strcmp(t, "bgscrolly")) eop(e, MSOP_BGSCROLL, imm_of(n, "layer", 0), 9, r);
    else if (!strcmp(t, "palentry")) { e8(e, MSOP_PALENTRY); e8(e, imm_of(n, "bank", 1)); e8(e, imm_of(n, "index", 1)); e8(e, r); }
    else if (!strcmp(t, "setanim")) { e8(e, MSOP_SETANIM); e8(e, 0); e16(e, imm_of(n, "id", 0)); }
    else if (!strcmp(t, "setframe")) { e8(e, MSOP_SETFRAME); e8(e, 0); e16(e, imm_of(n, "id", 0)); }
    else if (!strcmp(t, "hide")) { e8(e, MSOP_HIDE); e8(e, 0); e16(e, imm_of(n, "on", 0)); }
    else if (!strcmp(t, "wait")) { e8(e, MSOP_WAIT); e8(e, 0); e16(e, imm_of(n, "frames", 1)); }
    else if (!strcmp(t, "playsfx")) {
        /* PLAT-084: PLAYSFX reads prog and note as 16.16 (>> 16) and LDI is a
         * raw integer, so both are loaded with LDI32 of n << 16. Emitting them
         * with LDI made every graph-triggered effect ask for program 0 note 0. */
        eldi32(e, 9, imm_of(n, "prog", 81) << 16);
        eldi32(e, 10, imm_of(n, "note", 72) << 16);
        eop(e, MSOP_PLAYSFX, 0, 9, 10); }
    else if (!strcmp(t, "playsong")) { e8(e, MSOP_PLAYSONG); e8(e, 0); e16(e, imm_of(n, "slot", 0)); }
    else if (!strcmp(t, "stopsong")) { eop(e, MSOP_STOPSONG, 0, 0, 0); }
    else if (!strcmp(t, "setglobal")) {
        /* PLAT-031: the persistent variable a save carries. */
        if (a < 0) eldi32(e, r, fix_of(n, "amount", 0));
        e8(e, MSOP_STOREG); e8(e, r); e16(e, imm_of(n, "index", 0));
    }
    else if (!strcmp(t, "savewr") || !strcmp(t, "saveld")) {
        /* PLAT-031: statement form, status discarded; the leaf is for when it matters. */
        eldi32(e, 12, imm_of(n, "slot", 0) << 16);
        eldi32(e, 13, imm_of(n, "count", 8) << 16);
        eop(e, !strcmp(t, "savewr") ? MSOP_SAVEWR : MSOP_SAVELD, 8, 12, 13);
    }
    else if (!strcmp(t, "aimstp")) {
        /* PLAT-062: statement form — step the aim, discard the turn. */
        eop(e, MSOP_AIMSTP, r, imm_of(n, "axis", 1), 0);
    }
    else if (!strcmp(t, "aimads")) {
        /* PLAT-062: 1 while aim-down-sights is held, 0 on release. */
        eop(e, MSOP_AIMADS, 0, imm_of(n, "on", 1) ? 1 : 0, 0);
    }
    else if (!strcmp(t, "aimrc")) {
        /* PLAT-062: recentre on the body's facing (16.16 degrees) and drop any
         * debt in flight. Link a value, or give facing= in degrees. */
        if (a < 0) eldi32(e, r, fix_of(n, "facing", 0));
        eop(e, MSOP_AIMRC, r, 0, 0);
    }
    else if (!strcmp(t, "radopen")) {
        /* PLAT-063: open the cart's radial ring. start= picks the entry (default
         * resumes at the last committed one); the opening press never commits. */
        e8(e, MSOP_RADOPN); e8(e, 8); e16(e, imm_of(n, "start", -1) & 0xFFFF);
    }
    else if (!strcmp(t, "radstep")) {
        /* PLAT-063: statement form — step the ring with this frame's encoder
         * delta and knob push, discard the committed index. */
        eop(e, MSOP_RADSTP, 8, 0, 0);
    }
    /* ---- PLAT-085: the bitmap text plane (docs/62) ------------------------- */
    else if (!strcmp(t, "txtclr")) { eop(e, MSOP_TXTCLR, 0, 0, 0); }
    else if (!strcmp(t, "txtcol")) { e8(e, MSOP_TXTCOL); e8(e, 0); e16(e, imm_of(n, "slot", 0)); }
    else if (!strcmp(t, "txtshadow")) { e8(e, MSOP_TXTSHD); e8(e, 0); e16(e, imm_of(n, "on", 1) ? 1 : 0); }
    else if (!strcmp(t, "txtcur")) {
        /* cell coordinates, 16.16 like every register */
        eldi32(e, 9, fix_of(n, "x", 0));
        eldi32(e, 10, fix_of(n, "y", 0));
        eop(e, MSOP_TXTCUR, 9, 10, 0);
    }
    else if (!strcmp(t, "txtstr")) {
        /* inline string: op, len, chars, padded to 4 bytes from the opcode */
        const char *s = prop(n, "text", "");
        int len = (int)strlen(s); if (len > 95) len = 95;
        size_t at = e->len;
        e8(e, MSOP_TXTPUT); e8(e, len);
        for (int k = 0; k < len; k++) e8(e, (unsigned char)s[k]);
        while ((e->len - at) & 3u) e8(e, 0);
    }
    else if (!strcmp(t, "txtnum")) {
        /* value: a linked leaf, or a number in value= (degrees->16.16) */
        if (a < 0) eldi32(e, r, fix_of(n, "value", 0));
        e8(e, MSOP_TXTNUM); e8(e, r); e16(e, imm_of(n, "digits", 0));
    }
    /* ---- PLAT-086: sizes and effects (docs/63) ---------------------------- */
    else if (!strcmp(t, "txtsize")) { e8(e, MSOP_TXTSCL); e8(e, 0); e16(e, imm_of(n, "px", 8)); }
    else if (!strcmp(t, "txtstyle")) {
        const int m = (imm_of(n, "outline", 0) ? 1 : 0) | (imm_of(n, "bold", 0) ? 2 : 0);
        e8(e, MSOP_TXTSTM); e8(e, 0); e16(e, m);
    }
    else if (!strcmp(t, "txtwave")) {
        /* amp px (0..15), speed in 1/256 turns per frame (0..15), period px */
        int amp = imm_of(n, "amp", 0); if (amp < 0) amp = 0; if (amp > 15) amp = 15;
        int spd = imm_of(n, "speed", 2); if (spd < 0) spd = 0; if (spd > 15) spd = 15;
        int per = imm_of(n, "period", 32); if (per < 8) per = 8;
        int sh = 3; while (sh < 7 && (1 << sh) < per) sh++;
        e8(e, MSOP_TXTWAV); e8(e, 0); e16(e, amp | (spd << 4) | (sh << 8));
    }
    else if (!strcmp(t, "txtscroll")) {
        eldi32(e, 9, fix_of(n, "x", 0));
        eldi32(e, 10, fix_of(n, "y", 0));
        eop(e, MSOP_TXTSCR, 9, 10, 0);
    }
    else if (!strcmp(t, "spawn")) { e8(e, MSOP_SPAWN); e8(e, 8); e16(e, imm_of(n, "entity", 0)); }
    else if (!strcmp(t, "destroy")) { eop(e, MSOP_DESTROY, 0, 0, 0); *stop = 1; }
    else if (!strcmp(t, "signal")) { e8(e, MSOP_SIGNAL); e8(e, 0); e16(e, imm_of(n, "id", 0)); }
    else if (!strcmp(t, "end")) { eop(e, MSOP_HALT, 0, 0, 0); *stop = 1; }
}

static void compile_chain(cc_t *c, int id, int depth)
{
    while (id >= 0 && depth < 64) {
        node_t *n = find_node(c->p, id);
        if (!n) return;
        if (!strcmp(n->type, "if")) {
            map_add((int)c->e->len, n->id, 'i', n->type);
            int cond = req_src(c->p, n->id, "cond", "if");
            int r = cond >= 0 ? compile_expr(c->p, cond, c->e, 0) : 9;
            size_t jz = eop(c->e, MSOP_JZ, r, 0, 0);
            int then_id = link_dst(c->p, n->id, "then");
            int else_id = link_dst(c->p, n->id, "else");
            if (then_id >= 0) compile_chain(c, then_id, depth + 1);
            size_t jmp = eop(c->e, MSOP_JMP, 0, 0, 0);
            patch16(c->e, jz, (int)(c->e->len - (jz + 4)));
            if (else_id >= 0) compile_chain(c, else_id, depth + 1);
            patch16(c->e, jmp, (int)(c->e->len - (jmp + 4)));
            id = link_dst(c->p, n->id, "next");
            continue;
        }
        int stop = 0;
        if (strcmp(n->type, "update") && strcmp(n->type, "start")) compile_action(c, n, &stop);
        if (stop) return;
        id = link_dst(c->p, n->id, "next");
        if (id < 0) id = link_dst(c->p, n->id, "exec");
    }
}

/* ---------------- PNG pipeline ---------------- */
static int palette_build(const uint8_t *rgba, int w, int h, int maxc, uint16_t *pal, int *pal_n)
{
    /* nearest-colour quantisation into a frequency-ranked palette */
    typedef struct { uint32_t c; int n; } cnt_t;
    cnt_t cnt[4096]; int nc = 0;
    *pal_n = 0;
    pal[(*pal_n)++] = 0;               /* index 0 transparent */
    for (int i = 0; i < w * h; i++) {
        const uint8_t *q = rgba + i * 4;
        if (q[3] < 128) continue;
        /* One packer for the whole tree. This used to hand-roll its own, which
         * meant the palette bytes in a cart and the words the PPU compares
         * against came from two different quantisers - the same source colour
         * could land on two neighbouring codes depending on which path saw it. */
        uint32_t c = ms_rgb565(q[0], q[1], q[2]);
        int k;
        for (k = 0; k < nc; k++) if (cnt[k].c == c) { cnt[k].n++; break; }
        if (k == nc && nc < 4096) { cnt[nc].c = c; cnt[nc].n = 1; nc++; }
    }
    for (int i = 0; i < nc && *pal_n < maxc; i++) {
        int best = i;
        for (int j = i + 1; j < nc; j++) if (cnt[j].n > cnt[best].n) best = j;
        cnt_t t = cnt[i]; cnt[i] = cnt[best]; cnt[best] = t;
        pal[(*pal_n)++] = (uint16_t)(cnt[i].c);
    }
    return nc;
}
static int palette_map(const uint16_t *pal, int n, const uint8_t *q)
{
    if (q[3] < 128) return 0;
    int r = q[0], g = q[1], b = q[2], best = 1, bd = 1 << 30;
    for (int i = 1; i < n; i++) {
        int dr = r - (int)(((pal[i] >> 11) & 31) * 255 / 31);
        int dg = g - (int)(((pal[i] >> 5) & 63) * 255 / 63);
        int db = b - (int)((pal[i] & 31) * 255 / 31);
        int d = dr * dr + dg * dg + db * db;
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

static unsigned char *load_png(const char *path, int *w, int *h)
{
    int n;
    return stbi_load(path, w, h, &n, 4);
}

/* SPR2 (canonical) writer.
 *
 *   u32 'SPR2' | u8 version=2 | u8 bpp | u16 pal_count | u16 tile_count
 *   | u16 frame_count | u16 reserved
 *   palette pal_count * u16 RGB565 (index 0 always 0x0000 = transparent)
 *   tiles   tile_count * (64 B @8bpp | 32 B @4bpp)
 *   frames  frame_count * 8 B: u16 tile_base, u8 w_tiles, u8 h_tiles,
 *           i8 pivot_x, i8 pivot_y, u8 flags, u8 reserved
 *
 * Invariants enforced by the writer (and re-checked by the reader):
 *   - the palette is quantised once: every index 1..pal_count-1 is
 *     referenced by at least one tile, and no colour appears twice;
 *   - index 0 is transparent, and pixels that quantise to 0x0000 are
 *     written as index 0 (transparent) rather than as a duplicate colour;
 *   - each frame owns a contiguous run of tiles (tile_base + row-major),
 *     so no cross-frame dedupe is allowed.
 */
int ms_convert_sprite(const char *png, const char *out, int gw, int gh, int bpp)
{
    int w, h; unsigned char *rgba = load_png(png, &w, &h);
    if (!rgba) return -1;
    if (gw <= 0 || gh <= 0 || gw % 8 || gh % 8 || gw > 64 || gh > 64) { stbi_image_free(rgba); return -2; }
    if (bpp != 4 && bpp != 8) { stbi_image_free(rgba); return -2; }
    if (w % gw || h % gh) { stbi_image_free(rgba); return -3; }

    const int maxc = bpp == 8 ? 255 : 15;     /* usable colours besides index 0 */
    typedef struct { uint16_t c; uint32_t n; } col_t;
    col_t cols[256];
    int nc = 0;
    for (int i = 0; i < w * h; i++) {
        const uint8_t *q = rgba + (size_t)i * 4;
        if (q[3] < 128) continue;
        uint16_t c = ms_rgb565(q[0], q[1], q[2]);
        if (!c) continue;                     /* black == transparent (index 0) */
        int k;
        for (k = 0; k < nc; k++) if (cols[k].c == c) { cols[k].n++; break; }
        if (k == nc) { if (nc >= 256) break; cols[nc].c = c; cols[nc].n = 1; nc++; }
    }
    if (nc > maxc) { stbi_image_free(rgba); return -7; }   /* too many colours */

    /* deterministic order: frequency desc, colour asc */
    for (int i = 0; i < nc; i++) {
        int best = i;
        for (int j = i + 1; j < nc; j++)
            if (cols[j].n > cols[best].n || (cols[j].n == cols[best].n && cols[j].c < cols[best].c))
                best = j;
        col_t t = cols[i]; cols[i] = cols[best]; cols[best] = t;
    }
    uint16_t pal[256];
    int paln = 0;
    pal[paln++] = 0;
    for (int i = 0; i < nc; i++) pal[paln++] = cols[i].c;

    const int tw = gw / 8, th = gh / 8, per = tw * th;
    const int nx = w / gw, ny = h / gh;
    const int nframes = nx * ny;
    if (nframes <= 0 || nframes > 4096) { stbi_image_free(rgba); return -4; }
    const size_t tilesz = bpp == 8 ? 64u : 32u;
    const size_t tile_n = (size_t)nframes * (size_t)per;
    if (tile_n > MS_MAX_TILES || tile_n > 65535u) { stbi_image_free(rgba); return -5; }

    uint8_t *tiles = calloc(tile_n, tilesz);
    uint8_t *frs = calloc((size_t)nframes, 8);
    if (!tiles || !frs) { free(tiles); free(frs); stbi_image_free(rgba); return -4; }

    for (int f = 0; f < nframes; f++) {
        const int fx = (f % nx) * gw, fy = (f / nx) * gh;
        for (int ty = 0; ty < th; ty++) for (int tx = 0; tx < tw; tx++) {
            uint8_t *t = tiles + ((size_t)f * (size_t)per + (size_t)(ty * tw + tx)) * tilesz;
            for (int yy = 0; yy < 8; yy++) for (int xx = 0; xx < 8; xx++) {
                const uint8_t *q = rgba + ((size_t)(fy + ty * 8 + yy) * (size_t)w + (size_t)(fx + tx * 8 + xx)) * 4;
                int idx = 0;
                if (q[3] >= 128) {
                    uint16_t c = ms_rgb565(q[0], q[1], q[2]);
                    if (c) for (int k = 1; k < paln; k++) if (pal[k] == c) { idx = k; break; }
                }
                if (bpp == 8) t[yy * 8 + xx] = (uint8_t)idx;
                else {
                    int o = yy * 4 + (xx >> 1);
                    if (xx & 1) t[o] |= (uint8_t)(idx << 4); else t[o] |= (uint8_t)idx;
                }
            }
        }
        uint8_t *fr = frs + (size_t)f * 8;
        ms_wr16(fr, (uint16_t)(f * per));
        fr[2] = (uint8_t)tw; fr[3] = (uint8_t)th;
        fr[4] = 0; fr[5] = 0; fr[6] = 0; fr[7] = 0;
    }

    const size_t total = 14u + (size_t)paln * 2u + tile_n * tilesz + (size_t)nframes * 8u;
    uint8_t *outb = malloc(total);
    if (!outb) { free(tiles); free(frs); stbi_image_free(rgba); return -4; }
    ms_wr32(outb, MS_SPR_MAGIC);
    outb[4] = 2;                       /* version */
    outb[5] = (uint8_t)bpp;
    ms_wr16(outb + 6, (uint16_t)paln);
    ms_wr16(outb + 8, (uint16_t)tile_n);
    ms_wr16(outb + 10, (uint16_t)nframes);
    ms_wr16(outb + 12, 0);
    size_t o = 14;
    for (int i = 0; i < paln; i++, o += 2) ms_wr16(outb + o, pal[i]);
    memcpy(outb + o, tiles, tile_n * tilesz); o += tile_n * tilesz;
    memcpy(outb + o, frs, (size_t)nframes * 8u);

    int rc = 0;
    FILE *f = fopen(out, "wb");
    if (!f || fwrite(outb, 1, total, f) != total) rc = -6;
    if (f) fclose(f);
    free(outb); free(tiles); free(frs); stbi_image_free(rgba);
    return rc;
}

static char *read_all(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long sz = ftell(f);
    if (sz < 0 || sz > 64 * 1024) { fclose(f); return NULL; }
    if (fseek(f, 0, SEEK_SET) != 0) { fclose(f); return NULL; }
    char *b = malloc((size_t)sz + 1);
    if (!b) { fclose(f); return NULL; }
    if (fread(b, 1, (size_t)sz, f) != (size_t)sz) { free(b); fclose(f); return NULL; }
    b[sz] = 0;
    fclose(f);
    return b;
}

/* ---- animation tracks (UB-002 / FR-2) ----------------------------------
 *
 * `tracks.txt` is one record per line, in order (the index IS the line order):
 *
 *     anim first=0 count=2 fps=8 loop=1     # 0
 *     player sheet=0 anim=0
 *     husk   sheet=0 anim=5
 *
 * A track base points into the MS_A_ANIM table and the states are stored
 * consecutively in MS_ACT_* order, so the runtime resolves `base + state` with
 * no table of its own. Resolution happens here, at build time: a room's actors
 * come out of the cart already knowing which track they play, so nothing on the
 * device has to look anything up by name.
 */
#define TRACKS_MAX 160

static int load_tracks(const char *dir, const char *rel, ms_room_t *rm,
                       uint8_t *blob, size_t *blob_len,
                       uint8_t *evb, size_t *ev_len)
{
    char path[320];
    snprintf(path, sizeof(path), "%s/%s", dir, rel);
    FILE *f = fopen(path, "r");
    if (!f) return -1;

    static uint8_t rec[TRACKS_MAX * 8];
    int n = 0;
    int player_set = 0, kind_set[8] = {0};
    /* PLAT-027: per-actor overrides (`actor <n> sheet= anim=`), applied after
     * the per-kind defaults so an override wins and everything else inherits. */
    struct { int idx; uint8_t sheet, anim; } ov[MS_ROOM_MAX_ACTORS];
    int nov = 0;
    struct { uint8_t anim, frame, event; } evs[48];
    int nev = 0;
    uint8_t player_sheet = 0, player_base = MS_ANIM_NONE;
    uint8_t kind_sheet[8] = {0}, kind_base[8] = {0};
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        char *hash = strchr(line, '#'); if (hash) *hash = 0;
        char *s = line;
        while (*s == ' ' || *s == '\t') s++;
        if (!*s || *s == '\n' || *s == '\r') continue;
        if (!strncmp(s, "anim ", 5)) {
            int first = 0, count = 0, fps = 0, loop = 0, stride = 1;
            if (sscanf(s + 5, "first=%d count=%d fps=%d loop=%d stride=%d",
                       &first, &count, &fps, &loop, &stride) < 2) {
                fclose(f); return -2;
            }
            if (n >= TRACKS_MAX || first < 0 || count < 0 || fps < 0 || fps > 60 ||
                stride == 0 || stride < -8 || stride > 8) { fclose(f); return -2; }
            memset(rec + n * 8, 0, 8);
            rec[n * 8 + 0] = (uint8_t)(first & 0xFF); rec[n * 8 + 1] = (uint8_t)(first >> 8);
            rec[n * 8 + 2] = (uint8_t)(count & 0xFF); rec[n * 8 + 3] = (uint8_t)(count >> 8);
            rec[n * 8 + 4] = (uint8_t)fps; rec[n * 8 + 5] = (uint8_t)(loop ? 1 : 0);
            rec[n * 8 + 6] = (uint8_t)(int8_t)stride;
            n++;
        } else if (!strncmp(s, "actor ", 6)) {
            /* PLAT-027: one actor, by its spawn index in the room's scan order
             * (row by row, the nth 'E'). sheet= and anim= are both required;
             * anim=none opts this actor out of its kind's track. */
            int idx = 0, sheet = 0; char an[16] = "";
            if (sscanf(s + 6, "%d sheet=%d anim=%15s", &idx, &sheet, an) < 3) {
                fclose(f); return -6;
            }
            int abase = MS_ANIM_NONE;
            if (strcmp(an, "none")) {
                char *end = NULL;
                const long v = strtol(an, &end, 10);
                if (!end || *end || v < 0 || v > 255) { fclose(f); return -6; }
                abase = (int)v;
            }
            if (idx < 0 || idx >= MS_ROOM_MAX_ACTORS || sheet < 0 || sheet > 7 || nov >= MS_ROOM_MAX_ACTORS) {
                fclose(f); return -6;
            }
            ov[nov].idx = idx; ov[nov].sheet = (uint8_t)sheet; ov[nov].anim = (uint8_t)abase; nov++;
        } else if (!strncmp(s, "event ", 6)) {
            char nm[16] = ""; int anim = 0, frame = 0;
            if (sscanf(s + 6, "anim=%d frame=%d ev=%15s", &anim, &frame, nm) < 3) {
                fclose(f); return -2;
            }
            const int bit = !strcmp(nm, "footstep")     ? MS_TEV_FOOTSTEP
                          : !strcmp(nm, "cancel_open")  ? MS_TEV_CANCEL_OPEN
                          : !strcmp(nm, "cancel_close") ? MS_TEV_CANCEL_CLOSE
                          : !strcmp(nm, "hit")          ? MS_TEV_HIT : 0;
            if (!bit || anim < 0 || frame < 0 || anim > 255 || frame > 255 || nev >= 48) {
                fclose(f); return -2;
            }
            evs[nev].anim = (uint8_t)anim; evs[nev].frame = (uint8_t)frame;
            evs[nev].event = (uint8_t)bit; nev++;
        } else {
            char who[32] = ""; int sheet = 0, anim = 0;
            if (sscanf(s, "%31s sheet=%d anim=%d", who, &sheet, &anim) < 3) { fclose(f); return -2; }
            if (!strcmp(who, "player")) {
                player_set = 1; player_sheet = (uint8_t)sheet; player_base = (uint8_t)anim;
            } else {
                /* kinds are numbered by MS_ACT_*; anything else is an authoring
                 * error, not a silently ignored line */
                int k = !strcmp(who, "husk") ? MS_ACT_HUSK : -1;
                if (k < 0 || k >= 8) { fclose(f); return -3; }
                kind_set[k] = 1; kind_sheet[k] = (uint8_t)sheet; kind_base[k] = (uint8_t)anim;
            }
        }
    }
    fclose(f);
    if (!n) return -2;
    if (!player_set) return -3;

    /* every record a track claims must exist, or the device would silently draw
     * the wrong frame instead of failing the build */
    /* an event may only point at a frame the track it names actually shows:
     * an off-by-one here would be a footstep that never plays, silently */
    for (int i = 0; i < nev; i++) {
        if (evs[i].anim >= n) return -4;
        const uint8_t *r = rec + evs[i].anim * 8;
        const int first = r[0] | (r[1] << 8);
        const int cnt   = r[2] | (r[3] << 8);
        const int st    = r[6] ? (int)(int8_t)r[6] : 1;
        if (!cnt) return -5;
        /* An event names the SHEET frame the drawing side shows - the same
         * number ms_anim_frame returns - not an index into the record. For a
         * forward stride that is first..first+count-1; a backward stride shows
         * the same range from the other end, so the reachable set is the span
         * between the first and the last frame. */
        const int last = first + (cnt - 1) * st;
        const int lo = first < last ? first : last;
        const int hi = first < last ? last : first;
        if ((int)evs[i].frame < lo || (int)evs[i].frame > hi) return -5;
    }
    evb[0] = (uint8_t)nev;
    for (int i = 0; i < nev; i++) {
        evb[1 + i * 4] = evs[i].anim; evb[2 + i * 4] = evs[i].frame;
        evb[3 + i * 4] = evs[i].event; evb[4 + i * 4] = 0;
    }
    *ev_len = 1u + (size_t)nev * 4u;
    if ((int)player_base + 5 > n) return -4;
    for (int k = 0; k < 8; k++)
        if (kind_set[k] && (int)kind_base[k] + 5 > n) return -4;

    blob[0] = (uint8_t)(n & 0xFF); blob[1] = (uint8_t)(n >> 8);
    memcpy(blob + 2, rec, (size_t)n * 8u);
    *blob_len = 2u + (size_t)n * 8u;

    rm->player_anim = player_base;
    rm->player_sheet = player_sheet;
    for (uint8_t i = 0; i < rm->n_spawn; i++) {
        const int k = rm->spawn[i].kind;
        if (k < 8 && kind_set[k]) {
            rm->spawn[i].anim_base = kind_base[k];
            rm->spawn[i].sheet = kind_sheet[k];
        }
    }
    /* PLAT-027: per-actor overrides win over the kind default. An index no
     * actor has is an authoring error; a track past the table is the same
     * error the kind path already refuses. */
    for (int i = 0; i < nov; i++) {
        if (ov[i].idx >= (int)rm->n_spawn) return -6;
        if (ov[i].anim != MS_ANIM_NONE && (int)ov[i].anim + 5 > n) return -4;
        rm->spawn[ov[i].idx].anim_base = ov[i].anim;
        rm->spawn[ov[i].idx].sheet = ov[i].sheet;
    }
    return 0;
}

int ms_convert_level(const char *png, int bpp, unsigned char *tiles_out, size_t *tiles_len,
                     unsigned char *map_out, size_t *map_len, unsigned short *pal_out,
                     int *pal_count, int *map_w, int *map_h)
{
    int w, h; unsigned char *rgba = load_png(png, &w, &h);
    if (!rgba) return -1;
    int tw = (w + 7) / 8, th = (h + 7) / 8;
    int pw = tw, ph = th;
    while (pw & (pw - 1)) pw = (pw | (pw - 1)) + 1;   /* next power of two */
    while (ph & (ph - 1)) ph = (ph | (ph - 1)) + 1;
    if (pw < 1) pw = 1;
    if (ph < 1) ph = 1;
    uint16_t pal[256]; int pn = 0;
    palette_build(rgba, w, h, bpp == 8 ? 256 : 16, pal, &pn);
    if (pn < 2) pal[pn++] = 0;
    uint8_t *tiles = calloc((size_t)tw * th, 64);
    uint16_t *map = calloc((size_t)pw * ph, 2);
    if (!tiles || !map) { free(tiles); free(map); stbi_image_free(rgba); return -2; }
    int tile_n = 0;
    for (int ty = 0; ty < th; ty++) for (int tx = 0; tx < tw; tx++) {
        uint8_t t[64]; memset(t, 0, sizeof(t));
        for (int yy = 0; yy < 8; yy++) for (int xx = 0; xx < 8; xx++) {
            int sx = tx * 8 + xx, sy = ty * 8 + yy;
            int idx = 0;
            if (sx < w && sy < h) idx = palette_map(pal, pn, rgba + ((size_t)sy * w + sx) * 4);
            if (bpp == 8) t[yy * 8 + xx] = (uint8_t)idx;
            else { int o = yy * 4 + (xx >> 1); if (xx & 1) t[o] |= (uint8_t)(idx << 4); else t[o] |= (uint8_t)idx; }
        }
        int found = -1;
        size_t tsz = bpp == 8 ? 64u : 32u;
        for (int k = 0; k < tile_n; k++) if (!memcmp(tiles + (size_t)k * 64, t, tsz)) { found = k; break; }
        if (found < 0) {
            if (tile_n >= (int)MS_MAX_TILES) { free(tiles); free(map); stbi_image_free(rgba); return -3; }
            found = tile_n; memcpy(tiles + (size_t)tile_n * 64, t, 64); tile_n++;
        }
        map[ty * pw + tx] = (uint16_t)found;
    }
    /* Pad with wraparound, not zeroes.  MVID playback and the PPU both wrap a
     * map, so a zero tile reads as a black seam on pans, zooms and repeating
     * backgrounds.  This is the ONLY place that decides it: tools must not
     * re-wrap what this returns (BUG-2 of HANDOFF-bugs-2026-12-07). */
    for (int y = 0; y < ph; y++)
        for (int x = 0; x < pw; x++)
            map[(size_t)y * pw + x] = map[(size_t)(y % th) * pw + (x % tw)];

    size_t tl = (size_t)tile_n * (bpp == 8 ? 64u : 32u);
    /* The work buffer is 64 B per tile for every bpp, but the output
     * contract is packed (tiles_len = tile_n * tsz): 4bpp tiles must be
     * compacted on copy-out or every consumer (MVID source maps, the PPU
     * tile pointer) reads interleaved halves of the real tiles. */
    if (tiles_out) {
        if (bpp == 8) memcpy(tiles_out, tiles, tl);
        else for (int k = 0; k < tile_n; k++)
            memcpy(tiles_out + (size_t)k * 32u, tiles + (size_t)k * 64u, 32u);
    }
    if (map_out) memcpy(map_out, map, (size_t)pw * ph * 2);
    if (pal_out) memcpy(pal_out, pal, (size_t)pn * 2);
    *tiles_len = tl; *map_len = (size_t)pw * ph * 2;
    *pal_count = pn; *map_w = pw; *map_h = ph;
    free(tiles); free(map); stbi_image_free(rgba);
    return 0;
}

int ms_write_png(const char *path, int w, int h, const unsigned short *rgb565)
{
    uint8_t *rgba = malloc((size_t)w * h * 4);
    if (!rgba) return -1;
    for (int i = 0; i < w * h; i++) {
        uint16_t c = rgb565[i];
        rgba[i * 4 + 0] = (uint8_t)(((c >> 11) & 31) * 255 / 31);
        rgba[i * 4 + 1] = (uint8_t)(((c >> 5) & 63) * 255 / 63);
        rgba[i * 4 + 2] = (uint8_t)((c & 31) * 255 / 31);
        rgba[i * 4 + 3] = 255;
    }
    int ok = stbi_write_png(path, w, h, 4, rgba, w * 4);
    free(rgba);
    return ok ? 0 : -2;
}

/* ---------------- build ---------------- */
/* ---------------- build ---------------- */

/* ---- stand-in declaration (PLAT-047) ------------------------------------
 * The audit (docs/42) found four carts shipping a shared starter cart with
 * nothing in the file to say so. A cart cannot recognise placeholder art, and
 * asking the author to tick a box would have failed for the same reason the
 * declaration was missing in the first place: nobody remembered.
 *
 * So the convention is the declaration. An asset whose *source path* contains
 * ".placeholder." is a stand-in. The build strips nothing and refuses nothing —
 * the cart still mounts, still runs — and records the asset's cart name in the
 * manifest's `stand_in=` line, which is the machine-readable form that travels
 * with the binary. `mosaic inspect` marks those assets, and
 * `mosaic validate --shipping` refuses the cart.
 *
 * A filename cannot go stale separately from the art it names: replacing the
 * art means replacing the file, and the marker goes with it. */
static char g_stand_in[16][32];
static int  g_stand_n;

static int is_stand_in_path(const char *path)
{
    return path && strstr(path, ".placeholder.") != NULL;
}

static void note_stand_in(const char *path, const char *name)
{
    if (!is_stand_in_path(path) || !name || !name[0]) return;
    for (int i = 0; i < g_stand_n; i++) if (!strcmp(g_stand_in[i], name)) return;
    if (g_stand_n >= 16) return;
    snprintf(g_stand_in[g_stand_n], sizeof g_stand_in[0], "%s", name);
    g_stand_n++;
    fprintf(stderr, "warning: %s is a stand-in (%s)\n", name, path);
}

static int add_manifest(ms_cart_writer_t *cw, const project_t *p, int has_pal, int map_w, int map_h)
{
    char text[1536];
    int n = snprintf(text, sizeof(text),
        "title=%s\nauthor=%s\nmode=%s\nqfa=%d\nrating=%s\nvoices=%d\nmusic_voices=%d\nsfx_voices=%d\n"
        "backdrop=0x%04X\nbrightness=16\n",
        p->title[0] ? p->title : "Mosaic Game", p->author, p->mode, p->qfa, p->rating,
        p->voices, p->mv, p->sv, p->backdrop);
    if (n < 0 || n >= (int)sizeof(text)) return MS_CART_E_NOSPACE;
    if (has_pal) {
        int k = snprintf(text + n, sizeof(text) - (size_t)n, "palette_bg=pal_bg\n");
        if (k < 0) return MS_CART_E_NOSPACE;
        n += k;
    }
    if (map_w > 0 && map_h > 0) {
        int k = snprintf(text + n, sizeof(text) - (size_t)n, "bg_map_w=%d\nbg_map_h=%d\n", map_w, map_h);
        if (k < 0) return MS_CART_E_NOSPACE;
        n += k;
    }
    if (p->music[0]) {
        int k = snprintf(text + n, sizeof(text) - (size_t)n, "music=music\n");
        if (k < 0) return MS_CART_E_NOSPACE;
        n += k;
    }
    if (n >= (int)sizeof(text)) return MS_CART_E_NOSPACE;
    if (p->save_bytes > 0) {
        /* PLAT-031: the identity travels in the manifest, where
         * ms_save_cfg_from_cart reads it. dev and save_id default to the
         * author and the title, so the first save declaration needs no extra
         * lines; dev_key and save_reads appear only when the project gave them. */
        int k = snprintf(text + n, sizeof(text) - (size_t)n, "dev=%.32s\nsave_id=%.24s\n",
                         p->dev[0] ? p->dev : p->author,
                         p->save_id[0] ? p->save_id : p->title);
        if (k < 0 || n + k >= (int)sizeof(text)) return MS_CART_E_NOSPACE;
        n += k;
        if (p->dev_key[0]) {
            k = snprintf(text + n, sizeof(text) - (size_t)n, "dev_key=%.32s\n", p->dev_key);
            if (k < 0 || n + k >= (int)sizeof(text)) return MS_CART_E_NOSPACE;
            n += k;
        }
        if (p->save_reads[0]) {
            k = snprintf(text + n, sizeof(text) - (size_t)n, "save_reads=%.120s\n", p->save_reads);
            if (k < 0 || n + k >= (int)sizeof(text)) return MS_CART_E_NOSPACE;
            n += k;
        }
    }
    if (p->radial[0]) {
        int k = snprintf(text + n, sizeof(text) - (size_t)n, "radial=%s\n", p->radial);
        if (k < 0 || n + k >= (int)sizeof(text)) return MS_CART_E_NOSPACE;
        n += k;
    if (p->parallax[0]) {
        int k = snprintf(text + n, sizeof(text) - (size_t)n, "parallax=%s\n", p->parallax);
        if (k < 0) return MS_CART_E_NOSPACE;
        n += k;
    }
    }
    if (p->aim[0]) {
        int k = snprintf(text + n, sizeof(text) - (size_t)n, "aim=%s\n", p->aim);
        if (k < 0 || n + k >= (int)sizeof(text)) return MS_CART_E_NOSPACE;
        n += k;
    }
    if (p->font[0]) {
        int k = snprintf(text + n, sizeof(text) - (size_t)n, "font=font\n");
        if (k < 0 || n + k >= (int)sizeof(text)) return MS_CART_E_NOSPACE;
        n += k;
    }
    if (g_stand_n > 0) {
        char list[400]; size_t o = 0;
        for (int i = 0; i < g_stand_n && o < sizeof list; i++)
            o += (size_t)snprintf(list + o, sizeof list - o, "%s%s",
                                  i ? "," : "", g_stand_in[i]);
        int k = snprintf(text + n, sizeof(text) - (size_t)n, "stand_in=%s\n", list);
        if (k < 0 || n + k >= (int)sizeof(text)) return MS_CART_E_NOSPACE;
        n += k;
    }
    return ms_cart_add(cw, "manifest", MS_A_MANIFEST, text, (size_t)n);
}

int ms_build_errors(void) { return g_berr; }

int ms_build_project_opts(const char *path, ms_build_result_t *out, int canonical)
{
    g_berr = 0;
    if (!out) return -1;
    memset(out, 0, sizeof(*out));
    project_t p;
    const int pr = parse_project(path, &p);
    if (pr != 0) { snprintf(out->error, sizeof(out->error), "project parse error %d", pr); return -2; }
    /* QFA is a player setting, never a cart setting: 320x240 is the only
       shipping resolution (QUALITY.md Rule 1). --allow-qfa exists to measure a
       cart on weaker hardware; such a build is a test artifact, not a release. */
    if (p.qfa != 0) {
        if (!getenv("MOSAIC_ALLOW_QFA")) {
            snprintf(out->error, sizeof(out->error),
                     "qfa=%d is not a shipping mode: 320x240 is the baseline (QUALITY.md Rule 1). "
                     "Pass --allow-qfa for a test-only cart.", p.qfa);
            return -4;
        }
        fprintf(stderr, "warning: qfa=%d build - test artifact, not a release\n", p.qfa);
    }
    strncpy(out->title, p.title, 32);
    strncpy(out->author, p.author, 32);
    strncpy(out->mode, p.mode, 11);
    out->qfa = p.qfa; out->voices = p.voices; out->music_voices = p.mv; out->sfx_voices = p.sv;
    strncpy(out->rating, p.rating, sizeof(out->rating) - 1);
    out->backdrop = p.backdrop;

    g_stand_n = 0;
    static ms_cart_writer_t cw;
    ms_cart_writer_begin(&cw, out->cart, sizeof(out->cart));

    /* ---- sprite sheets (SPR2) ---- */
    for (int i = 0; i < p.nsheets; i++) {
        char tmp[320], spr[320];
        snprintf(tmp, sizeof(tmp), "%s/%s", p.project_dir, p.sheets[i].path);
        snprintf(spr, sizeof(spr), "%s/.mosaic_%s.spr2", p.project_dir, p.sheets[i].name);
        int rc = ms_convert_sprite(tmp, spr, p.sheets[i].gw, p.sheets[i].gh, p.sheets[i].bpp);
        if (rc != 0) {
            snprintf(out->error, sizeof(out->error),
                     "sprite %s: conversion failed (%d: too many colours or bad grid) â€” %s",
                     p.sheets[i].name, rc, tmp);
            return -4;
        }
        FILE *f = fopen(spr, "rb");
        if (!f) { snprintf(out->error, sizeof(out->error), "cannot reopen %s", spr); return -4; }
        fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
        uint8_t *b = malloc((size_t)n);
        if (!b || fread(b, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(b); return -4; }
        fclose(f);
        remove(spr);
        rc = ms_cart_add(&cw, p.sheets[i].name, MS_A_SPRITES, b, (size_t)n);
        free(b);
        if (rc != MS_CART_OK) {
            snprintf(out->error, sizeof(out->error), "sprite %s: %s", p.sheets[i].name, ms_cart_err_str(rc));
            return -4;
        }
        note_stand_in(p.sheets[i].path, p.sheets[i].name);
        out->sheets++;
    }

    /* ---- level: tiles + map + palette ---- */
    int has_pal = 0, map_w = 0, map_h = 0;
    if (p.level[0]) {
        char lv[256];
        snprintf(lv, sizeof(lv), "%s/%s", p.project_dir, p.level);
        static uint8_t tiles[512 * 1024], map[512 * 1024];
        static uint16_t pal[256];
        size_t tl = 0, ml = 0; int pn = 0, mw = 0, mh = 0;
        int rc = ms_convert_level(lv, (int)p.level_bpp, tiles, &tl, map, &ml, pal, &pn, &mw, &mh);
        if (rc != 0) { snprintf(out->error, sizeof(out->error), "level conversion failed: %s", lv); return -5; }
        const size_t per = p.level_bpp == 8 ? 64u : 32u;
        const size_t tile_n = tl / per;
        uint8_t *tb = malloc(3 + tl);
        tb[0] = (uint8_t)p.level_bpp;
        ms_wr16(tb + 1, (uint16_t)tile_n);
        memcpy(tb + 3, tiles, tl);
        rc = ms_cart_add(&cw, "level_tiles", MS_A_BG_TILES, tb, 3 + tl);
        free(tb);
        if (rc != MS_CART_OK) {
            snprintf(out->error, sizeof(out->error), "level tiles: %s (%zu tiles)", ms_cart_err_str(rc), tile_n);
            return -5;
        }
        const size_t entries = ml / 2;
        uint8_t *mb = malloc(2 + ml);
        ms_wr16(mb, (uint16_t)entries);
        memcpy(mb + 2, map, ml);
        rc = ms_cart_add(&cw, "level_map", MS_A_BG_MAP, mb, 2 + ml);
        free(mb);
        if (rc != MS_CART_OK) {
            snprintf(out->error, sizeof(out->error), "level map: %s (%zux%zu entries)", ms_cart_err_str(rc), entries, (size_t)1);
            return -5;
        }
        uint8_t *pb = malloc(2 + (size_t)pn * 2);
        ms_wr16(pb, (uint16_t)pn);
        for (int i = 0; i < pn; i++) ms_wr16(pb + 2 + i * 2, pal[i]);
        rc = ms_cart_add(&cw, "pal_bg", MS_A_PALETTE, pb, 2 + (size_t)pn * 2);
        free(pb);
        if (rc != MS_CART_OK) {
            snprintf(out->error, sizeof(out->error), "palette: %s", ms_cart_err_str(rc));
            return -5;
        }
        note_stand_in(p.level, "level_tiles");
        note_stand_in(p.level, "level_map");
        note_stand_in(p.level, "pal_bg");
        has_pal = 1; map_w = mw; map_h = mh;
        out->tiles++; out->maps++;
    }

    /* ---- optional second scene (flight corridor) ---- */
    /* ---- room: platformer collision, authored as text and packed -------- */
    if (p.room[0]) {
        char rp[256];
        snprintf(rp, sizeof(rp), "%s/%s", p.project_dir, p.room);
        char *txt = read_all(rp);
        if (!txt) { snprintf(out->error, sizeof(out->error), "room file: %s", rp); return -5; }
        ms_room_t rm;
        int sx = 0, sy = 0;
        int rr = ms_room_parse(&rm, txt, &sx, &sy);
        free(txt);
        if (rr < 0) { snprintf(out->error, sizeof(out->error), "room parse: %s", rp); return -5; }
        if (p.tracks[0]) {
            static uint8_t ab[2 + TRACKS_MAX * 8];
            static uint8_t eb[1 + 48 * 4];
            size_t al = 0, el = 0;
            const int tr = load_tracks(p.project_dir, p.tracks, &rm, ab, &al, eb, &el);
            if (tr != 0) {
                snprintf(out->error, sizeof(out->error),
                         "tracks %s: %d (1 unreadable, 2 bad record, 3 unknown actor, "
                         "4 a track runs past the table, 5 an event names a frame its "
                         "track does not show, 6 a bad actor override)", p.tracks, tr);
                return -6;
            }
            const int arc = ms_cart_add(&cw, "anims", MS_A_ANIM, ab, al);
            if (arc != MS_CART_OK) {
                snprintf(out->error, sizeof(out->error), "anims: %s", ms_cart_err_str(arc));
                return -6;
            }
            if (el > 1u) {      /* one byte alone is a count of zero: no asset */
                const int erc = ms_cart_add(&cw, "events", MS_A_EVENTS, eb, el);
                if (erc != MS_CART_OK) {
                    snprintf(out->error, sizeof(out->error), "events: %s",
                             ms_cart_err_str(erc));
                    return -6;
                }
            }
        }
        const size_t n = 8u + (size_t)rm.w * rm.h + 3u + (size_t)rm.n_spawn * 6u;
        uint8_t *rb = malloc(n);
        if (!rb) return -5;
        rb[0] = (uint8_t)(rm.w & 0xFF); rb[1] = (uint8_t)(rm.w >> 8);
        rb[2] = (uint8_t)(rm.h & 0xFF); rb[3] = (uint8_t)(rm.h >> 8);
        rb[4] = (uint8_t)(sx & 0xFF);   rb[5] = (uint8_t)(sx >> 8);
        rb[6] = (uint8_t)(sy & 0xFF);   rb[7] = (uint8_t)(sy >> 8);
        memcpy(rb + 8, rm.cell, (size_t)rm.w * rm.h);
        {
            size_t o = 8u + (size_t)rm.w * rm.h;
            rb[o++] = rm.player_anim;
            rb[o++] = rm.player_sheet;
            rb[o++] = rm.n_spawn;
            for (uint8_t ai = 0; ai < rm.n_spawn; ai++) {
                rb[o++] = rm.spawn[ai].x;
                rb[o++] = rm.spawn[ai].y;
                rb[o++] = rm.spawn[ai].kind;
                rb[o++] = rm.spawn[ai].dir;
                rb[o++] = rm.spawn[ai].anim_base;
                rb[o++] = rm.spawn[ai].sheet;
            }
        }
        int rrc = ms_cart_add(&cw, "room", MS_A_ROOM, rb, n);
        note_stand_in(p.room, "room");
        free(rb);
        if (rrc != MS_CART_OK) {
            snprintf(out->error, sizeof(out->error), "room: %s", ms_cart_err_str(rrc));
            return -5;
        }
    }

    /* ---- PLAT-028: an optional far layer behind the playfield ----------- *
     * Converted like level2, but stored as back_tiles/back_map and drawn as
     * bg[1] with its own scroll rate from `parallax=`. No palette of its own:
     * it shares pal_bg with the playfield. */
    if (p.back[0]) {
        char bv[256];
        snprintf(bv, sizeof(bv), "%s/%s", p.project_dir, p.back);
        static uint8_t tiles[512 * 1024], map[512 * 1024];
        static uint16_t pal[256];
        size_t tl = 0, ml = 0; int pn = 0, mw = 0, mh = 0;
        int rc = ms_convert_level(bv, (int)p.back_bpp, tiles, map, &tl, &ml, pal, &pn, &mw, &mh);
        if (rc != 0) { snprintf(out->error, sizeof(out->error), "back layer conversion failed: %s", bv); return -5; }
        const size_t per = p.back_bpp == 8 ? 64u : 32u;
        const size_t tile_n = tl / per;
        uint8_t *tb = malloc(3 + tl);
        if (!tb) return -5;
        tb[0] = (uint8_t)p.back_bpp; ms_wr16(tb + 1, (uint16_t)tile_n); memcpy(tb + 3, tiles, tl);
        rc = ms_cart_add(&cw, "back_tiles", MS_A_BG_TILES, tb, 3 + tl); free(tb);
        if (rc != MS_CART_OK) { snprintf(out->error, sizeof(out->error), "back tiles: %s", ms_cart_err_str(rc)); return -5; }
        uint8_t *mb = malloc(2 + ml);
        if (!mb) return -5;
        ms_wr16(mb, (uint16_t)(ml / 2)); memcpy(mb + 2, map, ml);
        rc = ms_cart_add(&cw, "back_map", MS_A_BG_MAP, mb, 2 + ml); free(mb);
        if (rc != MS_CART_OK) { snprintf(out->error, sizeof(out->error), "back map: %s", ms_cart_err_str(rc)); return -5; }
        note_stand_in(p.back, "back_tiles");
        note_stand_in(p.back, "back_map");
    }

    if (p.level2[0]) {
        char lv[256];
        snprintf(lv, sizeof(lv), "%s/%s", p.project_dir, p.level2);
        static uint8_t tiles[512 * 1024], map[512 * 1024];
        static uint16_t pal[256];
        size_t tl = 0, ml = 0; int pn = 0, mw = 0, mh = 0;
        int rc = ms_convert_level(lv, (int)p.level2_bpp, tiles, &tl, map, &ml, pal, &pn, &mw, &mh);
        if (rc != 0) { snprintf(out->error, sizeof(out->error), "level2 conversion failed: %s", lv); return -5; }
        const size_t per = p.level2_bpp == 8 ? 64u : 32u;
        const size_t tile_n = tl / per;
        uint8_t *tb = malloc(3 + tl);
        if (!tb) return -5;
        tb[0] = (uint8_t)p.level2_bpp; ms_wr16(tb + 1, (uint16_t)tile_n); memcpy(tb + 3, tiles, tl);
        rc = ms_cart_add(&cw, "level2_tiles", MS_A_BG_TILES, tb, 3 + tl); free(tb);
        if (rc != MS_CART_OK) { snprintf(out->error, sizeof(out->error), "level2 tiles: %s", ms_cart_err_str(rc)); return -5; }
        uint8_t *mb = malloc(2 + ml);
        if (!mb) return -5;
        ms_wr16(mb, (uint16_t)(ml / 2)); memcpy(mb + 2, map, ml);
        rc = ms_cart_add(&cw, "level2_map", MS_A_BG_MAP, mb, 2 + ml); free(mb);
        if (rc != MS_CART_OK) { snprintf(out->error, sizeof(out->error), "level2 map: %s", ms_cart_err_str(rc)); return -5; }
        uint8_t *pb = malloc(2 + (size_t)pn * 2);
        if (!pb) return -5;
        ms_wr16(pb, (uint16_t)pn);
        for (int i = 0; i < pn; i++) ms_wr16(pb + 2 + i * 2, pal[i]);
        rc = ms_cart_add(&cw, "level2_pal", MS_A_PALETTE, pb, 2 + (size_t)pn * 2); free(pb);
        if (rc != MS_CART_OK) { snprintf(out->error, sizeof(out->error), "level2 palette: %s", ms_cart_err_str(rc)); return -5; }
        note_stand_in(p.level2, "level2_tiles");
        note_stand_in(p.level2, "level2_map");
        note_stand_in(p.level2, "level2_pal");
    }

    /* ---- music ---- */
    if (p.music[0]) {
        char mp[256];
        snprintf(mp, sizeof(mp), "%s/%s", p.project_dir, p.music);
        FILE *f = fopen(mp, "rb");
        if (f) {
            fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
            uint8_t *b = malloc((size_t)n);
            if (b && fread(b, 1, (size_t)n, f) == (size_t)n) {
                if (ms_cart_add(&cw, "music", MS_A_MIDI, b, (size_t)n) == MS_CART_OK) {
                    note_stand_in(p.music, "music");
                    out->songs++;
                }
                else snprintf(out->error, sizeof(out->error), "music rejected (SMF only, no PCM)");
            }
            fclose(f); free(b);
        }
    }

    /* ---- optional MVID boot, title and combat-demo clips ---- */
    if (!canonical) {
        const char *paths[3] = { p.intro, p.title_clip, p.demo };
        const char *names[3] = { "opening", "title_clip", "combat_demo" };
        for (int i = 0; i < 3; i++) {
            if (!paths[i][0]) continue;
            char vp[256];
            snprintf(vp, sizeof(vp), "%s/%s", p.project_dir, paths[i]);
            FILE *f = fopen(vp, "rb");
            if (!f) { snprintf(out->error, sizeof(out->error), "cannot open MVID %s", vp); return -6; }
            fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
            uint8_t *b = n > 0 ? malloc((size_t)n) : NULL;
            if (!b || fread(b, 1, (size_t)n, f) != (size_t)n) {
                fclose(f); free(b); snprintf(out->error, sizeof(out->error), "cannot read MVID %s", vp); return -6;
            }
            fclose(f);
            if (!ms_check_mvid(b, (size_t)n)) {
                free(b); snprintf(out->error, sizeof(out->error), "invalid MVID %s", vp); return -6;
            }
            int rc = ms_cart_add(&cw, names[i], MS_A_MVID, b, (size_t)n);
            note_stand_in(paths[i], names[i]);
            free(b);
            if (rc != MS_CART_OK) {
                snprintf(out->error, sizeof(out->error), "MVID %s: %s", vp, ms_cart_err_str(rc)); return -6;
            }
        }
    }

    /* ---- optional PCM1 narration/effect clip ---- */
    if (!canonical && p.voice[0]) {
        char vp[256];
        snprintf(vp, sizeof(vp), "%s/%s", p.project_dir, p.voice);
        FILE *f = fopen(vp, "rb");
        if (!f) { snprintf(out->error, sizeof(out->error), "cannot open PCM %s", vp); return -6; }
        fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
        uint8_t *b = n > 0 ? malloc((size_t)n) : NULL;
        if (!b || fread(b, 1, (size_t)n, f) != (size_t)n) {
            fclose(f); free(b); snprintf(out->error, sizeof(out->error), "cannot read PCM %s", vp); return -6;
        }
        fclose(f);
        if (!ms_check_pcm(b, (size_t)n)) {
            free(b); snprintf(out->error, sizeof(out->error), "invalid PCM1 asset %s", vp); return -6;
        }
        int rc = ms_cart_add(&cw, "radio_voice", MS_A_PCM, b, (size_t)n);
        note_stand_in(p.voice, "radio_voice");
        free(b);
        if (rc != MS_CART_OK) {
            snprintf(out->error, sizeof(out->error), "PCM %s: %s", vp, ms_cart_err_str(rc)); return -6;
        }
    }

    /* ---- Mosaic extensions: manifest + compiled program ---- */
    /* PLAT-086: a cart-supplied font (FNT1). `font=<path>` embeds it as the
     * asset `font`; the manifest points the text plane at it. */
    if (p.font[0]) {
        char fp[384];
        snprintf(fp, sizeof(fp), "%s/%s", p.project_dir, p.font);
        FILE *ff = fopen(fp, "rb");
        if (!ff) { snprintf(out->error, sizeof(out->error), "font: cannot open %s", fp); return -4; }
        fseek(ff, 0, SEEK_END); long fsz = ftell(ff); fseek(ff, 0, SEEK_SET);
        uint8_t *fbuf = NULL;
        if (fsz > 0 && fsz <= 256 * 1024) fbuf = (uint8_t *)malloc((size_t)fsz);
        if (!fbuf || fread(fbuf, 1, (size_t)fsz, ff) != (size_t)fsz) {
            fclose(ff); free(fbuf);
            snprintf(out->error, sizeof(out->error), "font: cannot read %s", fp);
            return -4;
        }
        fclose(ff);
        if (!ms_check_font(fbuf, (size_t)fsz)) {
            free(fbuf);
            snprintf(out->error, sizeof(out->error), "font: %s is not an FNT1 font (tools/font_import.py makes one)", p.font);
            return -4;
        }
        const int frc = ms_cart_add(&cw, "font", MS_A_FONT, fbuf, (size_t)fsz);
        free(fbuf);
        if (frc != MS_CART_OK) { snprintf(out->error, sizeof(out->error), "font: %s", ms_cart_err_str(frc)); return -6; }
    }
    if (!canonical) {
        int rc = add_manifest(&cw, &p, has_pal, map_w, map_h);
        if (rc != MS_CART_OK) { snprintf(out->error, sizeof(out->error), "manifest: %s", ms_cart_err_str(rc)); return -6; }

        /* PLAT-031: the save declaration is a four-byte kind-15 asset: how big
         * the cart's memory is, how many slots, and which home it wants
         * (console, cartridge, both). It grants nothing by itself; it is what
         * the runtime reads before it opens anything. */
        if (p.save_bytes > 0) {
            uint8_t sd[4];
            ms_wr16(sd, (uint16_t)p.save_bytes); sd[2] = (uint8_t)p.save_slots; sd[3] = (uint8_t)p.save_where;
            rc = ms_cart_add(&cw, "save", MS_A_SAVE, sd, 4);
            if (rc != MS_CART_OK) { snprintf(out->error, sizeof(out->error), "save: %s", ms_cart_err_str(rc)); return -6; }
        }

        static uint8_t code[MS_PROGRAM_MAX];
        emitter_t e = { code, 0, sizeof(code), 0 };
        static ms_entity_def_t defs[16];
        memset(defs, 0, sizeof(defs));
        for (int i = 0; i < p.nents; i++) {
            entdef_t *ed = &p.ents[i];
            int start_node = -1, upd_node = -1;
            char start_type[24] = "start", update_type[24] = "update";
            if (ed->graph[0]) {
                snprintf(start_type, sizeof(start_type), "start_%.15s", ed->graph);
                snprintf(update_type, sizeof(update_type), "update_%.15s", ed->graph);
            }
            int global_start = -1, global_update = -1;
            for (int k = 0; k < p.nnodes; k++) {
                if (!strcmp(p.nodes[k].type, "start")) global_start = p.nodes[k].id;
                if (!strcmp(p.nodes[k].type, "update")) global_update = p.nodes[k].id;
                if (strcmp(start_type, "start") && !strcmp(p.nodes[k].type, start_type)) start_node = p.nodes[k].id;
                if (strcmp(update_type, "update") && !strcmp(p.nodes[k].type, update_type)) upd_node = p.nodes[k].id;
            }
            if (start_node < 0) start_node = global_start;
            if (upd_node < 0) upd_node = global_update;
            cc_t cc = { &p, &e, 0 };
            size_t sc = 0, uc = 0;
            if (start_node >= 0) { sc = e.len; map_add((int)sc, start_node, 'r', "start"); compile_chain(&cc, start_node, 0); eop(&e, MSOP_RET, 0, 0, 0); }
            if (upd_node >= 0) { uc = e.len; map_add((int)uc, upd_node, 'r', "update"); compile_chain(&cc, upd_node, 0); eop(&e, MSOP_RET, 0, 0, 0); }
            defs[i].start_pc = start_node >= 0 ? (uint16_t)sc : 0xFFFFu;
            defs[i].update_pc = upd_node >= 0 ? (uint16_t)uc : 0xFFFFu;
            defs[i].sheet = (uint16_t)(ed->sheet >= 0 && ed->sheet < p.nsheets ? ed->sheet : 0);
            defs[i].anim = (uint16_t)ed->anim;
            defs[i].x = (int16_t)ed->x; defs[i].y = (int16_t)ed->y;
            defs[i].priority = (uint8_t)ed->priority;
            snprintf(defs[i].name, sizeof(defs[i].name), "%.15s", ed->name);
        }
        const size_t code_len = (e.len + 3) & ~(size_t)3;
        const size_t total = 32 + code_len + (size_t)p.nents * 32;
        uint8_t *prog = calloc(1, total);
        if (!prog) { snprintf(out->error, sizeof(out->error), "out of memory"); return -6; }
        ms_wr32(prog, MS_PROG_MAGIC); ms_wr32(prog + 4, 1);
        ms_wr32(prog + 8, (uint32_t)code_len); ms_wr32(prog + 12, (uint32_t)(32 + code_len));
        ms_wr16(prog + 16, (uint16_t)p.nents);
        ms_wr16(prog + 18, 0); ms_wr16(prog + 20, 0);
        memcpy(prog + 32, code, e.len);
        memcpy(prog + 32 + code_len, defs, (size_t)p.nents * 32);
        int rc2 = ms_cart_add(&cw, "program", MS_A_PROGRAM, prog, total);
        free(prog);
        if (rc2 != MS_CART_OK) {
            snprintf(out->error, sizeof(out->error), "compiled program rejected (%zu B): %s", total, ms_cart_err_str(rc2));
            return -7;
        }
        out->programs++;
    }

    const int len = ms_cart_finish(&cw);
    if (len <= 0) {
        snprintf(out->error, sizeof(out->error), "cart finalise failed: %s", ms_cart_err_str(len));
        return -8;
    }
    out->cart_len = (size_t)len;
    map_dump(path);
    return 0;
}

int ms_build_project(const char *project_path, ms_build_result_t *out)
{
    return ms_build_project_opts(project_path, out, 0);
}

