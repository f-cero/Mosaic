/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic — ms_types.h: RGB565, 16.16 fixed point, small helpers.
 * No floating point anywhere below the studio/port line. */
#ifndef MOSAIC_MS_TYPES_H
#define MOSAIC_MS_TYPES_H
#include <stdint.h>
#include <stddef.h>

/* 16.16 fixed point. */
typedef int32_t ms_fix;
#define MS_FIX_ONE  65536
#define MS_FIX(i)   ((ms_fix)((i) * MS_FIX_ONE))
ms_fix ms_fix_mul(ms_fix a, ms_fix b);
ms_fix ms_fix_div(ms_fix a, ms_fix b);
ms_fix ms_fix_from_int(int32_t v);
int32_t ms_fix_to_int(ms_fix v);
ms_fix ms_sin(ms_fix turns);   /* turns: 1.0 == 360 degrees */
ms_fix ms_cos(ms_fix turns);

/* RGB565.
 *
 * Round to the nearest code rather than masking off the low bits. Masking looks
 * harmless and is not: it picks the FLOOR of a 5-bit cell, and because the
 * expansion back to 8 bits is 255/31 (8.226) rather than 8, the round trip lands
 * up to 7 too BRIGHT in red and blue and 3 in green. Every authored colour was
 * therefore biased brighter before it was ever drawn - a systematic error, not
 * the expected quantisation noise of the format. */
static inline uint16_t ms_rgb565(unsigned r, unsigned g, unsigned b) {
    const unsigned r5 = (r * 31u + 127u) / 255u;
    const unsigned g6 = (g * 63u + 127u) / 255u;
    const unsigned b5 = (b * 31u + 127u) / 255u;
    return (uint16_t)((r5 << 11) | (g6 << 5) | (b5));
}
uint16_t ms_rgb565_bright(uint16_t c, unsigned scale /*0..16*/);
uint16_t ms_rgb565_mix(uint16_t a, uint16_t b, unsigned t /*0..16*/);
unsigned ms_rgb565_r(uint16_t c);
unsigned ms_rgb565_g(uint16_t c);
unsigned ms_rgb565_b(uint16_t c);

uint32_t ms_crc32(const void *data, size_t n);

/* An animation record: a contiguous run of sprite frames in a sheet. `stride` is
 * the step between them and is signed, because a track legitimately flashes
 * backwards (the husk's wind-up alternates telegraph and walk). This lives here
 * rather than in ms_game.h because the platformer runtime resolves tracks too,
 * and ms_plat.h cannot include a header that includes ms_plat.h. */
typedef struct {
    uint16_t first, count;
    uint8_t  fps, loop;
    int8_t   stride;
    uint8_t  res;
} ms_anim_t;

/* The frame a track shows `t` frames after it began. One resolver for the VM and
 * the platformer, exposed because a track is cart data and cart data gets
 * asserted, not eyeballed. */
unsigned ms_anim_frame(const ms_anim_t *an, unsigned t);
uint32_t ms_hash32(const char *s);
uint16_t ms_crc16(const void *data, size_t n);

/* SipHash-2-4 (Aumasson & Bernstein). Not a cryptographic primitive for
 * secrets — it is a keyed 64-bit MAC, which is what a save record wants: a
 * player editing a `.msav` in a hex editor should not produce a file that
 * reads back as valid. */
typedef struct {
    uint64_t v0, v1, v2, v3;
    uint8_t  buf[8];
    unsigned n;
    uint64_t total;
} ms_sip_t;
void     ms_sip_init(ms_sip_t *s, const uint8_t key[16]);
void     ms_sip_update(ms_sip_t *s, const void *p, size_t n);
uint64_t ms_sip_final(ms_sip_t *s);

/* Derive the 16-byte MAC key from a developer key string. NULL or "" is the
 * zero key, which is not a claim of security - it is what an unsigned hobby
 * cartridge gets, and it is reported as such. */
void     ms_mac_key(const char *dev_key, uint8_t out[16]);

/* Stable 32-bit id from a name (`dev=`, `save_id=`). FNV-1a: a rename is a new
 * id, and that is the intent - identity is the name, not a counter. */
uint32_t ms_id32(const char *s);

static inline uint16_t ms_rd16(const uint8_t *p){ return (uint16_t)(p[0] | (p[1] << 8)); }
static inline uint32_t ms_rd32(const uint8_t *p){ return (uint32_t)p[0] | ((uint32_t)p[1]<<8) | ((uint32_t)p[2]<<16) | ((uint32_t)p[3]<<24); }
static inline void ms_wr16(uint8_t *p, uint16_t v){ p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); }
static inline void ms_wr32(uint8_t *p, uint32_t v){ p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); p[2]=(uint8_t)(v>>16); p[3]=(uint8_t)(v>>24); }

#endif
