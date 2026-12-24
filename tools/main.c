/* SPDX-License-Identifier: Apache-2.0 */
/* mosaic — command line: build, validate, run, inspect, convert, rom.
 *
 * `run` is the agent's eye. It can replay a scripted pad, dump a per-frame
 * trace, and take screenshots at named frames, because "it built" is not
 * evidence that a frame happened. See docs/18-debug-protocol.md. */
#include "mosaic/ms_save.h"
#include "mosaic/ms_prefs.h"
#include "mosaic/ms_build.h"
#include "mosaic/ms_cart.h"
#include "mosaic/ms_core.h"
#include "mosaic/ms_game.h"
#include "mosaic/ms_input.h"
#include "mosaic/ms_motion.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _MSC_VER
/* MSVC lacks strtok_r; small shim keeps the CLI single-source. */
static char *strtok_r(char *str, const char *delim, char **saveptr)
{
    return strtok_s(str, delim, saveptr);
}
#endif

/* MinGW ships strtok_r but not setenv; MSVC ships neither. */
static int setenv_safe(const char *name, const char *value, int overwrite)
{
#ifdef _WIN32
    if (!overwrite && getenv(name)) return 0;
    return _putenv_s(name, value);
#else
    return setenv(name, value, overwrite);
#endif
}

/* tools/video_main.c — `mosaic video` verbs (encode/compose/info/frames/web). */
int mosaic_video_main(int argc, char **argv);
/* tools/host_main.c — `mosaic host`, the Topology A endpoint (docs/23). */
int mosaic_host_main(int argc, char **argv);
/* tools/save_main.c — `mosaic save`, the cartridge save image (PLAT-031). */
int mosaic_save_main(int argc, char **argv);
/* tools/budget_main.c — `mosaic budget`, per-subsystem frame cost (PLAT-004). */
int mosaic_budget_main(int argc, char **argv);

static const char *g_optrace;
static long g_ot_from = -1, g_ot_to = 1L << 30;
static void ot_hook(void *ud, uint32_t frame, int ent, uint32_t pc,
                    uint8_t op, uint8_t a, uint8_t b, uint8_t c)
{
    FILE *f = (FILE *)ud;
    if (!f || (long)frame < g_ot_from || (long)frame > g_ot_to) return;
    fprintf(f, "{\"f\":%u,\"i\":%d,\"pc\":%u,\"op\":%u,\"a\":%u,\"b\":%u,\"c\":%u}\n",
            frame, ent, pc, op, a, b, c);
}

static uint16_t g_fb[MS_SCREEN_W * MS_SCREEN_H];
static uint8_t g_arena[8192];

#define MAX_KEYS 64
#define MAX_SHOTS 16

typedef struct {
    int start, end;
    uint16_t add, del;
    int16_t tx, ty;
    uint8_t touch;
    /* PLAT-054: a script can move the console, not just press it. The values
     * are RAW sensor readings, so the whole pipeline (bias, filter, axis) is
     * what a script exercises — not a pre-baked angle. */
    int32_t gyro[3];        /* mdeg/s, device axes */
    int32_t acc[3];         /* milli-g */
    uint8_t has_gyro, has_acc;
    /* PLAT-062: the aim encoder, scripted the same way — detents this frame. */
    int32_t enc;
    uint8_t has_enc;
    /* PLAT-063: the encoder knob's push, as a level (1 = down on those frames). */
    uint8_t push, has_push;
} skey_t;

typedef struct {
    int frame;
    char path[240];
} shot_t;

static int usage(void)
{
    printf("mosaic <command> [args]\n"
           "  build <project.mpj> [-o game.mcart] [--canonical]\n"
           "  validate <game.mcart>\n"
           "  run <game.mcart> [--frames N] [--seed N] [--script in.txt] [--trace out.jsonl]\n"
           "                   [--shot FRAME=out.png ...] [--screenshot out.png]\n"
           "                   [--left] [--right] [--jump] [--json]\n"
           "  inspect <game.mcart>\n"
           "  validate <game.mcart> [--shipping]   (refuses stand-ins and qfa=1)\n"
           "  room <verb> FILE [...]             room.txt authoring: new show info set fill check render\n"
           "  convert <in.png> <out.spr2> [--grid 16x16] [--bpp 4]\n"
           "  rom <game.mcart> [-o game.mrom]\n"
           "\n"
           "script lines: START[-END] TOKENS   (UP DOWN LEFT RIGHT A B START SELECT L R MENU,\n"
           "        gyro=X,Y,Z  acc=X,Y,Z   raw motion (mdeg/s, milli-g)\n"
           "        enc=N                    encoder detents this frame (ms_aim / radial)\n"
        "        push=1|0                 encoder knob push this frame (radial)\n"
           "              -BTN to release, touch=X,Y; # starts a comment)\n");
    return 1;
}

static int cmd_build(int argc, char **argv)
{
    const char *out = "game.mcart";
    for (int i = 2; i < argc - 1; i++) if (!strcmp(argv[i], "-o")) out = argv[i + 1];
    static ms_build_result_t r;
    int canonical = 0;
    for (int i = 3; i < argc; i++) if (!strcmp(argv[i], "--canonical")) canonical = 1;
    for (int i = 3; i < argc; i++) if (!strcmp(argv[i], "--allow-qfa")) setenv_safe("MOSAIC_ALLOW_QFA", "1", 1);
    for (int i = 3; i < argc - 1; i++) if (!strcmp(argv[i], "--map")) setenv_safe("MOSAIC_MAP", argv[i + 1], 1);
    if (ms_build_project_opts(argv[2], &r, canonical) != 0) { fprintf(stderr, "build failed: %s\n", r.error); return 2; }
    /* A cart whose graph did not compile cleanly is suspect: refuse to write it
       rather than ship something that runs and does nothing (case 19). */
    if (ms_build_errors() > 0) {
        fprintf(stderr, "build stopped: %d unresolved input(s); no cartridge written\n", ms_build_errors());
        return 3;
    }
    FILE *f = fopen(out, "wb");
    if (!f || fwrite(r.cart, 1, r.cart_len, f) != r.cart_len) { fprintf(stderr, "cannot write %s\n", out); if (f) fclose(f); return 4; }
    fclose(f);
    printf("built %s: %zu bytes (cart16 v%d%s), %d sheets, %d songs, %d program(s), rating=%s\n",
           out, r.cart_len, MS_CART_VERSION, canonical ? ", canonical" : ", +ext", r.sheets, r.songs, r.programs, r.rating);
    return 0;
}

static uint8_t *slurp(const char *path, size_t *n)
{
    FILE *f = fopen(path, "rb"); if (!f) return NULL;
    fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc((size_t)sz); if (!b || fread(b, 1, (size_t)sz, f) != (size_t)sz) { fclose(f); free(b); return NULL; }
    fclose(f); *n = (size_t)sz; return b;
}

/* A name is a stand-in if the manifest's stand_in= line lists it. The line is
 * written by the build from the source filenames (docs/43), so a cart can carry
 * the fact without the reader knowing the naming convention. */
static int manifest_lists(const char *text, size_t n, const char *key, const char *name)
{
    const size_t kl = strlen(key);
    const char *p = text, *end = text + n;
    while (p < end && (size_t)(end - p) >= kl) {
        const char *nl = memchr(p, '\n', (size_t)(end - p));
        const char *le = nl ? nl : end;
        if ((size_t)(le - p) > kl && !strncmp(p, key, kl)) {
            const char *q = p + kl;
            while (q < le) {
                const char *c = memchr(q, ',', (size_t)(le - q));
                const char *re = c ? c : le;
                if (!name) {                     /* any non-empty entry counts */
                    if (re > q) return 1;
                } else if ((size_t)(re - q) == strlen(name) && !strncmp(q, name, strlen(name)))
                    return 1;
                q = re + 1;
            }
            return 0;
        }
        p = nl ? nl + 1 : end;
    }
    return 0;
}

static int cmd_validate(int argc, char **argv)
{
    size_t n; uint8_t *b = slurp(argv[2], &n);
    if (!b) { fprintf(stderr, "cannot read %s\n", argv[2]); return 2; }
    int shipping = 0;
    for (int i = 3; i < argc; i++) if (!strcmp(argv[i], "--shipping")) shipping = 1;

    ms_cart_t c; int rc = ms_cart_mount(&c, b, n);
    if (rc != 0) { printf("INVALID: %s (%d)\n", ms_cart_err_str(rc), rc); return 3; }
    printf("OK: \"%s\", %u assets, %zu bytes, flags=0x%04x\n", ms_cart_title(&c), c.count, n, c.flags);

    const char *man = NULL; size_t man_n = 0; ms_asset_t a;
    if (ms_cart_find_kind(&c, MS_A_MANIFEST, &a) == MS_CART_OK) { man = (const char *)a.data; man_n = a.size; }
    const int qfa = man && manifest_lists(man, man_n, "qfa=", "1");

    unsigned stand = 0;
    for (uint32_t i = 0; i < c.count; i++) {
        const uint8_t *e = b + c.toc_off + (size_t)i * MS_CART_TOC_ENTRY;
        const char *name = (const char *)e;
        const int si = man && manifest_lists(man, man_n, "stand_in=", name);
        if (si) stand++;
        printf("  %-16s kind=%u size=%u%s\n", name, ms_rd32(e + 32), ms_rd32(e + 40),
               si ? "  [stand-in]" : "");
    }
    if (stand) {
        printf("%u of %u assets are stand-ins — this cart must not ship\n", stand, c.count);
    }
    if (qfa) printf("qfa=1 — a test artifact, not a release\n");

    if (shipping && (stand || qfa)) {
        printf("SHIPPING REFUSED:");
        if (qfa) printf(" qfa=1");
        if (stand) printf("%s%u stand-in asset%s", qfa ? " and" : " ", stand, stand == 1 ? "" : "s");
        printf("\n");
        return 4;
    }
    return 0;
}

static int cmd_inspect(int argc, char **argv) { return cmd_validate(argc, argv); }

/* ---------------------------------------------------------------- script */

static uint16_t btn_mask(const char *t)
{
    if (!strcmp(t, "UP")) return MS_BTN_UP;
    if (!strcmp(t, "DOWN")) return MS_BTN_DOWN;
    if (!strcmp(t, "LEFT")) return MS_BTN_LEFT;
    if (!strcmp(t, "RIGHT")) return MS_BTN_RIGHT;
    if (!strcmp(t, "A")) return MS_BTN_A;
    if (!strcmp(t, "B")) return MS_BTN_B;
    if (!strcmp(t, "START")) return MS_BTN_START;
    if (!strcmp(t, "SELECT")) return MS_BTN_SELECT;
    if (!strcmp(t, "L")) return MS_BTN_L;
    if (!strcmp(t, "R")) return MS_BTN_R;
    if (!strcmp(t, "MENU")) return MS_BTN_MENU;
    return 0;
}

/* Returns 0, or -1 when the file cannot be read. Bad tokens are reported and
 * skipped: a typo in a button name should not silently become "no input". */
static int parse_script(const char *path, skey_t *keys, int *count)
{
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    char line[512];
    int n = 0, lineno = 0;
    while (fgets(line, sizeof line, f)) {
        lineno++;
        char *hash = strchr(line, '#');
        if (hash) *hash = 0;
        char *save = NULL;
        char *range = strtok_r(line, " \t\r\n", &save);
        if (!range) continue;
        if (n >= MAX_KEYS) { fprintf(stderr, "script: more than %d ranges\n", MAX_KEYS); break; }
        skey_t k; memset(&k, 0, sizeof k);
        k.end = 0x7fffffff;
        char *dash = strchr(range, '-');
        if (dash) { *dash = 0; k.start = atoi(range); k.end = atoi(dash + 1); }
        else k.start = atoi(range);
        char *tok;
        while ((tok = strtok_r(NULL, " \t\r\n", &save))) {
            if (!strncmp(tok, "touch=", 6)) {
                int x = 0, y = 0;
                if (sscanf(tok + 6, "%d,%d", &x, &y) == 2) { k.touch = 1; k.tx = (int16_t)x; k.ty = (int16_t)y; }
            } else if (!strncmp(tok, "gyro=", 5)) {
                int v[3];
                if (sscanf(tok + 5, "%d,%d,%d", &v[0], &v[1], &v[2]) == 3) {
                    k.has_gyro = 1;
                    for (int ax = 0; ax < 3; ax++) k.gyro[ax] = v[ax];
                } else fprintf(stderr, "script:%d: gyro= wants x,y,z in mdeg/s\n", lineno);
            } else if (!strncmp(tok, "acc=", 4)) {
                int v[3];
                if (sscanf(tok + 4, "%d,%d,%d", &v[0], &v[1], &v[2]) == 3) {
                    k.has_acc = 1;
                    for (int ax = 0; ax < 3; ax++) k.acc[ax] = v[ax];
                } else fprintf(stderr, "script:%d: acc= wants x,y,z in milli-g\n", lineno);
            } else if (!strncmp(tok, "enc=", 4)) {
                k.enc = atoi(tok + 4);
                k.has_enc = 1;
            } else if (!strncmp(tok, "push=", 5)) {
                k.push = (uint8_t)(atoi(tok + 5) ? 1 : 0);
                k.has_push = 1;
            } else if (tok[0] == '-') {
                uint16_t m = btn_mask(tok + 1);
                if (m) k.del |= m; else fprintf(stderr, "script:%d: unknown button '%s'\n", lineno, tok + 1);
            } else {
                uint16_t m = btn_mask(tok[0] == '+' ? tok + 1 : tok);
                if (m) k.add |= m; else fprintf(stderr, "script:%d: unknown token '%s'\n", lineno, tok);
            }
        }
        keys[n++] = k;
    }
    fclose(f);
    *count = n;
    return 0;
}

/* ---------------------------------------------------------------- run */

static uint32_t fb_crc(void)
{
    uint32_t h = 2166136261u;
    const uint8_t *p = (const uint8_t *)g_fb;
    for (size_t i = 0; i < MS_SCREEN_W * MS_SCREEN_H * 2u; i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

#define FX(v) ((double)(v) / 65536.0)

static void trace_frame(FILE *tf, int f, uint16_t held, ms_game_t *game)
{
    ms_vm_t *vm = &game->vm;
    fprintf(tf, "{\"f\":%d,\"held\":%u,\"crc\":\"%08x\",\"n\":%u,\"err\":%s",
            f, (unsigned)held, (unsigned)fb_crc(), (unsigned)vm->count,
            vm->error ? "\"" : "null");
    if (vm->error) {
        fputs(vm->errmsg, tf);    /* errmsg is a C string; keep it quote-free */
        fputc('"', tf);
    }
    fputc(',', tf);
    fputs("\"e\":[", tf);
    int first = 1;
    for (unsigned i = 0; i < vm->count; i++) {
        ms_vm_entity_t *en = &vm->ents[i];
        char name[17];
        memcpy(name, en->e.name, 16); name[16] = 0;
        fprintf(tf, "%s{\"i\":%u,\"nm\":\"%s\",\"x\":%.2f,\"y\":%.2f,\"vx\":%.2f,\"vy\":%.2f,"
                    "\"sp\":%u,\"fr\":%u,\"an\":%u,\"pr\":%u,\"pc\":%u,\"vis\":%u}",
                first ? "" : ",", i, name, FX(en->e.x), FX(en->e.y), FX(en->e.vx), FX(en->e.vy),
                (unsigned)en->e.sprite, (unsigned)en->e.frame, (unsigned)en->e.anim,
                (unsigned)en->e.priority, (unsigned)en->pc,
                (en->e.flags & MS_OAM_HIDE) ? 0u : 1u);
        first = 0;
    }
    fputc(']', tf);                     /* close the VM entity array */
    if (game->has_plat) {
        /* The platformer's numbers, in the same line as the VM's: state ids and
         * frames of warning are what a fight is made of, and they are not
         * visible in a 16 px sprite. */
        const ms_plat_player_t *pp = &game->plat.p;
        fprintf(tf, ",\"plat\":{\"hp\":%u,\"og\":%u,\"x\":%.2f,\"y\":%.2f,"
                "\"spin\":%u,\"st\":%u,\"scd\":%u,\"pk\":%u,\"pt\":%u,\"ev\":%u,\"co\":%u,\"pe\":%u,\"a\":[",
                (unsigned)pp->hp, (unsigned)pp->on_ground, FX(pp->x), FX(pp->y),
                (unsigned)pp->spinning, (unsigned)pp->spin_t, (unsigned)pp->spin_cd,
                (unsigned)pp->anim_key, (unsigned)pp->anim_t,
                (unsigned)pp->ev, (unsigned)pp->cancel_ok, (unsigned)game->plat.events);
        for (uint8_t i = 0; i < game->plat.n_act; i++) {
            const ms_actor_t *a = &game->plat.act[i];
            fprintf(tf, "%s{\"st\":%u,\"t\":%u,\"x\":%.2f,\"up\":%u,\"ab\":%u,\"at\":%u}",
                    i ? "," : "", (unsigned)a->state, (unsigned)a->t, FX(a->x),
                    (unsigned)a->alive, (unsigned)a->anim_base, (unsigned)a->anim_t);
        }
        fputs("]}", tf);
    }
    fputs("}\n", tf);
}

static int cmd_run(int argc, char **argv)
{
    uint32_t seed = 0;
    int have_seed = 0;
    const char *shot = NULL, *script = NULL, *trace = NULL, *cart_path = NULL;
    const char *save_path = NULL;
    for (int i = 2; i < argc - 1; i++) {
        if (!strcmp(argv[i], "--optrace")) g_optrace = argv[i + 1];
        if (!strcmp(argv[i], "--optrace-frames")) {
            /* "A-B" (inclusive) or "A" (single frame). The old prescan used
               atoi on the whole token, so "3-6" became 3 and the upper bound 0. */
            const char *w = argv[++i]; char *end = NULL;
            if (!w) { fprintf(stderr, "mosaic: --optrace-frames needs A-B\n"); return 2; }
            g_ot_from = strtol(w, &end, 10);
            if (end && (*end == '-' || *end == ':')) g_ot_to = strtol(end + 1, NULL, 10);
            else g_ot_to = g_ot_from;
            continue;
        }
    }
    int frames = 60, left = 0, right = 0, jump = 0, as_json = 0;
    shot_t shots[MAX_SHOTS]; int nshots = 0;
    skey_t keys[MAX_KEYS]; int nkeys = 0;

    for (int i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "--optrace") || !strcmp(argv[i], "--optrace-frames"))
            { i += (i + 1 < argc); }
        else if (!strcmp(argv[i], "--frames") && i + 1 < argc) frames = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--screenshot") && i + 1 < argc) shot = argv[++i];
        else if (!strcmp(argv[i], "--seed") && i + 1 < argc) {
            seed = (uint32_t)strtoul(argv[++i], NULL, 0); have_seed = 1; }
        else if (!strcmp(argv[i], "--script") && i + 1 < argc) script = argv[++i];
        else if (!strcmp(argv[i], "--trace") && i + 1 < argc) trace = argv[++i];
        else if (!strcmp(argv[i], "--save") && i + 1 < argc) save_path = argv[++i];
        else if (!strcmp(argv[i], "--shot") && i + 1 < argc) {
            char *spec = argv[++i];
            if (nshots < MAX_SHOTS) {
                char *eq = strchr(spec, '=');
                if (!eq) { fprintf(stderr, "--shot wants FRAME=PATH\n"); return 2; }
                *eq = 0;
                shots[nshots].frame = atoi(spec);
                snprintf(shots[nshots].path, sizeof shots[nshots].path, "%s", eq + 1);
                nshots++;
            }
        }
        else if (!strcmp(argv[i], "--left")) left = 1;
        else if (!strcmp(argv[i], "--right")) right = 1;
        else if (!strcmp(argv[i], "--jump")) jump = 1;
        else if (!strcmp(argv[i], "--json")) as_json = 1;
        else if (argv[i][0] != '-') cart_path = argv[i];
    }
    if (!cart_path) { fprintf(stderr, "run: no cart\n"); return 2; }
    if (script && parse_script(script, keys, &nkeys) != 0) {
        fprintf(stderr, "cannot read script %s\n", script); return 2;
    }
    if (frames <= 0 || frames > 100000) { fprintf(stderr, "run: bad --frames %d\n", frames); return 2; }

    size_t n; uint8_t *b = slurp(cart_path, &n);
    if (!b) { fprintf(stderr, "cannot read %s\n", cart_path); return 2; }
    ms_cart_t cart;
    int mrc = ms_cart_mount(&cart, b, n);
    if (mrc != MS_CART_OK) { fprintf(stderr, "cart invalid: %s\n", ms_cart_err_str(mrc)); return 3; }
    ms_config_t cfg = { 0 };
    cfg.audio_hz = MS_AUDIO_HZ; cfg.voices = 16; cfg.music_voices = 12; cfg.sfx_voices = 4;
    ms_core_t core;
    if (ms_core_init(&core, &cfg, g_fb, g_arena, sizeof(g_arena)) != 0) { fprintf(stderr, "core init failed\n"); return 4; }
    ms_game_t game;
    int rc = ms_game_load(&game, &cart, &core.ppu, &core.synth);
    if (rc != 0) { fprintf(stderr, "game load failed: %s\n", ms_game_error(&game)); return 5; }
    cfg.mode = game.man.mode; cfg.qfa = game.man.qfa;
    ms_core_shutdown(&core);
    if (ms_core_init(&core, &cfg, g_fb, g_arena, sizeof(g_arena)) != 0) return 4;
    core.ppu = game.ppu[0];
    rc = ms_game_load(&game, &cart, &core.ppu, &core.synth);
    /* PLAT-033: one flag, the same generator the SEED opcode uses. */
    if (have_seed) ms_vm_seed(&game.vm, seed);
    if (rc != 0) { fprintf(stderr, "game load failed: %s\n", ms_game_error(&game)); return 5; }

    FILE *tf = trace ? fopen(trace, "w") : NULL;
    if (trace && !tf) { fprintf(stderr, "cannot write trace %s\n", trace); return 6; }

    ms_input_t in; ms_input_clear(&in);

    /* PLAT-024: a cart's feel settings live in its save image, and the console's
     * `motion=off` can veto. With --save the run reads the record, so a script
     * exercises what the player would actually get. */
    ms_prefs_t prefs; ms_prefs_default(&prefs);
    int prefs_loaded = 0;
    /* PLAT-031: the same image is the cart's own save memory. The host opens it
     * with the identity the cart declares (dev, save_id, and the build's crc
     * when the cartridge home is asked for) and hands the game a store; the VM's
     * SAVEWR/SAVELD opcodes read and write records in it, and the image is
     * written back to the file after the last frame. On a console the same bytes
     * live in the device's store (PLAT-016, unmeasured). */
    uint8_t *simg = NULL; size_t sn = 0;
    ms_save_store_t store; ms_save_store_clear(&store);
    int save_bound = 0, save_changed = 0;
    if (save_path) {
        FILE *sf = fopen(save_path, "rb");
        if (sf) {
            fseek(sf, 0, SEEK_END); long sz = ftell(sf); fseek(sf, 0, SEEK_SET);
            if (sz > 0) {
                simg = malloc((size_t)sz);
                if (simg) sn = fread(simg, 1, (size_t)sz, sf);
            }
            fclose(sf);
        }
        if (!simg || sn == 0) {
            fprintf(stderr, "run: cannot read %s (create it with `mosaic save init`)\n", save_path);
            free(simg);
            return 2;
        }
        ms_save_t sv; unsigned sfl = 0;
        const int orc = ms_save_open_raw(&sv, simg, sn, &sfl);
        if (orc != MS_SAVE_OK) {
            fprintf(stderr, "run: %s: %s\n", save_path, ms_save_err_str(orc));
        } else {
            uint8_t pbody[MS_PREFS_BYTES]; size_t pbl = 0;
            const int prc = ms_save_prefs_read(&sv, pbody, sizeof pbody, &pbl);
            if (prc == MS_SAVE_E_EMPTY) prefs_loaded = 1;         /* defaults, and say so */
            else if (prc != MS_SAVE_OK)
                fprintf(stderr, "run: prefs in %s: %s\n", save_path, ms_save_err_str(prc));
            else if (ms_prefs_decode(&prefs, pbody, pbl) == 0) prefs_loaded = 1;
            else fprintf(stderr, "run: prefs in %s: not a record this build reads\n", save_path);

            /* the cart's own memory, opened with the identity it declares */
            ms_save_cfg_t scfg;
            if (ms_save_cfg_from_cart(&cart, &scfg)) {
                const unsigned homes[2] = { MS_SAVE_LOC_CONSOLE, MS_SAVE_LOC_CART };
                int last = MS_SAVE_E_LOC;
                for (int h = 0; h < 2 && !save_bound; h++) {
                    const uint8_t bit = homes[h] == MS_SAVE_LOC_CONSOLE ? MS_SAVE_DECL_CONSOLE : MS_SAVE_DECL_CART;
                    if (!(scfg.decl & bit)) continue;
                    ms_save_id_t sid;
                    ms_save_id_from_cfg(&sid, &scfg, (uint8_t)homes[h], ms_cart_build_crc(&cart));
                    unsigned ifl = 0;
                    last = ms_save_open(&sv, simg, sn, &sid, &ifl);
                    if (last == MS_SAVE_OK) {
                        ms_save_store_attach(&store, &sv);
                        save_bound = 1;
                    }
                }
                if (save_bound) ms_game_bind_save(&game, &store);
                else fprintf(stderr, "run: %s is not this cart's save: %s (make one with `mosaic save init FILE --cart <cart>`)\n",
                              save_path, ms_save_err_str(last));
            }
        }
    } else {
        ms_save_cfg_t scfg;
        if (ms_save_cfg_from_cart(&cart, &scfg))
            fprintf(stderr, "run: cart declares a save; no --save FILE, so it has no save memory\n");
    }

    /* PLAT-024/062: the player's sensitivity multiplies the cart's aim tuning.
     * Defaults (256 = unity) when there is no save; binding twice is safe. */
    ms_game_bind_prefs(&game, &prefs);

    ms_motion_t motion; ms_motion_defaults(&motion);
    int have_motion = 0;
    for (int k = 0; k < nkeys; k++) if (keys[k].has_gyro || keys[k].has_acc) have_motion = 1;
    if (!ms_prefs_motion_on(&prefs, NULL)) have_motion = 0;   /* the player said off */
    int motion_frames = 0;
    int32_t peak_rate = 0, peak_tilt = 0;
    int64_t audio_energy = 0;
    int first_err_frame = -1;
    char first_err[64]; first_err[0] = 0;
    unsigned max_entities = 0;

    FILE *otf = g_optrace ? fopen(g_optrace, "w") : NULL;
    if (otf) ms_vm_set_trace(&game.vm, ot_hook, otf);
    for (int f = 0; f < frames; f++) {
        uint16_t held = 0;
        int tx = -1, ty = -1;
        int32_t gx[3] = { 0, 0, 0 }, ac[3] = { 0, 0, 1000 };
        int enc_now = 0, push_now = 0;
        if (left) held |= MS_BTN_LEFT;
        if (right) held |= MS_BTN_RIGHT;
        if (jump && f == 10) held |= MS_BTN_A;
        for (int k = 0; k < nkeys; k++) {
            if (f < keys[k].start || f > keys[k].end) continue;
            held |= keys[k].add;
            held &= (uint16_t)~keys[k].del;
            if (keys[k].touch) { tx = keys[k].tx; ty = keys[k].ty; }
            if (keys[k].has_gyro) for (int ax = 0; ax < 3; ax++) gx[ax] = keys[k].gyro[ax];
            if (keys[k].has_enc) enc_now = keys[k].enc;
            if (keys[k].has_push) push_now = keys[k].push ? 1 : 0;
            if (keys[k].has_acc)  for (int ax = 0; ax < 3; ax++) ac[ax] = keys[k].acc[ax];
        }
        ms_input_edge(&in, held);
        in.enc_delta = (int16_t)enc_now;
        in.enc_push = (uint8_t)push_now;
        in.touch_x = (int16_t)tx; in.touch_y = (int16_t)ty;
        in.touch_active = (tx >= 0) ? 1 : 0;
        {
            /* One raw sample per frame is what a 60 Hz host has; a device feeds
             * the real burst and gets the averaging. */
            ms_motion_in_t mi;
            memset(&mi, 0, sizeof mi);
            mi.acc_mg[0] = ac[0]; mi.acc_mg[1] = ac[1]; mi.acc_mg[2] = ac[2];
            mi.temp_mc = 25000;
            if (have_motion) {
                for (int ax = 0; ax < 3; ax++) mi.rate_mdps[0][ax] = gx[ax];
                mi.count = 1;
            }
            ms_motion_update(&motion, &mi, 1000 / 60);
            for (int ax = 0; ax < 3; ax++) in.gyro_dps[ax] = motion.rate_dps[ax];
            in.tilt_deg[0] = motion.tilt_deg[0];
            in.tilt_deg[1] = motion.tilt_deg[1];
            in.motion_ok = motion.present;
            if (motion.present) {
                motion_frames++;
                for (int ax = 0; ax < 3; ax++) {
                    int32_t v = motion.gyro.rate[ax] < 0 ? -motion.gyro.rate[ax] : motion.gyro.rate[ax];
                    if (v > peak_rate) peak_rate = v;
                }
                for (int ax = 0; ax < 2; ax++) {
                    int32_t v = motion.tilt.angle[ax] < 0 ? -motion.tilt.angle[ax] : motion.tilt.angle[ax];
                    if (v > peak_tilt) peak_tilt = v;
                }
            }
        }
        ms_core_run_frame(&core, &game, &in);
        for (int i = 0; i < 1152 * 2; i++) audio_energy += core.abuf[i] < 0 ? -core.abuf[i] : core.abuf[i];
        if (game.vm.count > max_entities) max_entities = game.vm.count;
        if (game.vm.error && first_err_frame < 0) {
            first_err_frame = f;
            snprintf(first_err, sizeof first_err, "%s", game.vm.errmsg);
        }
        if (tf) trace_frame(tf, f, held, &game);
        for (int s = 0; s < nshots; s++) {
            if (shots[s].frame == f) {
                if (ms_write_png(shots[s].path, MS_SCREEN_W, MS_SCREEN_H, g_fb) != 0) {
                    fprintf(stderr, "screenshot failed: %s\n", shots[s].path);
                } else if (!as_json) {
                    printf("wrote %s (frame %d)\n", shots[s].path, f);
                }
            }
        }
    }
    if (tf) fclose(tf);
    if (otf) fclose(otf);

    /* PLAT-031: a VM write landed in the image; make the file match. Every
     * ms_save_write already committed inside the image (commit word last), so a
     * cut before this line leaves the previous copy authoritative, not torn. */
    if (save_bound && game.save_dirty) {
        FILE *wf = fopen(save_path, "wb");
        if (wf && fwrite(simg, 1, sn, wf) == sn) { fclose(wf); save_changed = 1; }
        else { if (wf) fclose(wf); fprintf(stderr, "run: cannot write %s\n", save_path); }
    }
    free(simg);

    if (shot) {
        if (ms_write_png(shot, MS_SCREEN_W, MS_SCREEN_H, g_fb) != 0) { fprintf(stderr, "screenshot failed\n"); return 6; }
        if (!as_json) printf("wrote %s\n", shot);
    }

    if (as_json) {
        printf("{\"prog\":{\"boot\":%u,\"frame\":%u,\"code\":%u,\"defs\":[",
               (unsigned)game.prog.boot_pc, (unsigned)game.prog.frame_pc,
               (unsigned)game.prog.code_size);
        for (unsigned i = 0; i < game.prog.entity_count; i++) {
            char nm[17]; memcpy(nm, game.prog.defs[i].name, 16); nm[16] = 0;
            printf("%s{\"i\":%u,\"nm\":\"%s\",\"start\":%u,\"upd\":%u}",
                   i ? "," : "", i, nm,
                   (unsigned)game.prog.defs[i].start_pc,
                   (unsigned)game.prog.defs[i].update_pc);
        }
        printf("]}}\n");
    }
    if (as_json) {
        printf("{\"cart\":\"%s\",\"frames\":%d,\"entities\":%u,\"max_entities\":%u,"
               "\"audio_energy\":%lld,\"vm_error\":%s",
               cart_path, frames, (unsigned)game.vm.count, max_entities, (long long)audio_energy,
               first_err_frame >= 0 ? "\"" : "null");
        if (first_err_frame >= 0) printf("%s\"}", first_err);
        else printf("}");
        printf("\n");
        if (first_err_frame >= 0) printf("{\"first_error_frame\":%d}\n", first_err_frame);
    } else {
        if (prefs_loaded) {
            char pl[128];
            printf("prefs: %s\n", ms_prefs_str(&prefs, pl, sizeof pl));
        }
        if (save_bound) printf("save: %s %s\n", save_path, save_changed ? "updated" : "unchanged");
        if (motion_frames)
            printf("motion: %d frames, peak rate %ld mdeg/s, peak tilt %ld mdeg\n",
                   motion_frames, (long)peak_rate, (long)peak_tilt);
        printf("ran %d frames, %u entities (max %u), audio energy %lld%s%s\n",
               frames, (unsigned)game.vm.count, max_entities, (long long)audio_energy,
               first_err_frame >= 0 ? ", VM error at frame " : "",
               first_err_frame >= 0 ? "" : "");
        if (first_err_frame >= 0) printf("VM error at frame %d: %s\n", first_err_frame, first_err);
    }
    return first_err_frame >= 0 ? 7 : 0;
}

static int cmd_convert(int argc, char **argv)
{
    int gw = 16, gh = 16, bpp = 4;
    for (int i = 4; i < argc - 1; i++) {
        if (!strcmp(argv[i], "--grid")) sscanf(argv[i + 1], "%dx%d", &gw, &gh);
        if (!strcmp(argv[i], "--bpp")) bpp = atoi(argv[i + 1]);
    }
    int rc = ms_convert_sprite(argv[2], argv[3], gw, gh, bpp);
    if (rc != 0) { fprintf(stderr, "convert failed (%d)\n", rc); return 2; }
    printf("wrote %s\n", argv[3]);
    return 0;
}

static int cmd_rom(int argc, char **argv)
{
    const char *out = "game.mrom";
    for (int i = 3; i < argc - 1; i++) if (!strcmp(argv[i], "-o")) out = argv[i + 1];
    size_t n; uint8_t *b = slurp(argv[2], &n);
    if (!b) return 2;
    ms_cart_t c;
    if (ms_cart_mount(&c, b, n) != 0) { fprintf(stderr, "cart invalid\n"); return 3; }
    uint8_t hdr[32]; memset(hdr, 0, 32);
    memcpy(hdr, "MOSROM01", 8);
    ms_wr32(hdr + 8, (uint32_t)n);
    ms_wr32(hdr + 12, ms_crc32(b, n));
    ms_wr32(hdr + 16, 0x00200000u);   /* flash offset of the data partition */
    ms_wr32(hdr + 20, 0x00400000u);   /* partition size */
    strncpy((char *)hdr + 24, "MOZA", 4);
    FILE *f = fopen(out, "wb");
    if (!f) return 4;
    fwrite(hdr, 1, 32, f); fwrite(b, 1, n, f); fclose(f);
    printf("wrote %s (%zu bytes payload, flash at 0x00200000)\n", out, n);
    return 0;
}

int mosaic_audio_main(int argc, char **argv);
int mosaic_room_main(int argc, char **argv);

int main(int argc, char **argv)
{
    if (argc < 2) return usage();
    if (!strcmp(argv[1], "build")) return argc >= 3 ? cmd_build(argc, argv) : usage();
    if (!strcmp(argv[1], "validate")) return argc >= 3 ? cmd_validate(argc, argv) : usage();
    if (!strcmp(argv[1], "inspect")) return argc >= 3 ? cmd_inspect(argc, argv) : usage();
    if (!strcmp(argv[1], "run")) return argc >= 3 ? cmd_run(argc, argv) : usage();
    if (!strcmp(argv[1], "host")) return mosaic_host_main(argc, argv);
    if (!strcmp(argv[1], "save")) return mosaic_save_main(argc, argv);
    if (!strcmp(argv[1], "budget")) return mosaic_budget_main(argc, argv);
    if (!strcmp(argv[1], "room")) return mosaic_room_main(argc, argv);
    if (!strcmp(argv[1], "convert")) return argc >= 4 ? cmd_convert(argc, argv) : usage();
    if (!strcmp(argv[1], "rom")) return argc >= 3 ? cmd_rom(argc, argv) : usage();
    if (!strcmp(argv[1], "video")) return mosaic_video_main(argc, argv);
    if (!strcmp(argv[1], "audio")) return mosaic_audio_main(argc - 1, argv + 1);
    return usage();
}
