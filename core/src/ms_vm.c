/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_vm.c: the bytecode VM. Deterministic, no heap, fixed stack. */
#include "mosaic/ms_vm.h"
#include "mosaic/ms_game.h"
#include <string.h>
#include <stdio.h>

int ms_program_parse(ms_program_t *p, const void *data, size_t bytes)
{
    const uint8_t *d = (const uint8_t *)data;
    if (!p || !d || bytes < 32 || ms_rd32(d) != MS_PROG_MAGIC) return -1;
    memset(p, 0, sizeof(*p));
    p->magic = ms_rd32(d);
    p->version = ms_rd32(d + 4);
    p->code_size = ms_rd32(d + 8);
    p->entities_off = ms_rd32(d + 12);
    p->entity_count = ms_rd16(d + 16);
    p->boot_pc = ms_rd16(d + 18);
    p->frame_pc = ms_rd16(d + 20);
    p->code = d + 32;
    if (p->code_size == 0 || p->code_size > MS_PROGRAM_MAX) return -2;
    if (32u + p->code_size > bytes) return -2;
    if (p->entity_count > MS_MAX_ENTITIES) return -3;
    if (p->entities_off < 32u + p->code_size ||
        p->entities_off + (size_t)p->entity_count * 32u > bytes) return -3;
    p->defs = (const ms_entity_def_t *)(d + p->entities_off);
    return 0;
}

static void set_err(ms_vm_t *vm, const char *msg)
{
    vm->error = 1;
    snprintf(vm->errmsg, sizeof(vm->errmsg), "%s", msg);
}

static int run(ms_vm_t *vm, ms_vm_entity_t *en, int budget)
{
    const ms_program_t *pr = vm->prog;
    const uint8_t *code = pr->code;
    uint32_t size = pr->code_size;
    while (budget-- > 0) {
        vm->ins++;
        if (en->pc + 4u > size) { set_err(vm, "pc out of range"); return -1; }
        if (code[en->pc] == MSOP_LDI32 && en->pc + 6u > size) { set_err(vm, "pc out of range"); return -1; }
        const uint8_t *ip = code + en->pc;
        uint8_t op = ip[0];
        uint32_t next = en->pc + 4;
        if (op == MSOP_LDI32) next = en->pc + 6;
        if (op == MSOP_BGTILE || op == MSOP_PALENTRY) next = en->pc + 5;
        /* SEED carries a full 32-bit seed: a 16-bit immediate would make
         * `SEED 0` and `SEED 65536` indistinguishable, and seed 0 is legal. */
        if (op == MSOP_SEED) next = en->pc + 6;
        uint8_t a = ip[1], b = ip[2], c = ip[3];
        int16_t imm = (int16_t)(b | (c << 8));
        ms_fix *reg = (ms_fix *)en->reg;
                if (vm->trace) vm->trace(vm->trace_ud, vm->frame, (int)(en - vm->ents), en->pc, op, a, b, c);
        switch (op) {
        case MSOP_NOP: break;
        case MSOP_LDI: en->reg[a & 15] = (uint32_t)(int32_t)imm; break;
        case MSOP_LDI32: en->reg[a & 15] = (uint32_t)((uint32_t)ip[2] | ((uint32_t)ip[3] << 8) | ((uint32_t)ip[4] << 16) | ((uint32_t)ip[5] << 24)); break;
        case MSOP_MOV: en->reg[a & 15] = en->reg[b & 15]; break;
        case MSOP_ADD: reg[a & 15] = reg[b & 15] + reg[c & 15]; break;
        case MSOP_SUB: reg[a & 15] = reg[b & 15] - reg[c & 15]; break;
        case MSOP_MUL: reg[a & 15] = ms_fix_mul(reg[b & 15], reg[c & 15]); break;
        case MSOP_DIV: reg[a & 15] = ms_fix_div(reg[b & 15], reg[c & 15]); break;
        case MSOP_MOD: reg[a & 15] = reg[c & 15] ? reg[b & 15] % reg[c & 15] : 0; break;
        case MSOP_NEG: reg[a & 15] = -reg[b & 15]; break;
        case MSOP_AND: reg[a & 15] = (uint32_t)(reg[b & 15] & reg[c & 15]); break;
        case MSOP_OR:  reg[a & 15] = (uint32_t)(reg[b & 15] | reg[c & 15]); break;
        case MSOP_XOR: reg[a & 15] = (uint32_t)(reg[b & 15] ^ reg[c & 15]); break;
        case MSOP_NOT: reg[a & 15] = (reg[b & 15] == 0) ? MS_FIX_ONE : 0; break;
        case MSOP_SHL: reg[a & 15] = (uint32_t)((uint32_t)reg[b & 15] << (reg[c & 15] & 31)); break;
        case MSOP_SHR: reg[a & 15] = (uint32_t)((uint32_t)reg[b & 15] >> (reg[c & 15] & 31)); break;
        case MSOP_EQ: reg[a & 15] = reg[b & 15] == reg[c & 15] ? MS_FIX_ONE : 0; break;
        case MSOP_LT: reg[a & 15] = reg[b & 15] <  reg[c & 15] ? MS_FIX_ONE : 0; break;
        case MSOP_GT: reg[a & 15] = reg[b & 15] >  reg[c & 15] ? MS_FIX_ONE : 0; break;
        case MSOP_LE: reg[a & 15] = reg[b & 15] <= reg[c & 15] ? MS_FIX_ONE : 0; break;
        case MSOP_GE: reg[a & 15] = reg[b & 15] >= reg[c & 15] ? MS_FIX_ONE : 0; break;
        case MSOP_JMP: en->pc = (uint32_t)((int32_t)next + imm); continue;
        case MSOP_JZ: if (!en->reg[a & 15]) { en->pc = (uint32_t)((int32_t)next + imm); continue; } break;
        case MSOP_JNZ: if (en->reg[a & 15]) { en->pc = (uint32_t)((int32_t)next + imm); continue; } break;
        case MSOP_CALL:
            if (en->sp >= MS_VM_STACK) { set_err(vm, "stack overflow"); return -1; }
            en->stack[en->sp++] = next;
            en->pc = (uint32_t)((int32_t)next + imm); continue;
        /* RET with an empty stack is the frame return the compiler writes at
         * the end of every handler (docs/03: "runs until WAIT, RET or
         * budget"). It used to set alive = 0 and `continue`, which kept the
         * interpreter running the next instruction with the entity already
         * dead: past a handler that ends in RET it walked into the next
         * handler's code, and off the end of a program it errored "pc out of
         * range". A handler that ends in RET now stops the entity's frame and
         * leaves the entity alive for the next one; DESTROY is still the way
         * to end an entity. */
        case MSOP_RET:
            if (!en->sp) { en->pc = next; return 0; }
            en->pc = en->stack[--en->sp]; continue;
        case MSOP_WAIT: en->wait = imm; en->pc = next; return 0;
        case MSOP_HALT: en->alive = 0; return 0;
        case MSOP_GETBTN: en->reg[a & 15] = (vm->input && (vm->input->held & (uint16_t)imm)) ? MS_FIX_ONE : 0; break;
        case MSOP_PRESSED: en->reg[a & 15] = (vm->input && (vm->input->pressed & (uint16_t)imm)) ? MS_FIX_ONE : 0; break;
        case MSOP_TOUCHX: en->reg[a & 15] = vm->input ? (uint32_t)((int32_t)vm->input->touch_x << 16) : 0; break;
        case MSOP_TOUCHY: en->reg[a & 15] = vm->input ? (uint32_t)((int32_t)vm->input->touch_y << 16) : 0; break;
        case MSOP_TOUCHON: en->reg[a & 15] = (vm->input && vm->input->touch_active) ? MS_FIX_ONE : 0; break;
        case MSOP_GYRO: en->reg[a & 15] = (vm->input && (unsigned)imm < 3u)
                              ? (uint32_t)vm->input->gyro_dps[imm] : 0; break;
        case MSOP_TILT: en->reg[a & 15] = (vm->input && (unsigned)imm < 2u)
                              ? (uint32_t)vm->input->tilt_deg[imm] : 0; break;
        /* ---- PLAT-031: the cart's own save memory --------------------------
         * The operands are integers in 16.16 registers, read the way CELLSET
         * reads a cell coordinate. SAVEWR copies globals[0..count) into the
         * slot as little-endian 32-bit words; SAVELD copies a slot back into
         * globals[0..min(count, words)] and leaves the rest alone. dst is the
         * words moved (>= 0) or the ms_save error code (negative), so a cart
         * can tell an empty slot (MS_SAVE_E_EMPTY) from a console with no save
         * memory (MS_SAVE_E_NOSTORE), and a refused write from a short one.
         * Nothing here allocates and nothing runs unless the opcode does. */
        case MSOP_SAVEWR:
        case MSOP_SAVELD: {
            const unsigned slot = (unsigned)((uint32_t)reg[b & 15] >> 16);
            unsigned count = (unsigned)((uint32_t)reg[c & 15] >> 16);
            ms_save_store_t *st = vm->game ? vm->game->save : NULL;
            int rc;
            if (!st) rc = MS_SAVE_E_NOSTORE;
            else if (op == MSOP_SAVEWR) {
                rc = MS_SAVE_E_PARAM;
                if (count > 0) {
                    if (count > MS_VM_GLOBALS) count = MS_VM_GLOBALS;
                    uint8_t body[MS_VM_GLOBALS * 4];
                    for (unsigned i = 0; i < count; i++) ms_wr32(body + i * 4, vm->globals[i]);
                    /* the cartridge home is the cartridge's own SRAM and wins
                     * when both are attached: it travels with the cart */
                    ms_save_t *t = (st->present & 2u) ? &st->img[1]
                                  : (st->present & 1u) ? &st->img[0] : NULL;
                    rc = t ? ms_save_write(t, slot, "state", MS_SAVE_FMT_VM, body, (size_t)count * 4)
                           : MS_SAVE_E_LOC;
                    if (rc == MS_SAVE_OK) { rc = (int)count; vm->game->save_dirty = 1; }
                }
            } else {
                uint8_t body[MS_VM_GLOBALS * 4];
                size_t len = 0; uint16_t fmt = 0;
                rc = ms_save_store_read(st, slot, NULL, 0, body, sizeof body, &len, &fmt, NULL, NULL);
                if (rc == MS_SAVE_OK) {
                    unsigned words = (unsigned)(len / 4);
                    if (words > count) words = count;
                    for (unsigned i = 0; i < words; i++) vm->globals[i] = ms_rd32(body + i * 4);
                    rc = (int)words;
                }
            }
            en->reg[a & 15] = (uint32_t)(int32_t)rc;
            break; }
        /* ---- PLAT-062: the aim model ---------------------------------------
         * AIMSTP dst, axis: one frame of the stepped-encoder aim. The encoder
         *   detents arrive in ms_input_t.enc_delta; the gyro rate is
         *   gyro_dps[axis] (16.16 deg/s -> md/s). dst is the signed turn this
         *   frame in 16.16 degrees. No aim state attached -> 0.
         * AIMADS on: 1 while aim-down-sights is held.
         * AIMRC: a = register holding the body's facing (16.16 degrees). */
        case MSOP_AIMSTP: {
            ms_game_t *gm = vm->game;
            int32_t turn_md = 0;
            if (gm && gm->aim_ready) {
                ms_aim_in_t ai; memset(&ai, 0, sizeof ai);
                ai.ads = gm->aim.ads;
                if (vm->input) {
                    ai.enc_delta = vm->input->enc_delta;
                    if ((unsigned)imm < 3u)
                        ai.gyro_mdps = (int32_t)(((int64_t)vm->input->gyro_dps[imm & 3] * 1000) / 65536);
                }
                turn_md = ms_aim_step(&gm->aim, &gm->aim_cfg, &ai);
            }
            en->reg[a & 15] = (uint32_t)((int64_t)turn_md * 65536 / 1000);
            break; }
        case MSOP_AIMADS:
            if (vm->game) vm->game->aim.ads = (uint8_t)(imm ? 1 : 0);
            break;
        case MSOP_AIMRC: {
            ms_game_t *gm = vm->game;
            if (gm && gm->aim_ready)
                ms_aim_recentre(&gm->aim,
                                (int32_t)(((int64_t)(int32_t)en->reg[a & 15] * 1000) / 65536),
                                &gm->aim_cfg);
            break; }
        /* ---- PLAT-063: the encoder radial (docs/61) ----------------------- */
        case MSOP_RADOPN: {
            ms_game_t *gm = vm->game;
            int32_t lit = -1;
            if (gm && gm->rad_cfg.n) lit = ms_radial_open(&gm->rad, &gm->rad_cfg, imm);
            en->reg[a & 15] = (uint32_t)lit;
            break; }
        case MSOP_RADSTP: {
            ms_game_t *gm = vm->game;
            int32_t res = MS_RADIAL_CLOSED;
            if (gm && gm->rad_cfg.n)
                res = ms_radial_step(&gm->rad, &gm->rad_cfg,
                                     vm->input ? vm->input->enc_delta : 0,
                                     vm->input ? vm->input->enc_push : 0);
            en->reg[a & 15] = (uint32_t)res;
            break; }
        case MSOP_RADIDX: {
            ms_game_t *gm = vm->game;
            en->reg[a & 15] = (uint32_t)(int32_t)((gm && gm->rad_cfg.n) ? ms_radial_lit(&gm->rad) : -1);
            break; }
        /* ---- PLAT-085: the bitmap text plane (docs/62) -------------------- */
        case MSOP_TXTCLR: {
            ms_game_t *gm = vm->game;
            if (gm) ms_text_clear(&gm->text);
            break; }
        case MSOP_TXTCUR: {
            ms_game_t *gm = vm->game;
            if (gm) ms_text_cursor(&gm->text, (int)((int32_t)reg[a & 15] >> 16), (int)((int32_t)reg[b & 15] >> 16));
            break; }
        case MSOP_TXTCOL: {
            ms_game_t *gm = vm->game;
            if (gm) ms_text_set_slot(&gm->text, imm);
            break; }
        case MSOP_TXTSHD: {
            ms_game_t *gm = vm->game;
            if (gm) ms_text_set_shadow(&gm->text, imm);
            break; }
        case MSOP_TXTPUT: {
            ms_game_t *gm = vm->game;
            const unsigned len = ip[1];
            if (en->pc + 2u + len > size) { set_err(vm, "pc out of range"); return -1; }
            if (gm) for (unsigned k = 0; k < len; k++) ms_text_putc(&gm->text, (unsigned char)ip[2 + k]);
            en->pc = en->pc + ((2u + len + 3u) & ~3u);
            continue; }
        case MSOP_TXTNUM: {
            ms_game_t *gm = vm->game;
            if (gm) ms_text_num(&gm->text, (int32_t)reg[a & 15] >> 16, imm & 0xFF);
            break; }
        /* ---- PLAT-086: sizes and effects (docs/63) ------------------------ */
        case MSOP_TXTSCL: {
            ms_game_t *gm = vm->game;
            if (gm) ms_text_set_px(&gm->text, imm);
            break; }
        case MSOP_TXTSTM: {
            ms_game_t *gm = vm->game;
            if (gm) { ms_text_set_outline(&gm->text, imm & 1); ms_text_set_bold(&gm->text, (imm >> 1) & 1); }
            break; }
        case MSOP_TXTWAV: {
            ms_game_t *gm = vm->game;
            if (gm) ms_text_set_wave(&gm->text, imm & 15, 1 << ((imm >> 8) & 15), (imm >> 4) & 15);
            break; }
        case MSOP_TXTSCR: {
            ms_game_t *gm = vm->game;
            if (gm) ms_text_set_scroll(&gm->text, (int)((int32_t)reg[a & 15] >> 16), (int)((int32_t)reg[b & 15] >> 16));
            break; }
        case MSOP_RAND:
            /* RAND dst, bound. bound <= 0 means the whole 32-bit range; a bound of
             * N means [0, N) and is unbiased (see ms_rng_below). The old code did
             * `% imm`, which favours low values, and returned 0 for a bound of 0 -
             * a "random" call that could never be non-zero. */
            en->reg[a & 15] = (imm > 0) ? ms_rng_below(&vm->rng, (uint32_t)imm)
                                        : ms_rng_u32(&vm->rng);
            break;
        case MSOP_SIN: en->reg[a & 15] = (uint32_t)ms_sin(reg[b & 15]); break;
        case MSOP_COS: en->reg[a & 15] = (uint32_t)ms_cos(reg[b & 15]); break;
        case MSOP_SETX: en->e.x = reg[a & 15]; break;
        case MSOP_SETY: en->e.y = reg[a & 15]; break;
        case MSOP_SETVX: en->e.vx = reg[a & 15]; break;
        case MSOP_SETVY: en->e.vy = reg[a & 15]; break;
        case MSOP_ADDX: en->e.x += reg[a & 15]; break;
        case MSOP_ADDY: en->e.y += reg[a & 15]; break;
        case MSOP_SETANIM: en->e.anim = (uint16_t)imm; en->e.frame = 0; break;
        case MSOP_SETFRAME: en->e.frame = (uint16_t)imm; break;
        case MSOP_SETPRIO: en->e.priority = (uint8_t)imm; break;
        case MSOP_SHEET: en->e.sheet = (uint16_t)imm; break;
        case MSOP_HIDE: if (imm) en->e.flags |= 0x80; else en->e.flags &= (uint8_t)~0x80; break;
        case MSOP_TRKOPEN: if (vm->game) {
                int th = ms_game_track_open(vm->game, (int)(reg[b & 15] >> 16),
                                            (uint32_t)(((int64_t)reg[c & 15] * 1000) >> 16),
                                            100);
                reg[a & 15] = th < 0 ? (ms_fix)-1 : (ms_fix)(th << 16);
            } break;
        case MSOP_TRKSET: if (vm->game)
                ms_game_track_set(vm->game, (int)(reg[a & 15] >> 16),
                                  (uint32_t)(((int64_t)reg[b & 15] * 1000) >> 16),
                                  (int)(reg[c & 15] >> 16));
            break;
        case MSOP_TRKGLIDE: if (vm->game)
                ms_game_track_glide(vm->game, (int)(reg[a & 15] >> 16), (int)(reg[b & 15] >> 16));
            break;
        case MSOP_TRKCLOSE: if (vm->game)
                ms_game_track_close(vm->game, (int)(reg[a & 15] >> 16));
            break;
        case MSOP_PLAYSFX: if (vm->game) ms_game_sfx(vm->game, reg[b & 15] >> 16, reg[c & 15] >> 16); break;
        case MSOP_PLAYSONG: if (vm->game) ms_game_music(vm->game, imm, 1); break;
        case MSOP_STOPSONG: if (vm->game) ms_game_music(vm->game, -1, 0); break;
        case MSOP_BGSCROLL: if (vm->game && a < MS_MAX_BG) {
                vm->game->ppu->bg[a].scroll_x = (int16_t)(reg[b & 15] >> 16);
                vm->game->ppu->bg[a].scroll_y = (int16_t)(reg[c & 15] >> 16); } break;
        case MSOP_BGTILE: if (vm->game && a < MS_MAX_BG) {
                ms_bg_t *bg = &vm->game->ppu->bg[a];
                int x = reg[b & 15] >> 16, y = reg[c & 15] >> 16;
                if (bg->map && x >= 0 && y >= 0 && x < bg->map_w && y < bg->map_h)
                    ((uint16_t *)bg->map)[y * bg->map_w + x] = (uint16_t)en->reg[ip[4] & 15]; } break;
        case MSOP_PALENTRY: if (vm->game) {
                int bank = a & 1, idx = b, col = en->reg[ip[4] & 15] & 0xFFFF;
                if (idx < 256) { if (bank) vm->game->ppu->pal_spr[idx] = (uint16_t)col; else vm->game->ppu->pal_bg[idx] = (uint16_t)col; } } break;
        case MSOP_FX: if (vm->game) {
                int v = reg[b & 15] >> 16;
                if (a == 0) vm->game->ppu->fx.brightness = (uint8_t)(v < 0 ? 0 : v > 16 ? 16 : v);
                else if (a == 1) vm->game->ppu->fx.backdrop = (uint16_t)v; } break;
        case MSOP_SPAWN: en->reg[a & 15] = (uint32_t)ms_vm_spawn(vm, imm); break;
        /* PLAT-034. A cart with no room has no cells, and says so by doing
         * nothing: a door in a game that has no level is not an error, it is a
         * program that will never be right, and a build-time check cannot see
         * it from here. */
        case MSOP_CELLSET:
            if (vm->game && vm->game->has_plat)
                (void)ms_plat_cell_set(&vm->game->plat, (int)(reg[a & 15] >> 16),
                                       (int)(reg[b & 15] >> 16), (int)(reg[c & 15] >> 16));
            break;
        case MSOP_CELLGET:
            en->reg[a & 15] = (vm->game && vm->game->has_plat)
                ? (uint32_t)ms_plat_cell_get(&vm->game->plat, (int)(reg[b & 15] >> 16),
                                             (int)(reg[c & 15] >> 16)) : 0;
            break;
        case MSOP_DESTROY: en->alive = 0; return 0;
        case MSOP_SIGNAL: ms_vm_signal(vm, imm); break;
        case MSOP_GETSIG: en->reg[a & 15] = (imm >= 0 && imm < 8) ? vm->signal[imm] : 0; break;
        case MSOP_LOADG: en->reg[a & 15] = (imm >= 0 && imm < (int)MS_VM_GLOBALS) ? vm->globals[imm] : 0; break;
        case MSOP_STOREG: if (imm >= 0 && imm < (int)MS_VM_GLOBALS) vm->globals[imm] = en->reg[a & 15]; break;
        case MSOP_LOADF: {
            int f = imm;
            ms_fix v = 0;
            switch (f) {
            case 0: v = en->e.x; break; case 1: v = en->e.y; break;
            case 2: v = en->e.vx; break; case 3: v = en->e.vy; break;
            case 4: v = (ms_fix)(en->e.frame * MS_FIX_ONE); break;
            case 5: v = (ms_fix)(en->e.anim * MS_FIX_ONE); break;
            case 6: v = (ms_fix)(en->e.priority * MS_FIX_ONE); break;
            case 8: v = (ms_fix)(int32_t)en->e.timer; break;
            default: break;
            }
            en->reg[a & 15] = (uint32_t)v; break; }
        case MSOP_STOREF: {
            ms_fix v = reg[a & 15];
            switch (imm) {
            case 0: en->e.x = v; break; case 1: en->e.y = v; break;
            case 2: en->e.vx = v; break; case 3: en->e.vy = v; break;
            case 4: en->e.frame = (uint16_t)(v >> 16); break;
            case 5: en->e.anim = (uint16_t)(v >> 16); break;
            case 6: en->e.priority = (uint8_t)(v >> 16); break;
            default: break;
            } break; }
        case MSOP_ENTCOUNT: en->reg[a & 15] = vm->count; break;
        case MSOP_LOADENT: en->reg[a & 15] = 0; break;
        case MSOP_LOADTIMER: en->reg[a & 15] = (ms_fix)(int32_t)en->e.timer; break;
        case MSOP_LOADFRAME: en->reg[a & 15] = vm->frame; break;
        case MSOP_SEED:
            /* The old body only wrote when the state was already zero, which it
             * never is after init - so SEED did nothing, and a cart that seeded
             * for its Daily Contract got the default stream on every unit. */
            ms_vm_seed(vm, ms_rd32(ip + 2));
            break;
        default:
            set_err(vm, "bad opcode");
            return -1;
        }
        en->pc = next;
    }
    return 0;
}

void ms_vm_set_trace(ms_vm_t *vm, ms_vm_trace_fn fn, void *ud)
{
    if (!vm) return;
    vm->trace = fn;
    vm->trace_ud = ud;
}

int ms_vm_init(ms_vm_t *vm, const ms_program_t *prog, ms_game_t *game)
{
    if (!vm || !prog) return -1;
    memset(vm, 0, sizeof(*vm));
    vm->prog = prog;
    ms_rng_seed(&vm->rng, MS_VM_SEED_DEFAULT, 0u);
    vm->rng_seed = MS_VM_SEED_DEFAULT;
    vm->game = game;
    for (uint16_t i = 0; i < prog->entity_count; i++) ms_vm_spawn(vm, i);
    return 0;
}

int ms_vm_spawn(ms_vm_t *vm, int def_index)
{
    if (!vm || !vm->prog || def_index < 0 || def_index >= vm->prog->entity_count) return -1;
    for (int i = 0; i < (int)MS_MAX_ENTITIES; i++) {
        ms_vm_entity_t *en = &vm->ents[i];
        if (en->alive) continue;
        memset(en, 0, sizeof(*en));
        const ms_entity_def_t *d = &vm->prog->defs[def_index];
        en->alive = 1;
        en->pc = d->start_pc != 0xFFFFu ? d->start_pc : (d->update_pc != 0xFFFFu ? d->update_pc : 0);
        en->wait = 0;
        en->e.def = (int16_t)def_index;
        en->e.x = (ms_fix)((int32_t)d->x << 16);
        en->e.y = (ms_fix)((int32_t)d->y << 16);
        en->e.sprite = 0;
        en->e.sheet = d->sheet;
        en->e.anim = d->anim;
        en->e.priority = d->priority;
        en->e.flags = d->flags;
        en->e.spawn_frame = vm->frame;
        memcpy(en->e.name, d->name, 16);
        en->parent = -1;
        if (i >= vm->count) vm->count = (uint16_t)(i + 1);
        return i;
    }
    return -1;
}

void ms_vm_seed(ms_vm_t *vm, uint32_t seed)
{
    if (!vm) return;
    ms_rng_seed(&vm->rng, seed, 0u);
    vm->rng_seed = seed;
}

void ms_vm_signal(ms_vm_t *vm, int id)
{
    if (vm && id >= 0 && id < 8) vm->signal[id] = 1;
}

void ms_vm_update(ms_vm_t *vm, const ms_input_t *in)
{
    if (!vm || !vm->prog) return;
    vm->frame++;
    vm->input = in;
    for (int i = 0; i < (int)vm->count; i++) {
        ms_vm_entity_t *en = &vm->ents[i];
        if (!en->alive) continue;
        if (en->wait > 0) { en->wait--; continue; }
        const ms_entity_def_t *d = &vm->prog->defs[en->e.def < 0 ? 0 : en->e.def];
        if (!en->started) {
            en->started = 1;
            if (d->start_pc != 0xFFFFu) { en->pc = d->start_pc; run(vm, en, 512); }
            if (!en->alive) continue;
        }
        if (en->wait > 0) { en->wait--; continue; }
        if (d->update_pc != 0xFFFFu) { en->pc = d->update_pc; run(vm, en, 512); }
        if (en->alive && en->e.timer != 0xFFFFFFFFu) en->e.timer++;
        (void)in;
    }
}
