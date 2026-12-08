/* SPDX-License-Identifier: Apache-2.0 */
/* mosaic-flash — enumerate boards, identify them honestly, write a .mrom and
 * prove the bytes landed. No serial library, no scripting runtime. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "ms_boards.h"
#include "ms_build.h"
#include "ms_esp.h"
#include "ms_flashjob.h"
#include "ms_mrom.h"
#include "ms_port.h"
#include "ms_proto.h"
#include "ms_serial.h"

#define VERSION "0.2.0"

static void usage(void)
{
    printf(
        "mosaic-flash " VERSION " — build/flash tool for Mosaic consoles\n"
        "\n"
        "  mosaic-flash ports [--probe]        list serial ports and what they look like\n"
        "  mosaic-flash probe --port P         ask one port what it is\n"
        "  mosaic-flash info  --port P         read the running firmware's identity\n"
        "  mosaic-flash flash FILE.mrom --port P [--baud N] [--no-reset] [--yes]\n"
        "  mosaic-flash verify FILE.mrom --port P\n"
        "  mosaic-flash erase --port P --size 0x1000000 --yes\n"
        "  mosaic-flash reset --port P\n"
        "  mosaic-flash pack OUT.mrom --chip p4 --node 1 --rom-id 0xdb974429\\n"
        "                    --seg 0x0:bootloader.bin --seg 0x8000:app.bin\n"
        "  mosaic-flash inspect FILE.mrom      what a .mrom would write, and where\n"
        "  mosaic-flash build -o OUT.mrom --chip esp32p4 --modules core.vm,display.ppu16\n"
        "                    [--node N] [--root DIR] [--provision]\n"
        "  mosaic-flash boards add --name kitchen --chip esp32s3 --modules core.vm \\\n"
        "                    [--node N] [--port /dev/ttyACM0]\n"
        "  mosaic-flash boards ls | show NAME | rm NAME\n"
        "  mosaic-flash go --board NAME [--provision]   build if needed, then flash\n"
        "\n"
        "The port list is a list, not a guess: a generic USB-serial bridge says so.\n"
        "Flash writes each segment, then asks the chip to hash it back and compares.\n");
}

static int hexnum(const char *s, uint32_t *out)
{
    char *end = NULL;
    unsigned long v = strtoul(s, &end, 0);
    if (!end || *end) return -1;
    *out = (uint32_t)v;
    return 0;
}

static double now_s(void)
{
    return (double)clock() / (double)CLOCKS_PER_SEC;
}

/* ---- handshake ---------------------------------------------------------- */

typedef struct {
    char chip[32];
    int node;
    char rom[16];
    char slot[8];
    char app[24];
} ms_ident_t;

/* Mosaic firmware answers  "MS1 chip=esp32-p4 node=1 rom=db974429 slot=a app=0.2.0". */
static int parse_ident(const char *line, ms_ident_t *id)
{
    const char *p;
    memset(id, 0, sizeof *id);
    if (strncmp(line, "MS1", 3) != 0) return -1;
    p = line + 3;
    while (*p) {
        while (*p == ' ') p++;
        const char *eq = strchr(p, '=');
        const char *sp = strchr(p, ' ');
        size_t klen;
        size_t vlen;
        if (!eq || (sp && sp < eq)) break;
        klen = (size_t)(eq - p);
        vlen = sp ? (size_t)(sp - (eq + 1)) : strlen(eq + 1);
        if (klen == 4 && !strncmp(p, "chip", 4)) snprintf(id->chip, sizeof id->chip, "%.*s", (int)vlen, eq + 1);
        else if (klen == 4 && !strncmp(p, "node", 4)) id->node = atoi(eq + 1);
        else if (klen == 3 && !strncmp(p, "rom", 3)) snprintf(id->rom, sizeof id->rom, "%.*s", (int)vlen, eq + 1);
        else if (klen == 4 && !strncmp(p, "slot", 4)) snprintf(id->slot, sizeof id->slot, "%.*s", (int)vlen, eq + 1);
        else if (klen == 3 && !strncmp(p, "app", 3)) snprintf(id->app, sizeof id->app, "%.*s", (int)vlen, eq + 1);
        if (!sp) break;
        p = sp;
    }
    return id->chip[0] ? 0 : -1;
}

static int probe_port(const char *path, ms_ident_t *id, uint32_t *magic)
{
    ms_serial_t ser;
    char line[256];
    int n = 0;

    if (ms_ser_open(&ser, path, 115200) != 0) return -1;
    ms_ser_flush(&ser);
    if (ms_ser_write(&ser, "MS?\r\n", 5) != 5) { ms_ser_close(&ser); return -1; }
    for (int i = 0; i < 12 && n < (int)sizeof line - 1; i++) {
        int got = ms_ser_read(&ser, line + n, (int)sizeof line - 1 - n, 120);
        if (got > 0) {
            n += got;
            line[n] = 0;
            if (strchr(line, '\n')) break;
        }
    }
    line[n] = 0;
    if (n && parse_ident(line, id) == 0) {
        ms_ser_close(&ser);
        return 1;
    }
    /* No Mosaic firmware: try the ROM loader, which every blank board has. */
    {
        ms_esp_t esp;
        if (ms_esp_connect(&esp, &ser, 115200, 1) == 0 && magic) {
            if (ms_esp_read_reg(&esp, 0x40001000u, magic) != 0) *magic = 0;
            ms_ser_close(&ser);
            return 2;
        }
    }
    ms_ser_close(&ser);
    return n ? 3 : 0; /* 3: something answered, but not in a language we know */
}

static int cmd_ports(int argc, char **argv)
{
    ms_port_t ports[MS_PORT_MAX];
    int probe = 0;
    int n;

    for (int i = 0; i < argc; i++) if (!strcmp(argv[i], "--probe")) probe = 1;
    n = ms_ports_list(ports, MS_PORT_MAX);
    if (n < 0) {
        fprintf(stderr, "could not enumerate serial ports\n");
        return 2;
    }
    if (!n) {
        printf("no USB serial ports found\n");
        return 0;
    }
    printf("%-16s %-6s %-8s %-22s %s\n", "PORT", "CONF", "VID:PID", "DESCRIPTION", "SERIAL");
    for (int i = 0; i < n; i++) {
        ms_ident_t id;
        uint32_t magic = 0;
        int conf = ms_port_confidence(&ports[i]);
        char confbuf[16];
        snprintf(confbuf, sizeof confbuf, "%s", ms_conf_name(conf));
        if (probe) {
            int r = probe_port(ports[i].path, &id, &magic);
            if (r == 1) snprintf(confbuf, sizeof confbuf, "mosaic");
            else if (r == 2) snprintf(confbuf, sizeof confbuf, "rom-loader");
            else if (r == 3) snprintf(confbuf, sizeof confbuf, "foreign");
        }
        printf("%-16s %-6s %04x:%04x %-22s %s\n", ports[i].path, confbuf, ports[i].vid,
               ports[i].pid, ports[i].desc[0] ? ports[i].desc : ms_vid_name(ports[i].vid),
               ports[i].serial);
        if (probe && confbuf[0] == 'm') {
            printf("%-16s   chip %s  node %d  rom %s  slot %s  app %s\n", "", id.chip,
                   id.node, id.rom, id.slot, id.app);
        }
    }
    return 0;
}

static int cmd_probe(const char *path, int verbose)
{
    ms_ident_t id;
    uint32_t magic = 0;
    int r = probe_port(path, &id, &magic);
    if (r == 1) {
        printf("%s: mosaic firmware\n", path);
        if (verbose)
            printf("  chip %s  node %d  rom %s  slot %s  app %s\n", id.chip, id.node,
                   id.rom, id.slot, id.app);
        return 0;
    }
    if (r == 2) {
        printf("%s: blank or foreign — ROM loader answers (magic %08x)\n", path,
               (unsigned)magic);
        printf("  safe to flash, but nothing here identifies the board\n");
        return 0;
    }
    if (r == 3) {
        printf("%s: something answered, but not Mosaic firmware or the ROM loader\n", path);
        return 0;
    }
    printf("%s: no response\n", path);
    return 0;
}

/* ---- progress ----------------------------------------------------------- */

typedef struct {
    double t0;
    int last_pct;
    int quiet;
} progress_t;

static void show_progress(void *ctx, uint32_t done, uint32_t total)
{
    progress_t *p = (progress_t *)ctx;
    double dt = now_s() - p->t0;
    int pct = total ? (int)((uint64_t)done * 100 / total) : 100;
    double kbs = dt > 0.01 ? (double)done / 1024.0 / dt : 0.0;
    if (p->quiet) return;
    if (pct == p->last_pct && pct != 100) return;
    p->last_pct = pct;
    printf("\r  %3d%%  %5.0f KB/s  %6u / %u B      ", pct, kbs, done, total);
    fflush(stdout);
    if (pct == 100) printf("\n");
}

/* ---- file --------------------------------------------------------------- */

static uint8_t *read_file(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    long n;
    uint8_t *buf;
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    n = ftell(f);
    if (n <= 0 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); return NULL; }
    buf = (uint8_t *)malloc((size_t)n);
    if (!buf) { fclose(f); return NULL; }
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) { free(buf); fclose(f); return NULL; }
    fclose(f);
    *len = (size_t)n;
    return buf;
}

static int confirm(const char *what)
{
    char line[16];
    printf("%s [y/N] ", what);
    fflush(stdout);
    if (!fgets(line, sizeof line, stdin)) return 0;
    return line[0] == 'y' || line[0] == 'Y';
}

static int open_session(const char *port, int baud, int reset, ms_serial_t *ser,
                        ms_esp_t *esp)
{
    if (ms_ser_open(ser, port, 115200) != 0) {
        fprintf(stderr, "%s: cannot open (%s)\n", port, ms_esp_strerror(-1));
        return -1;
    }
    if (ms_esp_connect(esp, ser, 115200, reset) != 0) {
        fprintf(stderr, "%s: %s\n", port, ms_esp_strerror(-10));
        ms_ser_close(ser);
        return -1;
    }
    if (baud > 115200) {
        if (ms_esp_change_baud(esp, baud) != 0) {
            fprintf(stderr, "  baud %d refused; staying at 115200\n", baud);
            ms_ser_set_baud(ser, 115200);
            esp->baud = 115200;
        }
    }
    return 0;
}

static int cmd_flash(const char *file, const char *port, int baud, int reset, int assume_yes)
{
    size_t len = 0;
    uint8_t *buf = read_file(file, &len);
    ms_mrom_t m;
    ms_serial_t ser;
    ms_esp_t esp;
    progress_t prog = {0, -1, 0};
    char err[256] = "";
    int rc;

    if (!buf) { fprintf(stderr, "%s: cannot read\n", file); return 2; }
    rc = ms_mrom_parse(buf, len, &m);
    if (rc != 0) {
        fprintf(stderr, "%s: not a valid .mrom (code %d)\n", file, rc);
        free(buf);
        return 2;
    }
    printf("rom %08x  chip %s  node %d  %u segment(s), span 0x%llx\n",
           (unsigned)m.rom_id, m.chip, m.node, m.count,
           (unsigned long long)ms_mrom_span(&m));
    for (uint16_t i = 0; i < m.count; i++)
        printf("  %-12s 0x%05x  %7u B  crc %08x\n", m.seg[i].name, m.seg[i].offset,
               m.seg[i].size, (unsigned)m.seg[i].crc);

    if (!assume_yes && !confirm("write this to the chip?")) { free(buf); return 0; }

    if (open_session(port, baud, reset, &ser, &esp) != 0) { free(buf); return 2; }

    prog.t0 = now_s();
    rc = ms_job_flash(&esp, &m, show_progress, &prog, err, sizeof err);
    if (rc != 0) {
        fprintf(stderr, "\nflash failed: %s\n", err);
        ms_ser_close(&ser);
        free(buf);
        return rc == -3 ? 3 : 2;
    }
    printf("verified: the chip hashes what the file contains\n");
    ms_esp_reset(&esp);
    ms_ser_close(&ser);
    free(buf);
    return 0;
}

static int cmd_verify(const char *file, const char *port)
{
    size_t len = 0;
    uint8_t *buf = read_file(file, &len);
    ms_mrom_t m;
    ms_serial_t ser;
    ms_esp_t esp;
    char err[256] = "";
    int rc;

    if (!buf) { fprintf(stderr, "%s: cannot read\n", file); return 2; }
    if (ms_mrom_parse(buf, len, &m) != 0) {
        fprintf(stderr, "%s: not a valid .mrom\n", file);
        free(buf);
        return 2;
    }
    if (open_session(port, 115200, 1, &ser, &esp) != 0) { free(buf); return 2; }
    rc = ms_job_verify(&esp, &m, err, sizeof err);
    if (rc != 0) fprintf(stderr, "verify failed: %s\n", err);
    else printf("all %u segment(s) match\n", m.count);
    ms_ser_close(&ser);
    free(buf);
    return rc ? 3 : 0;
}

/* ---- packing ------------------------------------------------------------ */

static const char *base_name(const char *p)
{
    const char *s = strrchr(p, '/');
    if (!s) s = strrchr(p, '\\');
    return s ? s + 1 : p;
}

static int cmd_inspect(const char *file)
{
    size_t len = 0;
    uint8_t *buf = read_file(file, &len);
    ms_mrom_t m;

    if (!buf) { fprintf(stderr, "%s: cannot read\n", file); return 2; }
    if (ms_mrom_parse(buf, len, &m) != 0) {
        fprintf(stderr, "%s: not a valid .mrom\n", file);
        free(buf);
        return 2;
    }
    printf("rom %08x  chip %s  node %d  %u segment(s), span 0x%llx\n",
           (unsigned)m.rom_id, m.chip, m.node, m.count,
           (unsigned long long)ms_mrom_span(&m));
    for (uint16_t i = 0; i < m.count; i++)
        printf("  %-20s 0x%05x  %7u B  crc %08x\n", m.seg[i].name, m.seg[i].offset,
               m.seg[i].size, (unsigned)m.seg[i].crc);
    free(buf);
    return 0;
}

static int cmd_pack(const char *out, const char *chip, int node, uint32_t rom_id,
                    const char *const *segs, int nsegs)
{
    uint32_t off[MS_MROM_MAX_SEG];
    uint32_t len[MS_MROM_MAX_SEG];
    uint8_t *data[MS_MROM_MAX_SEG];
    char name[MS_MROM_MAX_SEG][MS_MROM_NAME];
    size_t hlen = 48, total, at;
    uint8_t *img;
    FILE *f;

    if (nsegs <= 0 || nsegs > MS_MROM_MAX_SEG) return 1;
    memset(data, 0, sizeof data);
    for (int i = 0; i < nsegs; i++) {
        const char *colon = strchr(segs[i], ':');
        char offbuf[32];
        size_t n;
        if (!colon || (size_t)(colon - segs[i]) >= sizeof offbuf) {
            fprintf(stderr, "bad --seg '%s' (want OFFSET:FILE)\n", segs[i]);
            return 1;
        }
        memcpy(offbuf, segs[i], (size_t)(colon - segs[i]));
        offbuf[colon - segs[i]] = 0;
        if (hexnum(offbuf, &off[i]) != 0) {
            fprintf(stderr, "bad offset in '%s'\n", segs[i]);
            return 1;
        }
        data[i] = read_file(colon + 1, &n);
        if (!data[i]) { fprintf(stderr, "%s: cannot read\n", colon + 1); return 2; }
        len[i] = (uint32_t)n;
        snprintf(name[i], MS_MROM_NAME, "%s", base_name(colon + 1));
        if (off[i] % 16) {
            fprintf(stderr, "%s: offset 0x%x is not 16-byte aligned\n", name[i], off[i]);
            return 2;
        }
        for (int k = 0; k < i; k++) {
            uint64_t a0 = off[i], a1 = a0 + len[i];
            uint64_t b0 = off[k], b1 = b0 + len[k];
            if (a0 < b1 && b0 < a1) {
                fprintf(stderr, "%s overlaps %s\n", name[i], name[k]);
                return 2;
            }
        }
    }

    total = hlen + (size_t)nsegs * 40;
    for (int i = 0; i < nsegs; i++) total += (len[i] + 15u) & ~15u;
    img = (uint8_t *)calloc(1, total);
    if (!img) return 2;

    memcpy(img, MS_MROM_MAGIC, 6);
    img[8] = 1;
    img[10] = (uint8_t)(hlen & 0xFF);
    img[11] = (uint8_t)(hlen >> 8);
    snprintf((char *)img + 12, 15, "%s", chip);
    img[28] = (uint8_t)node;
    img[32] = (uint8_t)(rom_id & 0xFF);
    img[33] = (uint8_t)((rom_id >> 8) & 0xFF);
    img[34] = (uint8_t)((rom_id >> 16) & 0xFF);
    img[35] = (uint8_t)((rom_id >> 24) & 0xFF);
    img[40] = (uint8_t)(nsegs & 0xFF);
    img[41] = (uint8_t)((nsegs >> 8) & 0xFF);

    at = hlen + (size_t)nsegs * 40;
    for (int i = 0; i < nsegs; i++) {
        uint8_t *s = img + hlen + (size_t)i * 40;
        uint32_t crc = ms_crc32(data[i], len[i]);
        s[0] = (uint8_t)(off[i] & 0xFF); s[1] = (uint8_t)((off[i] >> 8) & 0xFF);
        s[2] = (uint8_t)((off[i] >> 16) & 0xFF); s[3] = (uint8_t)((off[i] >> 24) & 0xFF);
        s[4] = (uint8_t)(len[i] & 0xFF); s[5] = (uint8_t)((len[i] >> 8) & 0xFF);
        s[6] = (uint8_t)((len[i] >> 16) & 0xFF); s[7] = (uint8_t)((len[i] >> 24) & 0xFF);
        s[8] = (uint8_t)(crc & 0xFF); s[9] = (uint8_t)((crc >> 8) & 0xFF);
        s[10] = (uint8_t)((crc >> 16) & 0xFF); s[11] = (uint8_t)((crc >> 24) & 0xFF);
        s[12] = (uint8_t)(at & 0xFF); s[13] = (uint8_t)((at >> 8) & 0xFF);
        s[14] = (uint8_t)((at >> 16) & 0xFF); s[15] = (uint8_t)((at >> 24) & 0xFF);
        memcpy(s + 16, name[i], MS_MROM_NAME - 1);
        memcpy(img + at, data[i], len[i]);
        at += (len[i] + 15u) & ~15u;
        free(data[i]);
    }

    f = fopen(out, "wb");
    if (!f) { fprintf(stderr, "%s: cannot write\n", out); free(img); return 2; }
    if (fwrite(img, 1, total, f) != total) { fclose(f); free(img); return 2; }
    fclose(f);
    printf("wrote %s: %d segment(s), %zu bytes, rom %08x\n", out, nsegs, total,
           (unsigned)rom_id);
    free(img);
    return 0;
}


/* ---- build / boards ----------------------------------------------------- */

static void board_line(const ms_board_t *b, void *ctx)
{
    (void)ctx;
    printf("%-16s %-9s node %-2d  %-28s %s%s%s\n", b->name, b->chip, b->node,
           b->modules[0] ? b->modules : "(kernel only)",
           b->port[0] ? b->port : "-",
           b->image[0] ? "  last " : "", b->image);
}

static const char *arg_of(int argc, char **argv, const char *k)
{
    for (int i = 2; i + 1 < argc; i++) if (!strcmp(argv[i], k)) return argv[i + 1];
    return NULL;
}

static int has_flag(int argc, char **argv, const char *k)
{
    for (int i = 2; i < argc; i++) if (!strcmp(argv[i], k)) return 1;
    return 0;
}

static int cmd_build(int argc, char **argv)
{
    ms_build_req_t rq;
    char err[512];
    const char *out = arg_of(argc, argv, "-o") ? arg_of(argc, argv, "-o") : arg_of(argc, argv, "--out");
    memset(&rq, 0, sizeof rq);
    rq.chip = arg_of(argc, argv, "--chip");
    rq.modules = arg_of(argc, argv, "--modules");
    rq.out = out;
    rq.root = arg_of(argc, argv, "--root");
    rq.provision = has_flag(argc, argv, "--provision");
    rq.verbose = has_flag(argc, argv, "--verbose");
    rq.node = arg_of(argc, argv, "--node") ? atoi(arg_of(argc, argv, "--node")) : 0;
    if (!rq.chip) {
        fprintf(stderr, "build needs --chip (e.g. --chip esp32s3)\n");
        return 1;
    }
    if (!rq.out) {
        /* No -o: name it after the composition, so the acceptance command works bare. */
        static char auto_out[300];
        uint32_t id = ms_build_rom_id(rq.chip, rq.modules);
        snprintf(auto_out, sizeof auto_out, "%s-%08x.mrom", rq.chip, id);
        rq.out = auto_out;
    }
    if (ms_build_run(&rq, err, sizeof err) != 0) {
        fprintf(stderr, "mosaic-flash: %s\n", err);
        return 1;
    }
    return 0;
}

static int cmd_boards(int argc, char **argv)
{
    const char *sub = argc > 2 ? argv[2] : "ls";
    char err[256];
    if (!strcmp(sub, "add")) {
        ms_board_t b;
        const char *name = arg_of(argc, argv, "--name");
        const char *chip = arg_of(argc, argv, "--chip");
        const char *mods = arg_of(argc, argv, "--modules");
        const char *port = arg_of(argc, argv, "--port");
        const char *node = arg_of(argc, argv, "--node");
        if (!name || !chip) { fprintf(stderr, "boards add needs --name and --chip\n"); return 1; }
        memset(&b, 0, sizeof b);
        snprintf(b.name, sizeof b.name, "%s", name);
        snprintf(b.chip, sizeof b.chip, "%s", chip);
        snprintf(b.modules, sizeof b.modules, "%s", mods ? mods : "");
        snprintf(b.port, sizeof b.port, "%s", port ? port : "");
        b.node = node ? atoi(node) : 0;
        if (ms_boards_add(&b, err, sizeof err) != 0) { fprintf(stderr, "%s\n", err); return 1; }
        printf("board %s: %s [%s]%s%s\n", b.name, b.chip, b.modules, b.port[0] ? " on " : "", b.port);
        return 0;
    }
    if (!strcmp(sub, "ls")) {
        int n = ms_boards_each(board_line, NULL);
        if (!n) printf("no boards registered.  boards add --name X --chip esp32p4 --modules core.vm\n");
        return 0;
    }
    if (!strcmp(sub, "show")) {
        ms_board_t b;
        if (argc < 4 || ms_boards_find(argv[3], &b) != 0) { fprintf(stderr, "no such board\n"); return 1; }
        board_line(&b, NULL);
        return 0;
    }
    if (!strcmp(sub, "rm")) {
        if (argc < 4) { fprintf(stderr, "boards rm NAME\n"); return 1; }
        if (ms_boards_remove(argv[3], err, sizeof err) != 0) { fprintf(stderr, "%s\n", err); return 1; }
        printf("removed %s\n", argv[3]);
        return 0;
    }
    fprintf(stderr, "boards: add | ls | show | rm\n");
    return 1;
}

static int cmd_go(int argc, char **argv)
{
    const char *name = arg_of(argc, argv, "--board");
    ms_board_t b;
    ms_build_req_t rq;
    char err[512];
    char home[256], images[300], out[600];
    char rom[16];

    if (!name || ms_boards_find(name, &b) != 0) {
        fprintf(stderr, "go needs --board NAME that is in the registry\n");
        return 1;
    }
    if (!b.port[0]) {
        fprintf(stderr, "board %s has no port recorded; boards add again with --port\n", b.name);
        return 1;
    }
    snprintf(home, sizeof home, "%s", getenv("HOME") ? getenv("HOME") : ".");
    snprintf(images, sizeof images, "%s/.mosaic/images", home);
    snprintf(rom, sizeof rom, "%08x", ms_build_rom_id(b.chip, b.modules));
    snprintf(out, sizeof out, "%s/%s-%s.mrom", images, b.name, rom);

    memset(&rq, 0, sizeof rq);
    rq.chip = b.chip;
    rq.modules = b.modules;
    rq.out = out;
    rq.node = b.node;
    rq.provision = has_flag(argc, argv, "--provision");
    if (ms_build_run(&rq, err, sizeof err) != 0) {
        fprintf(stderr, "mosaic-flash: %s\n", err);
        return 1;
    }
    ms_boards_set_image(b.name, rom, NULL);
    return cmd_flash(out, b.port, 460800, 1, 1);
}

int main(int argc, char **argv)
{
    const char *cmd;
    const char *port = NULL;
    const char *file = NULL;
    const char *chip = "esp32";
    const char *segs[MS_MROM_MAX_SEG];
    int nsegs = 0;
    int node = 1;
    uint32_t rom_id = 0;
    uint32_t size = 0;
    int baud = 460800;
    int reset = 1;
    int yes = 0;

    if (argc < 2) { usage(); return 1; }
    cmd = argv[1];

    for (int i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "--port") && i + 1 < argc) port = argv[++i];
        else if (!strcmp(argv[i], "--baud") && i + 1 < argc) baud = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--size") && i + 1 < argc) {
            if (hexnum(argv[++i], &size) != 0) { fprintf(stderr, "bad --size\n"); return 1; }
        } else if (!strcmp(argv[i], "--no-reset")) reset = 0;
        else if (!strcmp(argv[i], "--chip") && i + 1 < argc) chip = argv[++i];
        else if (!strcmp(argv[i], "--node") && i + 1 < argc) node = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--rom-id") && i + 1 < argc) {
            if (hexnum(argv[++i], &rom_id) != 0) { fprintf(stderr, "bad --rom-id\n"); return 1; }
        } else if (!strcmp(argv[i], "--seg") && i + 1 < argc) {
            if (nsegs >= MS_MROM_MAX_SEG) { fprintf(stderr, "too many --seg\n"); return 1; }
            segs[nsegs++] = argv[++i];
        }
        else if (!strcmp(argv[i], "--yes") || !strcmp(argv[i], "-y")) yes = 1;
        else if (argv[i][0] != '-') file = argv[i];
    }

    if (!strcmp(cmd, "ports")) return cmd_ports(argc - 2, argv + 2);
    if (!strcmp(cmd, "help") || !strcmp(cmd, "--help") || !strcmp(cmd, "-h")) { usage(); return 0; }
    if (!strcmp(cmd, "version") || !strcmp(cmd, "--version")) { printf("%s\n", VERSION); return 0; }

    if (!strcmp(cmd, "probe") || !strcmp(cmd, "info")) {
        if (!port) { fprintf(stderr, "--port is required\n"); return 1; }
        return cmd_probe(port, !strcmp(cmd, "info"));
    }
    if (!strcmp(cmd, "flash")) {
        if (!port || !file) { fprintf(stderr, "flash needs FILE.mrom and --port\n"); return 1; }
        return cmd_flash(file, port, baud, reset, yes);
    }
    if (!strcmp(cmd, "verify")) {
        if (!port || !file) { fprintf(stderr, "verify needs FILE.mrom and --port\n"); return 1; }
        return cmd_verify(file, port);
    }
    if (!strcmp(cmd, "erase")) {
        ms_serial_t ser;
        ms_esp_t esp;
        if (!port) { fprintf(stderr, "--port is required\n"); return 1; }
        if (!size) size = 0x1000000u;
        if (!yes && !confirm("erase the whole flash?")) return 0;
        if (open_session(port, 115200, reset, &ser, &esp) != 0) return 2;
        if (ms_esp_erase(&esp, 0, size) != 0) {
            fprintf(stderr, "erase failed: %s\n", ms_esp_strerror(-40));
            ms_ser_close(&ser);
            return 2;
        }
        printf("erased %u bytes\n", (unsigned)size);
        ms_ser_close(&ser);
        return 0;
    }
    if (!strcmp(cmd, "reset")) {
        ms_serial_t ser;
        ms_esp_t esp;
        if (!port) { fprintf(stderr, "--port is required\n"); return 1; }
        if (open_session(port, 115200, reset, &ser, &esp) != 0) return 2;
        ms_esp_reset(&esp);
        printf("reset\n");
        ms_ser_close(&ser);
        return 0;
    }

    if (!strcmp(cmd, "pack")) {
        if (!file || !nsegs) {
            fprintf(stderr, "pack needs OUT.mrom and --seg OFFSET:FILE\n");
            return 1;
        }
        return cmd_pack(file, chip, node, rom_id, segs, nsegs);
    }
    if (!strcmp(cmd, "build")) return cmd_build(argc, argv);
    if (!strcmp(cmd, "boards")) return cmd_boards(argc, argv);
    if (!strcmp(cmd, "go")) return cmd_go(argc, argv);
    if (!strcmp(cmd, "inspect")) {
        if (!file) { fprintf(stderr, "inspect needs FILE.mrom\n"); return 1; }
        return cmd_inspect(file);
    }

    fprintf(stderr, "unknown command '%s'\n\n", cmd);
    usage();
    return 1;
}
