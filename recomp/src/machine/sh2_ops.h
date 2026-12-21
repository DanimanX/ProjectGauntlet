/* FireHearth recomp: SH-2 instruction semantics, shared by the interpreter (sh2.c) and the
 * statically recompiled blocks (gen/native_*.c). Every translation unit that includes this gets
 * its own static copy; sh2_exec_body is always inlined so that a call with a constant opcode
 * and PC folds down to the code for that one instruction. */
#ifndef FH_SH2_OPS_H
#define FH_SH2_OPS_H

#include "sh2.h"

#include <stdio.h>
#include <string.h>

#define R (c->r)
#define T_GET() (c->sr & SH2_T)
#define T_SET(x) (c->sr = (c->sr & ~SH2_T) | ((x) ? SH2_T : 0))

/* ------------------------------------------------------------------ memory */

static inline uint32_t region(uint32_t a) { return a >> 29; }

static inline int read_is_volatile(uint32_t a)
{
    uint32_t pa = a & 0x07FFFFFFu;
    return (pa >> 20) == 0x58u; /* CDB FIFO/status */
}

static inline uint8_t rd8(sh2_t *c, uint32_t a)
{
    uint32_t reg = region(a);
    if (reg <= 1) {
        if (c->wram_hi) {
            uint32_t pa = a & 0x07FFFFFFu;
            if (__builtin_expect(pa >= 0x06000000u, 1)) return c->wram_hi[pa & 0xFFFFFu];
            if ((pa >> 20) == 2 || (pa >> 20) == 3) return c->wram_lo[pa & 0xFFFFFu];
        }
        if (read_is_volatile(a)) c->slice_dirty = 1;
        return c->bus.rd8(c->bus.ctx, a & 0x1FFFFFFFu);
    }
    if (reg == 6) return c->cache_data[a & 0xFFF];
    if (reg == 7 && a >= 0xFFFFFE00u) { uint32_t off = a & 0x1FFu; if (off == 0x012u || off == 0x013u) c->slice_dirty = 1; return (uint8_t)sh2_onchip_read(c, a, 1); }
    return 0;
}

static inline uint16_t bswap_rd16(const uint8_t *p)
{
    uint16_t v;
    memcpy(&v, p, 2);
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    return __builtin_bswap16(v);
#else
    return v;
#endif
}

static inline uint32_t bswap_rd32(const uint8_t *p)
{
    uint32_t v;
    memcpy(&v, p, 4);
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    return __builtin_bswap32(v);
#else
    return v;
#endif
}

static inline void bswap_wr16(uint8_t *p, uint16_t v)
{
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    v = __builtin_bswap16(v);
#endif
    memcpy(p, &v, 2);
}

static inline void bswap_wr32(uint8_t *p, uint32_t v)
{
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    v = __builtin_bswap32(v);
#endif
    memcpy(p, &v, 4);
}

static inline uint16_t rd16(sh2_t *c, uint32_t a)
{
    uint32_t reg = region(a);
    if (reg <= 1) {
        if (c->wram_hi) {
            uint32_t pa = a & 0x07FFFFFFu;
            if (__builtin_expect(pa >= 0x06000000u, 1)) return bswap_rd16(&c->wram_hi[pa & 0xFFFFEu]);
            if ((pa >> 20) == 2 || (pa >> 20) == 3) return bswap_rd16(&c->wram_lo[pa & 0xFFFFEu]);
        }
        if (read_is_volatile(a)) c->slice_dirty = 1;
        return c->bus.rd16(c->bus.ctx, a & 0x1FFFFFFEu);
    }
    if (reg == 6) return bswap_rd16(&c->cache_data[a & 0xFFE]);
    if (reg == 7 && a >= 0xFFFFFE00u) { uint32_t off = a & 0x1FFu; if (off == 0x012u || off == 0x013u) c->slice_dirty = 1; return (uint16_t)sh2_onchip_read(c, a & ~1u, 2); }
    return 0;
}

static inline uint32_t rd32(sh2_t *c, uint32_t a)
{
    uint32_t reg = region(a);
    if (reg <= 1) {
        if (c->wram_hi) {
            uint32_t pa = a & 0x07FFFFFFu;
            if (__builtin_expect(pa >= 0x06000000u, 1)) return bswap_rd32(&c->wram_hi[pa & 0xFFFFCu]);
            if ((pa >> 20) == 2 || (pa >> 20) == 3) return bswap_rd32(&c->wram_lo[pa & 0xFFFFCu]);
        }
        if (read_is_volatile(a)) c->slice_dirty = 1;
        return c->bus.rd32(c->bus.ctx, a & 0x1FFFFFFCu);
    }
    if (reg == 6) return bswap_rd32(&c->cache_data[a & 0xFFC]);
    if (reg == 7 && a >= 0xFFFFFE00u) { uint32_t off = a & 0x1FFu; if (off == 0x012u || off == 0x013u) c->slice_dirty = 1; return sh2_onchip_read(c, a & ~3u, 4); }
    return 0;
}

static inline void wr8(sh2_t *c, uint32_t a, uint8_t v)
{
    c->slice_dirty = 1;
    uint32_t reg = region(a);
    if (reg <= 1) {
        if (c->wram_hi) {
            uint32_t pa = a & 0x07FFFFFFu;
            if (__builtin_expect(pa >= 0x06000000u, 1)) {
                c->wram_hi[pa & 0xFFFFFu] = v;
                c->wram_hi_gen[(pa >> 12) & 0xFFu]++;
                return;
            }
            if ((pa >> 20) == 2 || (pa >> 20) == 3) { c->wram_lo[pa & 0xFFFFFu] = v; return; }
        }
        c->bus.wr8(c->bus.ctx, a & 0x1FFFFFFFu, v);
        return;
    }
    if (reg == 6) { c->cache_data[a & 0xFFF] = v; return; }
    if (reg == 7 && a >= 0xFFFFFE00u) sh2_onchip_write(c, a, v, 1);
}

static inline void wr16(sh2_t *c, uint32_t a, uint16_t v)
{
    c->slice_dirty = 1;
    uint32_t reg = region(a);
    if (reg <= 1) {
        if (c->wram_hi) {
            uint32_t pa = a & 0x07FFFFFFu;
            if (__builtin_expect(pa >= 0x06000000u, 1)) {
                bswap_wr16(&c->wram_hi[pa & 0xFFFFEu], v);
                c->wram_hi_gen[(pa >> 12) & 0xFFu]++;
                return;
            }
            if ((pa >> 20) == 2 || (pa >> 20) == 3) {
                bswap_wr16(&c->wram_lo[pa & 0xFFFFEu], v);
                return;
            }
        }
        c->bus.wr16(c->bus.ctx, a & 0x1FFFFFFEu, v);
        return;
    }
    if (reg == 6) { c->cache_data[a & 0xFFE] = (uint8_t)(v >> 8); c->cache_data[(a & 0xFFE) + 1] = (uint8_t)v; return; }
    if (reg == 7 && a >= 0xFFFFFE00u) sh2_onchip_write(c, a & ~1u, v, 2);
}

static inline void wr32(sh2_t *c, uint32_t a, uint32_t v)
{
    c->slice_dirty = 1;
    uint32_t reg = region(a);
    if (reg <= 1) {
        if (c->wram_hi) {
            uint32_t pa = a & 0x07FFFFFFu;
            if (__builtin_expect(pa >= 0x06000000u, 1)) {
                bswap_wr32(&c->wram_hi[pa & 0xFFFFCu], v);
                c->wram_hi_gen[(pa >> 12) & 0xFFu]++;
                return;
            }
            if ((pa >> 20) == 2 || (pa >> 20) == 3) {
                bswap_wr32(&c->wram_lo[pa & 0xFFFFCu], v);
                return;
            }
        }
        c->bus.wr32(c->bus.ctx, a & 0x1FFFFFFCu, v);
        return;
    }
    if (reg == 6) {
        uint8_t *p = &c->cache_data[a & 0xFFC];
        p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
        return;
    }
    if (reg == 7 && a >= 0xFFFFFE00u) sh2_onchip_write(c, a & ~3u, v, 4);
}

static inline uint16_t fetch(sh2_t *c, uint32_t a)
{
    if (region(a) <= 1) {
        if (c->wram_hi) {
            uint32_t pa = a & 0x07FFFFFFu;
            if (__builtin_expect(pa >= 0x06000000u, 1)) return bswap_rd16(&c->wram_hi[pa & 0xFFFFEu]);
        }
        const uint8_t *p = c->bus.fetch_ptr(c->bus.ctx, a & 0x1FFFFFFEu);
        if (p) return bswap_rd16(p);
    }
    return rd16(c, a);
}

/* ------------------------------------------------------------ instructions */

static void exec(sh2_t *c, uint16_t op, uint32_t pc, int in_delay);
static inline __attribute__((always_inline)) void sh2_exec_body(sh2_t *c, uint16_t op, uint32_t pc, int in_delay);

/* Branch with delay slot: run the slot instruction, then jump. */
static void delay_branch(sh2_t *c, uint32_t pc, uint32_t target)
{
    uint16_t slot = fetch(c, pc + 2);
    c->pc = target;              /* the slot may itself read pc only through its own address */
    exec(c, slot, pc + 2, 1);
    c->cycles += 1;
}

static void div1(sh2_t *c, int n, int m)
{
    uint32_t old_q = (c->sr & SH2_Q) ? 1 : 0, q, mm = (c->sr & SH2_M) ? 1 : 0;
    uint32_t tmp0, tmp1, rm = R[m];
    q = (R[n] >> 31) & 1;
    R[n] = (R[n] << 1) | (T_GET() ? 1 : 0);
    if (!old_q) {
        if (!mm) { tmp0 = R[n]; R[n] -= rm; tmp1 = R[n] > tmp0; q = q ? !tmp1 : tmp1; }
        else     { tmp0 = R[n]; R[n] += rm; tmp1 = R[n] < tmp0; q = q ? tmp1 : !tmp1; }
    } else {
        if (!mm) { tmp0 = R[n]; R[n] += rm; tmp1 = R[n] < tmp0; q = q ? !tmp1 : tmp1; }
        else     { tmp0 = R[n]; R[n] -= rm; tmp1 = R[n] > tmp0; q = q ? tmp1 : !tmp1; }
    }
    c->sr = (c->sr & ~SH2_Q) | (q ? SH2_Q : 0);
    T_SET(q == mm);
}

static void mac_l(sh2_t *c, int n, int m)
{
    int64_t a = (int32_t)rd32(c, R[n]); R[n] += 4;
    int64_t b = (int32_t)rd32(c, R[m]); R[m] += 4;
    int64_t acc = (int64_t)((uint64_t)c->mach << 32 | c->macl);
    int64_t res = acc + a * b;
    if (c->sr & SH2_S) {          /* 48-bit saturation */
        const int64_t mx = 0x00007FFFFFFFFFFFll, mn = -0x0000800000000000ll;
        if (res > mx) res = mx;
        if (res < mn) res = mn;
    }
    c->mach = (uint32_t)((uint64_t)res >> 32);
    c->macl = (uint32_t)res;
    c->cycles += 2;
}

static void mac_w(sh2_t *c, int n, int m)
{
    int32_t a = (int16_t)rd16(c, R[n]); R[n] += 2;
    int32_t b = (int16_t)rd16(c, R[m]); R[m] += 2;
    int64_t prod = (int64_t)a * b;
    if (c->sr & SH2_S) {          /* 32-bit saturating accumulate into MACL, MACH bit0 = overflow */
        int64_t res = (int64_t)(int32_t)c->macl + prod;
        if (res > INT32_MAX) { res = INT32_MAX; c->mach |= 1; }
        else if (res < INT32_MIN) { res = INT32_MIN; c->mach |= 1; }
        c->macl = (uint32_t)res;
    } else {
        int64_t acc = (int64_t)((uint64_t)c->mach << 32 | c->macl);
        int64_t res = acc + prod;
        c->mach = (uint32_t)((uint64_t)res >> 32);
        c->macl = (uint32_t)res;
    }
    c->cycles += 2;
}

static void illegal(sh2_t *c, uint16_t op, uint32_t pc, int in_delay)
{
    if (!c->illegal)
        fprintf(stderr, "%s: illegal opcode %04x at %08x%s\n", c->name, op, pc, in_delay ? " (delay slot)" : "");
    c->illegal = 1;
    c->pc = pc;
    sh2_exception(c, in_delay ? 6 : 4, -1);
}

static inline __attribute__((always_inline)) void sh2_exec_body(sh2_t *c, uint16_t op, uint32_t pc, int in_delay)
{
    const int n = (op >> 8) & 0xF, m = (op >> 4) & 0xF;
    uint32_t t;
    c->cycles += 1;

    switch (op >> 12) {
    case 0x0:
        switch (op & 0xF) {
        case 0x2:
            switch (m) {
            case 0: R[n] = c->sr; break;
            case 1: R[n] = c->gbr; break;
            case 2: R[n] = c->vbr; break;
            default: illegal(c, op, pc, in_delay); return;
            }
            break;
        case 0x3:
            if (in_delay) { illegal(c, op, pc, in_delay); return; }
            if (m == 0) { c->pr = pc + 4; delay_branch(c, pc, pc + 4 + R[n]); return; }     /* BSRF */
            if (m == 2) { delay_branch(c, pc, pc + 4 + R[n]); return; }                     /* BRAF */
            illegal(c, op, pc, in_delay); return;
        case 0x4: wr8(c, R[0] + R[n], (uint8_t)R[m]); break;
        case 0x5: wr16(c, R[0] + R[n], (uint16_t)R[m]); break;
        case 0x6: wr32(c, R[0] + R[n], R[m]); break;
        case 0x7: c->macl = R[n] * R[m]; c->cycles += 1; break;
        case 0x8:
            if (op == 0x0008) T_SET(0);
            else if (op == 0x0018) T_SET(1);
            else if (op == 0x0028) { c->mach = c->macl = 0; }
            else { illegal(c, op, pc, in_delay); return; }
            break;
        case 0x9:
            if (op == 0x0009) break;
            if (op == 0x0019) { c->sr &= ~(SH2_M | SH2_Q | SH2_T); break; }
            if (m == 2) { R[n] = T_GET() ? 1 : 0; break; }
            illegal(c, op, pc, in_delay); return;
        case 0xA:
            switch (m) {
            case 0: R[n] = c->mach; break;
            case 1: R[n] = c->macl; break;
            case 2: R[n] = c->pr; break;
            default: illegal(c, op, pc, in_delay); return;
            }
            break;
        case 0xB:
            if (op == 0x000B) { if (in_delay) { illegal(c, op, pc, 1); return; } delay_branch(c, pc, c->pr); return; }
            if (op == 0x001B) { c->sleeping = 1; c->pc = pc + 2; c->cycles += 2; return; }
            if (op == 0x002B) {
                if (in_delay) { illegal(c, op, pc, 1); return; }
                uint32_t npc = rd32(c, R[15]); R[15] += 4;
                c->sr = rd32(c, R[15]) & 0x3F3; R[15] += 4;
                c->cycles += 3;
                delay_branch(c, pc, npc);
                return;
            }
            illegal(c, op, pc, in_delay); return;
        case 0xC: R[n] = (uint32_t)(int8_t)rd8(c, R[0] + R[m]); break;
        case 0xD: R[n] = (uint32_t)(int16_t)rd16(c, R[0] + R[m]); break;
        case 0xE: R[n] = rd32(c, R[0] + R[m]); break;
        case 0xF: mac_l(c, n, m); break;
        default: illegal(c, op, pc, in_delay); return;
        }
        break;

    case 0x1: wr32(c, R[n] + (uint32_t)(op & 0xF) * 4, R[m]); break;

    case 0x2:
        switch (op & 0xF) {
        case 0x0: wr8(c, R[n], (uint8_t)R[m]); break;
        case 0x1: wr16(c, R[n], (uint16_t)R[m]); break;
        case 0x2: wr32(c, R[n], R[m]); break;
        case 0x4: wr8(c, R[n] - 1, (uint8_t)R[m]); R[n] -= 1; break;
        case 0x5: wr16(c, R[n] - 2, (uint16_t)R[m]); R[n] -= 2; break;
        case 0x6: wr32(c, R[n] - 4, R[m]); R[n] -= 4; break;
        case 0x7: {
            uint32_t q = R[n] >> 31, mm = R[m] >> 31;
            c->sr = (c->sr & ~(SH2_Q | SH2_M)) | (q ? SH2_Q : 0) | (mm ? SH2_M : 0);
            T_SET(q != mm);
            break;
        }
        case 0x8: T_SET((R[n] & R[m]) == 0); break;
        case 0x9: R[n] &= R[m]; break;
        case 0xA: R[n] ^= R[m]; break;
        case 0xB: R[n] |= R[m]; break;
        case 0xC:
            t = R[n] ^ R[m];
            T_SET(!(t & 0xFF000000u) || !(t & 0xFF0000u) || !(t & 0xFF00u) || !(t & 0xFFu));
            break;
        case 0xD: R[n] = (R[n] >> 16) | (R[m] << 16); break;
        case 0xE: c->macl = (uint32_t)(uint16_t)R[n] * (uint16_t)R[m]; break;
        case 0xF: c->macl = (uint32_t)((int32_t)(int16_t)R[n] * (int16_t)R[m]); break;
        default: illegal(c, op, pc, in_delay); return;
        }
        break;

    case 0x3:
        switch (op & 0xF) {
        case 0x0: T_SET(R[n] == R[m]); break;
        case 0x2: T_SET(R[n] >= R[m]); break;
        case 0x3: T_SET((int32_t)R[n] >= (int32_t)R[m]); break;
        case 0x4: div1(c, n, m); break;
        case 0x5: {
            uint64_t r = (uint64_t)R[n] * R[m];
            c->mach = (uint32_t)(r >> 32); c->macl = (uint32_t)r; c->cycles += 1;
            break;
        }
        case 0x6: T_SET(R[n] > R[m]); break;
        case 0x7: T_SET((int32_t)R[n] > (int32_t)R[m]); break;
        case 0x8: R[n] -= R[m]; break;
        case 0xA: {
            uint32_t tmp1 = R[n] - R[m], tmp0 = R[n];
            R[n] = tmp1 - (T_GET() ? 1 : 0);
            T_SET(tmp0 < tmp1 || tmp1 < R[n]);
            break;
        }
        case 0xB: {
            int32_t a = (int32_t)R[n], b = (int32_t)R[m];
            int32_t r = (int32_t)((uint32_t)a - (uint32_t)b);
            T_SET(((a ^ b) & (a ^ r)) < 0);
            R[n] = (uint32_t)r;
            break;
        }
        case 0xC: R[n] += R[m]; break;
        case 0xD: {
            int64_t r = (int64_t)(int32_t)R[n] * (int32_t)R[m];
            c->mach = (uint32_t)((uint64_t)r >> 32); c->macl = (uint32_t)r; c->cycles += 1;
            break;
        }
        case 0xE: {
            uint32_t tmp1 = R[n] + R[m], tmp0 = R[n];
            R[n] = tmp1 + (T_GET() ? 1 : 0);
            T_SET(tmp0 > tmp1 || tmp1 > R[n]);
            break;
        }
        case 0xF: {
            int32_t a = (int32_t)R[n], b = (int32_t)R[m];
            int32_t r = (int32_t)((uint32_t)a + (uint32_t)b);
            T_SET((~(a ^ b) & (a ^ r)) < 0);
            R[n] = (uint32_t)r;
            break;
        }
        default: illegal(c, op, pc, in_delay); return;
        }
        break;

    case 0x4:
        switch (op & 0xFF) {
        case 0x00: T_SET(R[n] >> 31); R[n] <<= 1; break;                              /* SHLL */
        case 0x01: T_SET(R[n] & 1); R[n] >>= 1; break;                                 /* SHLR */
        case 0x02: R[n] -= 4; wr32(c, R[n], c->mach); break;
        case 0x03: R[n] -= 4; wr32(c, R[n], c->sr); c->cycles += 1; break;
        case 0x04: T_SET(R[n] >> 31); R[n] = (R[n] << 1) | (R[n] >> 31); break;       /* ROTL */
        case 0x05: T_SET(R[n] & 1); R[n] = (R[n] >> 1) | (R[n] << 31); break;         /* ROTR */
        case 0x06: c->mach = rd32(c, R[n]); R[n] += 4; break;
        case 0x07: c->sr = rd32(c, R[n]) & 0x3F3; R[n] += 4; c->cycles += 2; break;
        case 0x08: R[n] <<= 2; break;
        case 0x09: R[n] >>= 2; break;
        case 0x0A: c->mach = R[n]; break;
        case 0x0B:
            if (in_delay) { illegal(c, op, pc, 1); return; }
            c->pr = pc + 4; delay_branch(c, pc, R[n]); return;                         /* JSR */
        case 0x0E: c->sr = R[n] & 0x3F3; break;
        case 0x10: R[n] -= 1; T_SET(R[n] == 0); break;                                 /* DT */
        case 0x11: T_SET((int32_t)R[n] >= 0); break;                                   /* CMP/PZ */
        case 0x12: R[n] -= 4; wr32(c, R[n], c->macl); break;
        case 0x13: R[n] -= 4; wr32(c, R[n], c->gbr); c->cycles += 1; break;
        case 0x15: T_SET((int32_t)R[n] > 0); break;                                    /* CMP/PL */
        case 0x16: c->macl = rd32(c, R[n]); R[n] += 4; break;
        case 0x17: c->gbr = rd32(c, R[n]); R[n] += 4; c->cycles += 2; break;
        case 0x18: R[n] <<= 8; break;
        case 0x19: R[n] >>= 8; break;
        case 0x1A: c->macl = R[n]; break;
        case 0x1B: {                                                                    /* TAS.B */
            uint8_t v = rd8(c, R[n]);
            T_SET(v == 0);
            wr8(c, R[n], v | 0x80);
            c->cycles += 3;
            break;
        }
        case 0x1E: c->gbr = R[n]; break;
        case 0x20: T_SET(R[n] >> 31); R[n] <<= 1; break;                              /* SHAL */
        case 0x21: T_SET(R[n] & 1); R[n] = (uint32_t)((int32_t)R[n] >> 1); break;     /* SHAR */
        case 0x22: R[n] -= 4; wr32(c, R[n], c->pr); break;
        case 0x23: R[n] -= 4; wr32(c, R[n], c->vbr); c->cycles += 1; break;
        case 0x24: { uint32_t tb = T_GET() ? 1 : 0; T_SET(R[n] >> 31); R[n] = (R[n] << 1) | tb; break; }     /* ROTCL */
        case 0x25: { uint32_t tb = T_GET() ? 1u << 31 : 0; T_SET(R[n] & 1); R[n] = (R[n] >> 1) | tb; break; } /* ROTCR */
        case 0x26: c->pr = rd32(c, R[n]); R[n] += 4; break;
        case 0x27: c->vbr = rd32(c, R[n]); R[n] += 4; c->cycles += 2; break;
        case 0x28: R[n] <<= 16; break;
        case 0x29: R[n] >>= 16; break;
        case 0x2A: c->pr = R[n]; break;
        case 0x2B:
            if (in_delay) { illegal(c, op, pc, 1); return; }
            delay_branch(c, pc, R[n]); return;                                         /* JMP */
        case 0x2E: c->vbr = R[n]; break;
        default:
            if ((op & 0xF) == 0xF) { mac_w(c, n, m); break; }
            illegal(c, op, pc, in_delay); return;
        }
        break;

    case 0x5: R[n] = rd32(c, R[m] + (uint32_t)(op & 0xF) * 4); break;

    case 0x6:
        switch (op & 0xF) {
        case 0x0: R[n] = (uint32_t)(int8_t)rd8(c, R[m]); break;
        case 0x1: R[n] = (uint32_t)(int16_t)rd16(c, R[m]); break;
        case 0x2: R[n] = rd32(c, R[m]); break;
        case 0x3: R[n] = R[m]; break;
        case 0x4: t = (uint32_t)(int8_t)rd8(c, R[m]); if (n != m) R[m] += 1; R[n] = t; break;
        case 0x5: t = (uint32_t)(int16_t)rd16(c, R[m]); if (n != m) R[m] += 2; R[n] = t; break;
        case 0x6: t = rd32(c, R[m]); if (n != m) R[m] += 4; R[n] = t; break;
        case 0x7: R[n] = ~R[m]; break;
        case 0x8: R[n] = (R[m] & 0xFFFF0000u) | ((R[m] & 0xFF) << 8) | ((R[m] >> 8) & 0xFF); break;
        case 0x9: R[n] = (R[m] >> 16) | (R[m] << 16); break;
        case 0xA: {
            uint32_t tmp = 0 - R[m];
            R[n] = tmp - (T_GET() ? 1 : 0);
            T_SET(0 < tmp || tmp < R[n]);
            break;
        }
        case 0xB: R[n] = 0 - R[m]; break;
        case 0xC: R[n] = R[m] & 0xFF; break;
        case 0xD: R[n] = R[m] & 0xFFFF; break;
        case 0xE: R[n] = (uint32_t)(int8_t)R[m]; break;
        case 0xF: R[n] = (uint32_t)(int16_t)R[m]; break;
        }
        break;

    case 0x7: R[n] += (uint32_t)(int8_t)(op & 0xFF); break;

    case 0x8: {
        const uint32_t d8 = op & 0xFF, d4 = op & 0xF;
        switch (n) {
        case 0x0: wr8(c, R[m] + d4, (uint8_t)R[0]); break;
        case 0x1: wr16(c, R[m] + d4 * 2, (uint16_t)R[0]); break;
        case 0x4: R[0] = (uint32_t)(int8_t)rd8(c, R[m] + d4); break;
        case 0x5: R[0] = (uint32_t)(int16_t)rd16(c, R[m] + d4 * 2); break;
        case 0x8: T_SET(R[0] == (uint32_t)(int8_t)d8); break;
        case 0x9: if (T_GET()) { c->pc = pc + 4 + (uint32_t)((int8_t)d8 * 2); c->cycles += 2; return; } break;  /* BT */
        case 0xB: if (!T_GET()) { c->pc = pc + 4 + (uint32_t)((int8_t)d8 * 2); c->cycles += 2; return; } break; /* BF */
        case 0xD:                                                                       /* BT/S */
            if (in_delay) { illegal(c, op, pc, 1); return; }
            if (T_GET()) { delay_branch(c, pc, pc + 4 + (uint32_t)((int8_t)d8 * 2)); return; }
            break;
        case 0xF:                                                                       /* BF/S */
            if (in_delay) { illegal(c, op, pc, 1); return; }
            if (!T_GET()) { delay_branch(c, pc, pc + 4 + (uint32_t)((int8_t)d8 * 2)); return; }
            break;
        default: illegal(c, op, pc, in_delay); return;
        }
        break;
    }

    case 0x9: R[n] = (uint32_t)(int16_t)rd16(c, pc + 4 + (uint32_t)(op & 0xFF) * 2); break;

    case 0xA: {                                                                         /* BRA */
        if (in_delay) { illegal(c, op, pc, 1); return; }
        int32_t d = (int32_t)((uint32_t)(op & 0xFFF) << 20) >> 19;
        delay_branch(c, pc, pc + 4 + (uint32_t)d);
        return;
    }
    case 0xB: {                                                                         /* BSR */
        if (in_delay) { illegal(c, op, pc, 1); return; }
        int32_t d = (int32_t)((uint32_t)(op & 0xFFF) << 20) >> 19;
        c->pr = pc + 4;
        delay_branch(c, pc, pc + 4 + (uint32_t)d);
        return;
    }

    case 0xC: {
        const uint32_t d = op & 0xFF;
        switch (n) {
        case 0x0: wr8(c, c->gbr + d, (uint8_t)R[0]); break;
        case 0x1: wr16(c, c->gbr + d * 2, (uint16_t)R[0]); break;
        case 0x2: wr32(c, c->gbr + d * 4, R[0]); break;
        case 0x3:                                                                       /* TRAPA */
            if (in_delay) { illegal(c, op, pc, 1); return; }
            c->pc = pc + 2;
            sh2_exception(c, (int)d, -1);
            c->cycles -= 5;
            return;
        case 0x4: R[0] = (uint32_t)(int8_t)rd8(c, c->gbr + d); break;
        case 0x5: R[0] = (uint32_t)(int16_t)rd16(c, c->gbr + d * 2); break;
        case 0x6: R[0] = rd32(c, c->gbr + d * 4); break;
        case 0x7: R[0] = ((pc + 4) & ~3u) + d * 4; break;                               /* MOVA */
        case 0x8: T_SET((R[0] & d) == 0); break;
        case 0x9: R[0] &= d; break;
        case 0xA: R[0] ^= d; break;
        case 0xB: R[0] |= d; break;
        case 0xC: T_SET((rd8(c, c->gbr + R[0]) & d) == 0); c->cycles += 2; break;
        case 0xD: wr8(c, c->gbr + R[0], (uint8_t)(rd8(c, c->gbr + R[0]) & d)); c->cycles += 2; break;
        case 0xE: wr8(c, c->gbr + R[0], (uint8_t)(rd8(c, c->gbr + R[0]) ^ d)); c->cycles += 2; break;
        case 0xF: wr8(c, c->gbr + R[0], (uint8_t)(rd8(c, c->gbr + R[0]) | d)); c->cycles += 2; break;
        }
        break;
    }

    case 0xD: R[n] = rd32(c, ((pc + 4) & ~3u) + (uint32_t)(op & 0xFF) * 4); break;
    case 0xE: R[n] = (uint32_t)(int8_t)(op & 0xFF); break;

    case 0xF:
        if ((op & 0xFF00) == 0xFF00 && !in_delay && c->bus.hle) {
            c->pc = pc;
            if (!c->bus.hle(c->bus.ctx, c, op & 0xFF))
                c->pc = c->pr;               /* HLE routine returns like a leaf function */
            return;
        }
        illegal(c, op, pc, in_delay);
        return;
    }
    if (!in_delay) c->pc = pc + 2;
}

static __attribute__((noinline, unused)) void exec(sh2_t *c, uint16_t op, uint32_t pc, int in_delay)
{
    sh2_exec_body(c, op, pc, in_delay);
}

#endif
