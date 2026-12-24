/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_vm.h: deterministic bytecode VM behind the visual scripting.
 * The Studio compiles node graphs and sequences into this ISA (docs/03). */
#ifndef MOSAIC_MS_VM_H
#define MOSAIC_MS_VM_H
#include "mosaic/ms_limits.h"
#include "mosaic/ms_types.h"
#include "mosaic/ms_input.h"
#include "mosaic/ms_rng.h"

/* The seed every VM starts with when nothing says otherwise. Written down
 * because it is observable: two units running the same cart with no SEED
 * must agree, so the default is part of the contract. */
#define MS_VM_SEED_DEFAULT 0x00C0FFEEu

typedef void (*ms_vm_trace_fn)(void *ud, uint32_t frame, int ent,
                               uint32_t pc, uint8_t op,
                               uint8_t a, uint8_t b, uint8_t c);

/* Opcodes — see docs/03-bytecode-isa.md. Forms: RRR (4 bytes),
 * RI (4 bytes: op,dst,i16), RRI? kept out; RRRR (5 bytes). */
enum {
    MSOP_NOP = 0, MSOP_LDI, MSOP_LDI32, MSOP_MOV,
    MSOP_ADD, MSOP_SUB, MSOP_MUL, MSOP_DIV, MSOP_MOD, MSOP_NEG,
    MSOP_AND, MSOP_OR, MSOP_XOR, MSOP_NOT, MSOP_SHL, MSOP_SHR,
    MSOP_EQ, MSOP_LT, MSOP_GT, MSOP_LE, MSOP_GE,
    MSOP_JMP, MSOP_JZ, MSOP_JNZ, MSOP_CALL, MSOP_RET, MSOP_WAIT, MSOP_HALT,
    MSOP_GETBTN, MSOP_PRESSED, MSOP_TOUCHX, MSOP_TOUCHY, MSOP_TOUCHON,
    MSOP_RAND, MSOP_SIN, MSOP_COS,
    MSOP_SETX, MSOP_SETY, MSOP_SETVX, MSOP_SETVY, MSOP_ADDX, MSOP_ADDY,
    MSOP_SETANIM, MSOP_SETFRAME, MSOP_SETPRIO, MSOP_SHEET, MSOP_HIDE,
    MSOP_PLAYSFX, MSOP_PLAYSONG, MSOP_STOPSONG,
    MSOP_BGSCROLL, MSOP_BGTILE, MSOP_PALENTRY, MSOP_FX,
    MSOP_SPAWN, MSOP_DESTROY, MSOP_SIGNAL, MSOP_GETSIG,
    MSOP_LOADG, MSOP_STOREG, MSOP_LOADF, MSOP_STOREF,
    MSOP_ENTCOUNT, MSOP_LOADENT, MSOP_SETVAR, MSOP_GETVAR,
    MSOP_LOADTIMER, MSOP_LOADFRAME, MSOP_SEED,
    /* PLAT-034: the level is data the cart can rewrite. Both are 4-byte RRR;
     * the operands are cell coordinates as fixed-point integers (x >> 16). */
    MSOP_CELLSET, MSOP_CELLGET,
    /* PLAT-037: a voice that is on rather than struck. Frequencies are 16.16 Hz
     * in the register; TRKSET is the per-frame call for both pitch and level. */
    MSOP_TRKOPEN, MSOP_TRKSET, MSOP_TRKGLIDE, MSOP_TRKCLOSE,
    /* PLAT-054: the gyro, as a cart sees it. imm selects the axis. GYRO is a
     * rate in deg/s; TILT is an absolute angle in deg. Both are 16.16, both are
     * 0 on a console with no IMU, and a cart that reads neither never pays. */
    MSOP_GYRO, MSOP_TILT,
    /* PLAT-031: the cart's own memory. RRR: a = dst, b = slot register,
     * c = count register (integers in 16.16). The payload is the globals
     * block, globals[0..count), one little-endian word each. dst = words
     * moved on success (>= 0) or the ms_save error code (negative). */
    MSOP_SAVEWR, MSOP_SAVELD,
    /* PLAT-062: the shooter's aim model, reachable from a cart. AIMSTP dst,axis
     * steps one frame (encoder detents from ms_input_t.enc_delta, gyro rate from
     * gyro_dps[axis]) and puts the turn in 16.16 degrees in dst; AIMADS imm sets
     * the ADS state; AIMRC reg recentres on the facing held in register a. */
    MSOP_AIMSTP, MSOP_AIMADS, MSOP_AIMRC,
    /* PLAT-063: the encoder radial (docs/61). RADOPN dst,start opens the cart's
     * `radial=` ring (start < 0 resumes at the last committed entry) and puts
     * the lit entry, or -1 when the cart declares no radial. RADSTP dst feeds
     * this frame's encoder delta and knob push and puts the committed index
     * (>= 0), MS_RADIAL_OPEN (-1) while lit, or MS_RADIAL_CLOSED (-2). RADIDX
     * dst is the lit entry or -1. All three are plain integers, not 16.16. */
    MSOP_RADOPN, MSOP_RADSTP, MSOP_RADIDX,
    /* PLAT-085: the bitmap text plane (docs/62). TXTCLR blanks the plane;
     * TXTCUR a,b moves the cursor to cell (a>>16, b>>16); TXTCOL imm picks
     * palette group 0..7; TXTSHD imm (0|1) turns the drop shadow off/on;
     * TXTPUT is VARIABLE LENGTH: op, len, len chars, padded to 4 bytes from
     * the opcode — the handler advances pc itself and writes the string at
     * the cursor; TXTNUM a,digits prints register a (16.16) in decimal,
     * zero-padded to digits (0 = natural width). */
    MSOP_TXTCLR, MSOP_TXTCUR, MSOP_TXTCOL, MSOP_TXTSHD, MSOP_TXTPUT, MSOP_TXTNUM,
    /* PLAT-086: sizes and effects (docs/63). TXTSCL imm = face pixel height;
     * TXTSTM imm bits: 1 outline, 2 bold; TXTWAV imm: bits 0..3 amp px,
     * 4..7 speed (8.8 turns/frame), 8..11 shift (wavelength 1<<shift px);
     * TXTSCR a,b = pixel scroll. */
    MSOP_TXTSCL, MSOP_TXTSTM, MSOP_TXTWAV, MSOP_TXTSCR,
    MSOP_COUNT
};

typedef struct {
    uint16_t start_pc, update_pc, input_pc;
    uint16_t sheet;          /* sprite sheet asset slot                */
    uint16_t anim;           /* initial animation id                  */
    int16_t  x, y;
    uint8_t  priority, flags;
    char     name[16];
} ms_entity_def_t;

typedef struct {
    uint32_t magic, version;
    uint32_t code_size;
    uint32_t entities_off;
    uint16_t entity_count;
    uint16_t boot_pc;
    uint16_t frame_pc;
    uint16_t reserved;
    const uint8_t *code;
    const ms_entity_def_t *defs;
} ms_program_t;

typedef struct {
    ms_fix x, y, vx, vy;
    uint16_t sprite, frame, anim, sheet;
    uint8_t  flags, priority, pal;
    uint32_t timer, spawn_frame;
    int16_t  def;
    char     name[16];
} ms_entity_t;

typedef struct ms_game ms_game_t;

typedef struct {
    uint16_t pc;
    int16_t  wait;
    uint8_t  started;
    uint8_t  alive, dead;
    uint8_t  r[MS_VM_REGS];
    uint32_t reg[MS_VM_REGS];
    uint32_t stack[MS_VM_STACK];
    uint8_t  sp;
    ms_entity_t e;
    int16_t  parent;
} ms_vm_entity_t;

typedef struct {
    const ms_program_t *prog;
    ms_vm_entity_t ents[MS_MAX_ENTITIES];
    uint16_t count;
    uint32_t frame;
    ms_rng_t rng;
    uint32_t rng_seed;      /* what it was seeded with, for the trace */
    /* Executed instructions, monotonically. A deterministic work counter: the
     * same cart and inputs always produce the same number, which is what makes
     * the frame budget reproducible where wall-clock milliseconds are not. */
    uint32_t ins;
    uint8_t  signal[8];
    uint32_t globals[MS_VM_GLOBALS];
    const ms_input_t *input;
    int      error;
    char     errmsg[64];
    ms_game_t *game;
    ms_vm_trace_fn trace;
    void *trace_ud;
} ms_vm_t;

void ms_vm_set_trace(ms_vm_t *vm, ms_vm_trace_fn fn, void *ud);

int  ms_program_parse(ms_program_t *p, const void *data, size_t bytes);
int  ms_vm_init(ms_vm_t *vm, const ms_program_t *prog, ms_game_t *game);
int  ms_vm_spawn(ms_vm_t *vm, int def_index);
void ms_vm_update(ms_vm_t *vm, const ms_input_t *in);
/* Seed the VM's stream. `mosaic run --seed N` and a cart's own SEED
 * opcode come through here, so both are the same generator. */
void ms_vm_seed(ms_vm_t *vm, uint32_t seed);
void ms_vm_signal(ms_vm_t *vm, int id);

#endif
