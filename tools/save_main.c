/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — tools/save_main.c: `mosaic save`.
 *
 * The roadmap promised `mosaic save` with list/read/write/dump/import/export,
 * and a save format nobody can inspect from a terminal is a format that gets
 * debugged by guesswork. Every verb works on a plain file, which is also the
 * console's save image — same bytes, different home.
 */
#include "mosaic/ms_prefs.h"
#include "mosaic/ms_save.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int usage(void)
{
    fprintf(stderr,
        "usage: mosaic save <verb> <file.msav> [args] [--dev-key KEY]\n"
        "  init FILE [--bytes N] [--slots N] [--dev NAME] [--save-id NAME]\n"
        "            [--cart-crc HEX] [--loc console|cart] [--cart CART]\n"
        "  info FILE                  identity, size, slots\n"
        "  list FILE                  one line per slot\n"
        "  read FILE SLOT [OUT]       body to OUT, or to stdout\n"
        "  write FILE SLOT NAME BODY  write a body file into a slot\n"
        "  erase FILE SLOT\n"
        "  dump FILE                  header and per-record detail\n"
        "  export FILE BUNDLE         .msv transfer bundle\n"
        "  import FILE BUNDLE\n"
        "  verify FILE\n"
        "A signed image needs the same --dev-key on every verb.\n");
    return 2;
}

static uint8_t *slurp(const char *path, size_t *n)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    const long len = ftell(f);
    if (len <= 0) { fclose(f); return NULL; }
    rewind(f);
    uint8_t *b = (uint8_t *)malloc((size_t)len);
    if (!b) { fclose(f); return NULL; }
    if (fread(b, 1, (size_t)len, f) != (size_t)len) { free(b); fclose(f); return NULL; }
    fclose(f);
    *n = (size_t)len;
    return b;
}

static int spit(const char *path, const void *b, size_t n)
{
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    const int ok = fwrite(b, 1, n, f) == n;
    fclose(f);
    return ok ? 0 : -1;
}

/* Read the identity back out of an image so the write verbs do not need the
 * caller to retype what the file already says. The MAC key still has to be
 * supplied: that is the one thing an image deliberately does not store. */
static void derive(const uint8_t *img, ms_save_id_t *id, const char *key)
{
    memset(id, 0, sizeof *id);
    id->dev_key = key;
    const unsigned ver = ms_rd16(img + 4);
    if (ver == 1u) { id->cart_crc = ms_rd32(img + 10); id->loc = MS_SAVE_LOC_ANY; return; }
    id->loc = img[9];
    id->app_id = ms_rd32(img + 12);
    id->dev_id = (uint32_t)ms_rd16(img + 16) | ((uint32_t)ms_rd16(img + 18) << 16);
    id->cart_crc = ms_rd32(img + 20);
}

static const char *arg_of(int argc, char **argv, const char *flag)
{
    for (int i = 2; i + 1 < argc; i++) if (!strcmp(argv[i], flag)) return argv[i + 1];
    return NULL;
}

static int verb_init(int argc, char **argv, const char *path)
{
    ms_save_cfg_t cfg;
    memset(&cfg, 0, sizeof cfg);
    const char *v;
    if ((v = arg_of(argc, argv, "--dev"))) snprintf(cfg.dev, sizeof cfg.dev, "%s", v);
    if ((v = arg_of(argc, argv, "--save-id"))) snprintf(cfg.save_id, sizeof cfg.save_id, "%s", v);
    if ((v = arg_of(argc, argv, "--dev-key"))) snprintf(cfg.dev_key, sizeof cfg.dev_key, "%s", v);
    cfg.bytes = 8192u;
    cfg.slots = 4u;
    if ((v = arg_of(argc, argv, "--bytes"))) cfg.bytes = (unsigned)strtoul(v, NULL, 0);
    if ((v = arg_of(argc, argv, "--slots"))) cfg.slots = (unsigned)strtoul(v, NULL, 0);
    /* PLAT-031: --cart CART takes the whole identity from the cartridge itself
     * (dev, save_id, the build's crc, and the home it declared), so the one
     * command between a built cart and `mosaic run --save FILE CART` is
     * `mosaic save init FILE --cart CART`. */
    unsigned cart_loc = MS_SAVE_LOC_CONSOLE;
    uint32_t cart_crc = 0;
    int from_cart = 0;
    const char *cartp = arg_of(argc, argv, "--cart");
    if (cartp) {
        size_t cn = 0;
        uint8_t *cb = slurp(cartp, &cn);
        ms_cart_t cart;
        ms_save_cfg_t cc;
        if (!cb) { fprintf(stderr, "save: cannot read cart %s\n", cartp); return 3; }
        if (ms_cart_mount(&cart, cb, cn) != MS_CART_OK) {
            fprintf(stderr, "save: %s is not a valid cart\n", cartp); free(cb); return 3;
        }
        if (!ms_save_cfg_from_cart(&cart, &cc)) {
            fprintf(stderr, "save: %s declares no save (no save= in its manifest)\n", cartp);
            free(cb); return 3;
        }
        snprintf(cfg.dev, sizeof cfg.dev, "%.32s", cc.dev);
        snprintf(cfg.save_id, sizeof cfg.save_id, "%.24s", cc.save_id);
        snprintf(cfg.dev_key, sizeof cfg.dev_key, "%.32s", cc.dev_key);
        if (!arg_of(argc, argv, "--bytes")) cfg.bytes = cc.bytes;
        if (!arg_of(argc, argv, "--slots")) cfg.slots = cc.slots;
        cart_loc = (cc.decl & MS_SAVE_DECL_CONSOLE) ? MS_SAVE_LOC_CONSOLE : MS_SAVE_LOC_CART;
        cart_crc = ms_cart_build_crc(&cart);
        from_cart = 1;
        free(cb);
    }

    cfg.dev_id = ms_id32(cfg.dev);
    cfg.app_id = ms_id32(cfg.save_id[0] ? cfg.save_id : cfg.dev);

    ms_save_id_t id;
    ms_save_id_from_cfg(&id, &cfg, from_cart ? (uint8_t)cart_loc : (uint8_t)MS_SAVE_LOC_CONSOLE,
                        from_cart ? cart_crc : 0);
    if ((v = arg_of(argc, argv, "--cart-crc"))) id.cart_crc = (uint32_t)strtoul(v, NULL, 16);
    if ((v = arg_of(argc, argv, "--loc"))) {
        id.loc = !strcmp(v, "cart") ? MS_SAVE_LOC_CART : MS_SAVE_LOC_CONSOLE;
    }

    uint8_t *img = (uint8_t *)malloc(cfg.bytes);
    if (!img) { fprintf(stderr, "save: out of memory\n"); return 3; }
    unsigned fl = 0;
    ms_save_t s;
    const int rc = ms_save_format(&s, img, cfg.bytes, &id, cfg.slots, &fl);
    if (rc != 0) {
        fprintf(stderr, "save: format failed: %s\n", ms_save_err_str(rc));
        free(img);
        return 3;
    }
    if (spit(path, img, cfg.bytes) != 0) {
        fprintf(stderr, "save: cannot write %s\n", path);
        free(img);
        return 3;
    }
    printf("%s: %u bytes, %u slots, dev %08x, app %08x, %s home\n", path,
           (unsigned)cfg.bytes, cfg.slots, id.dev_id, id.app_id,
           id.loc == MS_SAVE_LOC_CART ? "cart" : "console");
    free(img);
    return 0;
}

static int open_any(const char *path, uint8_t **img, size_t *n, ms_save_t *s,
                    ms_save_id_t *id, int raw, const char *key, unsigned *fl)
{
    *img = slurp(path, n);
    if (!*img) { fprintf(stderr, "save: cannot read %s\n", path); return 3; }
    if (raw) {
        const int rc = ms_save_open_raw(s, *img, *n, fl);
        if (rc != 0) {
            fprintf(stderr, "save: %s: %s\n", path, ms_save_err_str(rc));
            free(*img); *img = NULL;
            return 3;
        }
        return 0;
    }
    derive(*img, id, key);
    const int rc = ms_save_open(s, *img, *n, id, fl);
    if (rc != 0) {
        fprintf(stderr, "save: %s: %s\n", path, ms_save_err_str(rc));
        free(*img); *img = NULL;
        return 3;
    }
    return 0;
}

/* PLAT-031: the fmt word lives in the record's MAC-covered header, so a raw
 * open (list/read/dump without the image's identity) cannot check it and
 * rec_state leaves it 0. Show that as "--" rather than a fmt 0 that looks like
 * the record's own value; the verified path (store bind, `mosaic run --save`)
 * sees the real number. */
static const char *fmt_cell(const ms_save_t *s, uint16_t fmt)
{
    static char b[8];
    if (s && s->unverified) snprintf(b, sizeof b, "--");
    else snprintf(b, sizeof b, "%u", (unsigned)fmt);
    return b;
}

int mosaic_save_main(int argc, char **argv)
{
    if (argc < 3) return usage();
    const char *verb = argv[2];
    const char *path = argv[3];
    if (!strcmp(verb, "init")) return verb_init(argc, argv, path);
    if (argc < 4) return usage();

    const char *key = arg_of(argc, argv, "--dev-key");
    const int raw = !strcmp(verb, "info") || !strcmp(verb, "list") ||
                    !strcmp(verb, "verify") || !strcmp(verb, "dump") ||
                    !strcmp(verb, "read");
    uint8_t *img = NULL; size_t n = 0; ms_save_t s; ms_save_id_t id; unsigned fl = 0;
    if (open_any(path, &img, &n, &s, &id, raw, key, &fl) != 0) return 3;
    int rc = 0;

    if (!strcmp(verb, "info")) {
        printf("%s: %zu bytes, %u slots, stride %u, max body %u, v%u\n"
               "  dev %08x  app %08x  cart_crc %08x  %s home%s\n",
               path, n, s.slots, s.stride, s.max_body, s.ver, s.dev_id, s.app_id,
               s.cart_crc, s.loc == MS_SAVE_LOC_CART ? "cart" : "console",
               (fl & MS_SAVE_F_LEGACY) ? "  [v1 legacy]" : "");
    } else if (!strcmp(verb, "list")) {
        ms_save_ent_t e[MS_SAVE_SLOTS_MAX];
        unsigned cnt = 0;
        ms_save_list(&s, e, MS_SAVE_SLOTS_MAX, &cnt);
        for (unsigned i = 0; i < cnt; i++)
            printf("  slot %u  %-8s  %5s  %4u bytes  fmt %s  seq %u\n", e[i].slot,
                   e[i].valid ? e[i].name : "-", e[i].valid ? "full" : "empty",
                   e[i].len, fmt_cell(&s, e[i].fmt), e[i].seq);
    } else if (!strcmp(verb, "dump")) {
        printf("  header: magic %08x ver %u bytes %u slots %u loc %u\n",
               ms_rd32(img), ms_rd16(img + 4), ms_rd16(img + 6), img[8], img[9]);
        for (unsigned slot = 0; slot < s.slots; slot++) {
            for (unsigned w = 0; w < 2; w++) {
                const uint8_t *r = img + (s.ver == 1u ? MS_SAVE_HDR_V1 : s.ver == 2u ? MS_SAVE_HDR_V2 : MS_SAVE_HDR) +
                                    (size_t)(slot * 2u + w) * s.stride;
                const int magic_ok = ms_rd32(r) == MS_SAVE_COPY_MAGIC;
                printf("  slot %u copy %u: %s seq %u len %u hcrc %04x\n", slot, w,
                       magic_ok ? "used" : "blank", ms_rd32(r + 4), ms_rd16(r + 8),
                       ms_rd16(r + (s.ver == 1u ? 24u : 36u)));
            }
        }
    } else if (!strcmp(verb, "prefs")) {
        uint8_t body[MS_PREFS_BYTES]; size_t bl = 0;
        ms_prefs_t p; ms_prefs_default(&p);
        int loaded = 0;
        const int prc = ms_save_prefs_read(&s, body, sizeof body, &bl);
        if (prc == MS_SAVE_OK) { if (ms_prefs_decode(&p, body, bl) == 0) loaded = 1; }
        else if (prc != MS_SAVE_E_EMPTY) {
            fprintf(stderr, "save: %s\n", ms_save_err_str(prc));
            rc = 4;
        }
        int changed = 0;
        const char *v;
        if ((v = arg_of(argc, argv, "--motion"))) {
            if (!strcmp(v, "off")) p.flags |= MS_PREFS_F_MOTION_OFF;
            else p.flags &= (uint8_t)~MS_PREFS_F_MOTION_OFF;
            changed = 1;
        }
        for (int i = 2; i + 1 < argc; i++) {
            int use = -1;
            char nm[16]; int val = 0;
            const int is_sens = !strcmp(argv[i], "--sens");
            const int is_expo = !strcmp(argv[i], "--expo");
            if (is_sens || is_expo) {
                if (sscanf(argv[i + 1], "%15[^=]=%d", nm, &val) == 2) {
                    use = !strcmp(nm, "aim") ? 0 : !strcmp(nm, "steer") ? 1
                        : !strcmp(nm, "fly") ? 2 : -1;
                    if (use < 0) { fprintf(stderr, "save: use is aim, steer or fly, not '%s'\n", nm); rc = 2; }
                    else if (is_sens) { p.sens_q8[use] = (int16_t)val; changed = 1; }
                    else { p.expo_q8[use] = (int16_t)val; changed = 1; }
                } else { fprintf(stderr, "save: %s wants USE=N, e.g. steer=384\n", argv[i]); rc = 2; }
            } else if (!strcmp(argv[i], "--invert") && i + 1 < argc) {
                use = !strcmp(argv[i + 1], "aim") ? 0 : !strcmp(argv[i + 1], "steer") ? 1
                    : !strcmp(argv[i + 1], "fly") ? 2 : -1;
                if (use < 0) { fprintf(stderr, "save: use is aim, steer or fly\n"); rc = 2; }
                else { p.invert_mask ^= (uint8_t)(1u << use); changed = 1; }
            }
        }
        ms_prefs_clamp(&p);
        if (changed && rc == 0) {
            if (s.read_only) { fprintf(stderr, "save: %s\n", ms_save_err_str(MS_SAVE_E_RO)); rc = 4; }
            else {
                uint8_t enc[MS_PREFS_BYTES];
                ms_prefs_encode(&p, enc);
                const int wr = ms_save_prefs_write(&s, enc, sizeof enc);
                if (wr != 0) { fprintf(stderr, "save: %s\n", ms_save_err_str(wr)); rc = 4; }
                else if (spit(path, img, n) != 0) { fprintf(stderr, "save: cannot write %s\n", path); rc = 3; }
                else printf("%s: prefs updated\n", path);
            }
        }
        char line[128];
        printf("%s: %s%s\n", path, ms_prefs_str(&p, line, sizeof line),
               loaded ? "" : "  [defaults]");
    } else if (!strcmp(verb, "verify")) {
        const int live = ms_save_verify(&s, &fl);
        printf("%s: %s, %d live slot%s%s\n", path,
               live >= 0 ? "valid" : ms_save_err_str(live), live,
               live == 1 ? "" : "s", (fl & MS_SAVE_F_TORN) ? "  [torn copy seen]" : "");
        rc = live < 0 ? 4 : 0;
    } else if (!strcmp(verb, "read")) {
        const unsigned slot = (unsigned)strtoul(argv[4], NULL, 0);
        uint8_t body[65536]; size_t bl = 0; uint16_t fmt = 0;
        const int r = ms_save_read(&s, slot, NULL, 0, body, sizeof body, &bl, &fmt, &fl);
        if (r != 0) { fprintf(stderr, "save: %s\n", ms_save_err_str(r)); rc = 4; }
        else if (argc > 5 && argv[5][0] != '-') {
            if (spit(argv[5], body, bl) != 0) { fprintf(stderr, "save: cannot write %s\n", argv[5]); rc = 4; }
            else printf("%s: slot %u -> %s (%zu bytes, fmt %u)\n", path, slot, argv[5], bl, fmt);
        } else {
            fwrite(body, 1, bl, stdout);
            if (bl && body[bl - 1] != '\n') fputc('\n', stdout);
        }
    } else if (!strcmp(verb, "write")) {
        if (argc < 7) { free(img); return usage(); }
        const unsigned slot = (unsigned)strtoul(argv[4], NULL, 0);
        const char *name = argv[5];
        size_t bl = 0;
        uint8_t *body = slurp(argv[6], &bl);
        if (!body) { fprintf(stderr, "save: cannot read %s\n", argv[6]); free(img); return 3; }
        rc = ms_save_write(&s, slot, name, 1u, body, bl);
        if (rc == 0 && spit(path, img, n) != 0) { fprintf(stderr, "save: cannot write %s\n", path); rc = 3; }
        else if (rc == 0) printf("%s: slot %u <- %s (%zu bytes)\n", path, slot, argv[6], bl);
        else fprintf(stderr, "save: %s\n", ms_save_err_str(rc));
        free(body);
        rc = rc ? 4 : 0;
    } else if (!strcmp(verb, "erase")) {
        const unsigned slot = (unsigned)strtoul(argv[4], NULL, 0);
        rc = ms_save_erase(&s, slot);
        if (rc == 0 && spit(path, img, n) != 0) { fprintf(stderr, "save: cannot write %s\n", path); rc = 3; }
        else if (rc == 0) printf("%s: slot %u erased\n", path, slot);
        else fprintf(stderr, "save: %s\n", ms_save_err_str(rc));
        rc = rc ? 4 : 0;
    } else if (!strcmp(verb, "export")) {
        if (argc < 5) { free(img); return usage(); }
        uint8_t blob[65536]; size_t bl = 0;
        const int r = ms_save_bundle_export(&s, 0, blob, sizeof blob, &bl);
        if (r != 0) { fprintf(stderr, "save: %s\n", ms_save_err_str(r)); rc = 4; }
        else if (spit(argv[4], blob, bl) != 0) { fprintf(stderr, "save: cannot write %s\n", argv[4]); rc = 4; }
        else printf("%s -> %s (%zu bytes)\n", path, argv[4], bl);
    } else if (!strcmp(verb, "import")) {
        if (argc < 5) { free(img); return usage(); }
        size_t bl = 0;
        uint8_t *blob = slurp(argv[4], &bl);
        if (!blob) { fprintf(stderr, "save: cannot read %s\n", argv[4]); free(img); return 3; }
        const int r = ms_save_bundle_import(&s, blob, bl, &fl);
        if (r != 0) { fprintf(stderr, "save: %s\n", ms_save_err_str(r)); rc = 4; }
        else if (spit(path, img, n) != 0) { fprintf(stderr, "save: cannot write %s\n", path); rc = 4; }
        else printf("%s <- %s\n", path, argv[4]);
        free(blob);
    } else {
        free(img);
        return usage();
    }

    free(img);
    return rc;
}
