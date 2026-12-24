/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — tools/room_main.c: `mosaic room`, the headless room author.
 *
 * PLAT-069 asked for room authoring in Studio, and Studio is the one target
 * that needs SDL2 — which a headless sandbox does not have. The authoring
 * itself is text: a <=40x30 grid of collision cells with two markers ('P' the
 * player, 'E' an actor), and every operation is a grid edit followed by a
 * parse through ms_room_parse, the same parser the builder and the runtime
 * use. So the editor lives here, where a terminal, a script and an agent can
 * all drive it, and a GUI room tab (if one is ever wanted) is a shell over
 * these verbs rather than a second implementation.
 *
 *   mosaic room new    FILE [--w N] [--h N]      blank room, floor and walls
 *   mosaic room show   FILE                      print the grid
 *   mosaic room info   FILE                      size, spawn, actors, census
 *   mosaic room set    FILE X Y CHAR             paint one cell / marker
 *   mosaic room fill   FILE X Y W H CHAR         fill a rectangle of cells
 *   mosaic room check  FILE                      parse refusals, exit 1 on bad
 *   mosaic room render FILE OUT.ppm              collision view, 8 px a cell
 *
 * Coordinates are CELLS (0,0 top-left), not pixels. The file is rewritten
 * atomically (tmp + rename): an interrupted edit cannot truncate a room.
 */
#include "mosaic/ms_plat.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RW 40
#define RH 30

typedef struct {
    char g[RH][RW + 1];   /* rows padded to RW with '.' */
    int  w, h;            /* w = widest row authored; h = rows */
} room_txt_t;

static int usage(void)
{
    fprintf(stderr,
        "usage: mosaic room <verb> FILE [args]\n"
        "  new    FILE [--w N] [--h N]    blank room: walls, two-row floor, P\n"
        "  show   FILE                    print the grid as text\n"
        "  info   FILE                    size, spawn, actors, cell census\n"
        "  set    FILE X Y CHAR           paint one cell: . # - / \\ ^ P E\n"
        "  fill   FILE X Y W H CHAR       fill a rectangle: . # - / \\ ^\n"
        "  check  FILE                    parse and refuse what would not build\n"
        "  render FILE OUT.ppm            collision view, 8 px per cell\n"
        "Cell coordinates, 0,0 top-left. Limits: %dx%d cells (%dx%d px).\n",
        RW, RH, RW * 8, RH * 8);
    return 2;
}

static int is_cell_char(char c)
{
    return c == '.' || c == '#' || c == '-' || c == '/' || c == '\\' ||
           c == '^' || c == 'P' || c == 'E';
}

static int load(room_txt_t *t, const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) { fprintf(stderr, "room: cannot read %s\n", path); return -1; }
    memset(t, 0, sizeof *t);
    char line[1024];
    int w = 0, h = 0;
    while (fgets(line, sizeof line, f)) {
        size_t len = strlen(line);
        while (len && (line[len - 1] == '\n' || line[len - 1] == '\r'))
            line[--len] = 0;
        if (h >= RH) {
            fprintf(stderr, "room: %s has more than %d rows\n", path, RH);
            fclose(f); return -1;
        }
        if ((int)len > RW) {
            fprintf(stderr, "room: %s row %d is %zu cells (max %d)\n",
                    path, h, len, RW);
            fclose(f); return -1;
        }
        for (size_t i = 0; i < len; i++) {
            if (!is_cell_char(line[i])) {
                fprintf(stderr, "room: %s row %d col %zu: '%c' is not a cell "
                        "(. # - / \\ ^ P E)\n", path, h, i, line[i]);
                fclose(f); return -1;
            }
            t->g[h][i] = line[i];
        }
        for (size_t i = len; i < RW; i++) t->g[h][i] = '.';
        t->g[h][RW] = 0;
        if ((int)len > w) w = (int)len;
        h++;
    }
    fclose(f);
    if (!h || !w) { fprintf(stderr, "room: %s is empty\n", path); return -1; }
    t->w = w; t->h = h;
    return 0;
}

static int save(const room_txt_t *t, const char *path)
{
    char tmp[512];
    if (snprintf(tmp, sizeof tmp, "%s.tmp", path) >= (int)sizeof tmp) return -1;
    FILE *f = fopen(tmp, "w");
    if (!f) { fprintf(stderr, "room: cannot write %s\n", tmp); return -1; }
    for (int y = 0; y < t->h; y++) {
        int len = t->w;
        while (len > 1 && t->g[y][len - 1] == '.') len--;   /* trim trailing dots */
        fwrite(t->g[y], 1, (size_t)len, f);
        fputc('\n', f);
    }
    if (fclose(f) != 0) { remove(tmp); return -1; }
    if (remove(path) != 0) { /* a new file is fine */ }
    if (rename(tmp, path) != 0) { remove(tmp); return -1; }
    return 0;
}

/* the grid as ms_room_parse text */
static int as_text(const room_txt_t *t, char *buf, size_t cap)
{
    size_t n = 0;
    for (int y = 0; y < t->h; y++) {
        if (n + (size_t)t->w + 2 > cap) return -1;
        memcpy(buf + n, t->g[y], (size_t)t->w);
        n += (size_t)t->w;
        buf[n++] = '\n';
    }
    buf[n] = 0;
    return 0;
}

static int count_char(const room_txt_t *t, char c)
{
    int n = 0;
    for (int y = 0; y < t->h; y++)
        for (int x = 0; x < t->w; x++) n += t->g[y][x] == c;
    return n;
}

static int cmd_new(int argc, char **argv)
{
    if (argc < 3) return usage();
    const char *path = argv[2];
    int w = RW, h = RH;
    for (int i = 3; i < argc - 1; i++) {
        if (!strcmp(argv[i], "--w")) w = atoi(argv[i + 1]);
        if (!strcmp(argv[i], "--h")) h = atoi(argv[i + 1]);
    }
    if (w < 8 || w > RW || h < 8 || h > RH) {
        fprintf(stderr, "room new: %dx%d out of range (8..%d x 8..%d)\n",
                w, h, RW, RH);
        return 2;
    }
    room_txt_t t;
    memset(&t, 0, sizeof t);
    t.w = w; t.h = h;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) t.g[y][x] = '.';
        t.g[y][w] = 0;
    }
    for (int y = 0; y < h; y++) { t.g[y][0] = '#'; t.g[y][w - 1] = '#'; }
    for (int x = 0; x < w; x++) {
        t.g[h - 1][x] = '#'; t.g[h - 2][x] = '#';
    }
    t.g[h - 3][2] = 'P';
    if (save(&t, path) != 0) return 2;
    printf("wrote %s: %dx%d cells (%dx%d px), floor rows %d-%d, P at (2,%d)\n",
           path, w, h, w * 8, h * 8, h - 2, h - 1, h - 3);
    return 0;
}

static int cmd_show(int argc, char **argv)
{
    if (argc < 3) return usage();
    room_txt_t t;
    if (load(&t, argv[2]) != 0) return 2;
    for (int y = 0; y < t.h; y++) {
        fwrite(t.g[y], 1, (size_t)t.w, stdout);
        fputc('\n', stdout);
    }
    return 0;
}

static int cmd_info(int argc, char **argv)
{
    if (argc < 3) return usage();
    room_txt_t t;
    if (load(&t, argv[2]) != 0) return 2;
    char text[RH * (RW + 2) + 2];
    if (as_text(&t, text, sizeof text) != 0) return 2;
    ms_room_t rm;
    int sx = 0, sy = 0;
    const int rc = ms_room_parse(&rm, text, &sx, &sy);
    if (rc < 0) {
        printf("%s: %d x %d cells — ms_room_parse refuses it (rc %d: a room "
               "is at least 8x8 cells)\n", argv[2], t.w, t.h, rc);
        return 2;
    }
    int px = 0, py = 0, pe = 0;
    for (int y = 0; y < t.h; y++)
        for (int x = 0; x < t.w; x++) {
            px += t.g[y][x] == 'P';
            pe += t.g[y][x] == 'E';
        }
    int census[6] = {0};
    for (int y = 0; y < (int)rm.h; y++)
        for (int x = 0; x < (int)rm.w; x++)
            census[rm.cell[y * 40 + x] & 7 ? rm.cell[y * 40 + x] : 0]++;
    printf("%s: %d x %d cells (%d x %d px)\n", argv[2], rm.w, rm.h,
           rm.w * 8, rm.h * 8);
    if (px)
        printf("spawn:  P at pixel (%d, %d) — %d P marker%s\n", sx, sy, px,
               px == 1 ? "" : "s (only one: set P again moves it)");
    else
        printf("spawn:  no P marker — the player would start at (%d, %d)\n",
               sx, sy);
    printf("actors: %d read (of %d) from %d E marker%s, scan order\n",
           rm.n_spawn, MS_ROOM_MAX_ACTORS, pe, pe == 1 ? "" : "s");
    printf("cells:  empty %d  solid %d  oneway %d  slope_r %d  slope_l %d  "
           "hazard %d\n", census[MS_CELL_EMPTY], census[MS_CELL_SOLID],
           census[MS_CELL_ONEWAY], census[MS_CELL_SLOPE_R],
           census[MS_CELL_SLOPE_L], census[MS_CELL_HAZARD]);
    return 0;
}

static int cmd_set(int argc, char **argv)
{
    if (argc < 6) return usage();
    room_txt_t t;
    if (load(&t, argv[2]) != 0) return 2;
    const int x = atoi(argv[3]), y = atoi(argv[4]);
    const char c = argv[5][0];
    if (argv[5][1] || !is_cell_char(c)) {
        fprintf(stderr, "room set: '%s' is not a cell char (. # - / \\ ^ P E)\n",
                argv[5]);
        return 2;
    }
    if (x < 0 || y < 0 || x >= t.w || y >= t.h) {
        fprintf(stderr, "room set: (%d,%d) is outside %dx%d\n", x, y, t.w, t.h);
        return 2;
    }
    if (c == 'P')                    /* one spawn: moving it clears the old one */
        for (int yy = 0; yy < t.h; yy++)
            for (int xx = 0; xx < t.w; xx++)
                if (t.g[yy][xx] == 'P') t.g[yy][xx] = '.';
    if (c == 'E' && count_char(&t, 'E') >= MS_ROOM_MAX_ACTORS) {
        fprintf(stderr, "room set: %d actors is the table's limit\n",
                MS_ROOM_MAX_ACTORS);
        return 2;
    }
    t.g[y][x] = c;
    if (save(&t, argv[2]) != 0) return 2;
    printf("%s: (%d,%d) = %c\n", argv[2], x, y, c);
    return 0;
}

static int cmd_fill(int argc, char **argv)
{
    if (argc < 8) return usage();
    room_txt_t t;
    if (load(&t, argv[2]) != 0) return 2;
    const int x0 = atoi(argv[3]), y0 = atoi(argv[4]);
    const int w = atoi(argv[5]), h = atoi(argv[6]);
    const char c = argv[7][0];
    if (argv[7][1] || !is_cell_char(c) || c == 'P' || c == 'E') {
        fprintf(stderr, "room fill: '%s' — fill takes . # - / \\ ^ "
                "(P and E are single cells: use set)\n", argv[7]);
        return 2;
    }
    if (w < 1 || h < 1 || x0 < 0 || y0 < 0 || x0 + w > t.w || y0 + h > t.h) {
        fprintf(stderr, "room fill: %dx%d at (%d,%d) is outside %dx%d\n",
                w, h, x0, y0, t.w, t.h);
        return 2;
    }
    for (int y = y0; y < y0 + h; y++)
        for (int x = x0; x < x0 + w; x++) t.g[y][x] = c;
    if (save(&t, argv[2]) != 0) return 2;
    printf("%s: %dx%d at (%d,%d) = %c\n", argv[2], w, h, x0, y0, c);
    return 0;
}

static int cmd_check(int argc, char **argv)
{
    if (argc < 3) return usage();
    room_txt_t t;
    if (load(&t, argv[2]) != 0) return 2;
    char text[RH * (RW + 2) + 2];
    if (as_text(&t, text, sizeof text) != 0) return 2;
    ms_room_t rm;
    int sx = 0, sy = 0;
    const int rc = ms_room_parse(&rm, text, &sx, &sy);
    if (rc < 0) {
        fprintf(stderr, "%s: refused by ms_room_parse (rc %d): a room is "
                "8..40 by 8..30 cells\n", argv[2], rc);
        return 1;
    }
    const int pe = count_char(&t, 'E');
    int fail = 0;
    if (!rc) {
        fprintf(stderr, "%s: no P marker — nothing says where the player starts\n",
                argv[2]);
        fail = 1;
    }
    if (pe != rm.n_spawn) {
        fprintf(stderr, "%s: %d E markers but the table holds %d (limit %d)\n",
                argv[2], pe, rm.n_spawn, MS_ROOM_MAX_ACTORS);
        fail = 1;
    }
    if (ms_room_solid(&rm, sx, sy - 1)) {
        fprintf(stderr, "%s: the P spawn (%d,%d) is inside a solid cell\n",
                argv[2], sx, sy);
        fail = 1;
    }
    if (fail) return 1;
    printf("%s: ok — %dx%d cells, spawn (%d,%d), %d actor%s\n", argv[2],
           rm.w, rm.h, sx, sy, rm.n_spawn, rm.n_spawn == 1 ? "" : "s");
    return 0;
}

/* collision view: colour per cell kind, P and E drawn as blocks */
static int cmd_render(int argc, char **argv)
{
    if (argc < 4) return usage();
    room_txt_t t;
    if (load(&t, argv[2]) != 0) return 2;
    if (t.w < 8 || t.h < 8) {
        fprintf(stderr, "room render: %dx%d is under the 8x8 minimum\n", t.w, t.h);
        return 2;
    }
    enum { VW = 320, VH = 240 };
    static unsigned char img[VH][VW][3];
    for (int y = 0; y < VH; y++)
        for (int x = 0; x < VW; x++) {
            unsigned char *p = img[y][x];
            p[0] = 18; p[1] = 18; p[2] = 26;
            if (x < t.w * 8 && y < t.h * 8 && ((x & 7) == 0 || (y & 7) == 0)) {
                p[0] = 30; p[1] = 30; p[2] = 44;
            }
        }
    for (int cy = 0; cy < t.h; cy++)
        for (int cx = 0; cx < t.w; cx++) {
            const char c = t.g[cy][cx];
            const int x0 = cx * 8, y0 = cy * 8;
            for (int ly = 0; ly < 8; ly++)
                for (int lx = 0; lx < 8; lx++) {
                    unsigned char *p = img[y0 + ly][x0 + lx];
                    const int px = x0 + lx, py = y0 + ly;
                    if (px >= VW || py >= VH) continue;
                    switch (c) {
                    case '#': p[0] = 118; p[1] = 122; p[2] = 138; break;
                    case '-': if (ly < 2) { p[0] = 178; p[1] = 128; p[2] = 64; } break;
                    case '/': if (ly >= 8 - lx) { p[0] = 178; p[1] = 128; p[2] = 64; } break;
                    case '\\': if (ly >= lx) { p[0] = 178; p[1] = 128; p[2] = 64; } break;
                    case '^': p[0] = (unsigned char)(150 + ((lx + ly) & 1) * 60);
                              p[1] = 36; p[2] = 40; break;
                    case 'P': if (lx >= 1 && lx <= 6) { p[0] = 56; p[1] = 208; p[2] = 120; } break;
                    case 'E': if (lx >= 1 && lx <= 6 && ly >= 1 && ly <= 6) {
                                  p[0] = 214; p[1] = 72; p[2] = 214; } break;
                    default: break;
                    }
                }
        }
    FILE *f = fopen(argv[3], "wb");
    if (!f) { fprintf(stderr, "room render: cannot write %s\n", argv[3]); return 2; }
    fprintf(f, "P6\n%d %d\n255\n", VW, VH);
    for (int y = 0; y < VH; y++) fwrite(img[y], 1, VW * 3, f);
    fclose(f);
    printf("wrote %s (%dx%d): solid grey, one-way amber, slopes diagonal, hazard "
           "red, P green, E magenta\n", argv[3], VW, VH);
    return 0;
}

int mosaic_room_main(int argc, char **argv)
{
    /* argv[1] is "room" when dispatched from `mosaic`; tolerate being called
     * with the verb first (`mosaic-room show ...`) too. */
    int i = 1;
    if (i < argc && !strcmp(argv[i], "room")) i++;
    if (i >= argc) return usage();
    const char *verb = argv[i];
    /* shift so every cmd_* sees [0]=mosaic [1]=room [2]=FILE ...: the verb is
     * dropped wherever it sat (argv[2] after "room", argv[1] otherwise). */
    static char *shifted[64];
    int n = 0;
    shifted[n++] = argv[0];
    shifted[n++] = (char *)"room";
    for (int k = i + 1; k < argc && n < 63; k++) shifted[n++] = argv[k];
    if (!strcmp(verb, "new")) return cmd_new(n, shifted);
    if (!strcmp(verb, "show")) return cmd_show(n, shifted);
    if (!strcmp(verb, "info")) return cmd_info(n, shifted);
    if (!strcmp(verb, "set")) return cmd_set(n, shifted);
    if (!strcmp(verb, "fill")) return cmd_fill(n, shifted);
    if (!strcmp(verb, "check")) return cmd_check(n, shifted);
    if (!strcmp(verb, "render")) return cmd_render(n, shifted);
    if (!strcmp(verb, "--help") || !strcmp(verb, "-h") || !strcmp(verb, "help"))
        return usage();
    fprintf(stderr, "room: unknown verb '%s'\n", verb);
    return usage();
}
