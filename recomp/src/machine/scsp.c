/* FireHearth recomp: SCSP control side and the sound 68000.
 *
 * The 68000 (Musashi) runs the game's own driver (SDDRVS.BIN) from sound RAM. The SCSP:
 * register file, timers A/B/C, the 68K and main-CPU interrupt controllers, 32 PCM/FM slots
 * with envelopes, direct-out mixing, the effect DSP and the CD-DA input. */
#include "saturn.h"
#include "m68k.h"

#include <string.h>
#include <stdio.h>
#include <stdlib.h>

static saturn_t *g_sat;         /* Musashi uses global callbacks; there is one machine */

#define SR(off) (s->scsp.regs[((off) & 0xFFF) >> 1])

enum { R_TIMA = 0x418, R_TIMB = 0x41A, R_TIMC = 0x41C, R_SCIEB = 0x41E, R_SCIPD = 0x420, R_SCIRE = 0x422,
       R_SCILV0 = 0x424, R_SCILV1 = 0x426, R_SCILV2 = 0x428, R_MCIEB = 0x42A, R_MCIPD = 0x42C, R_MCIRE = 0x42E };

static void key_on_off(saturn_t *s);

static void update_68k_irq(saturn_t *s)
{
    scsp_t *p = &s->scsp;
    uint16_t pend = p->scipd & p->scieb;
    int level = 0;
    for (int b = 10; b >= 0; b--) {
        if (!(pend >> b & 1)) continue;
        int bb = b > 7 ? 7 : b;                         /* bits 8-10 share the bit-7 level */
        int l = ((p->scilv[0] >> bb) & 1) | ((p->scilv[1] >> bb) & 1) << 1 | ((p->scilv[2] >> bb) & 1) << 2;
        if (l > level) level = l;
    }
    if (p->m68k_on) m68k_set_irq((unsigned)level);
}

static void update_main_irq(saturn_t *s)
{
    scsp_t *p = &s->scsp;
    if (p->mcipd & p->mcieb) scu_raise(s, SCU_SOUND);
}

static void raise_sound(saturn_t *s, int bit)
{
    s->scsp.scipd |= (uint16_t)(1u << bit);
    s->scsp.mcipd |= (uint16_t)(1u << bit);
    update_68k_irq(s);
    if (s->scsp.mcieb >> bit & 1) update_main_irq(s);
}

void scsp_reset(saturn_t *s)
{
    scsp_t *p = &s->scsp;
    memset(p, 0, sizeof *p);
    g_sat = s;
    m68k_init();
    m68k_set_cpu_type(M68K_CPU_TYPE_68000);
}

void scsp_set_68k(saturn_t *s, int on)
{
    scsp_t *p = &s->scsp;
    if (on && !p->m68k_on) {
        p->m68k_on = 1;
        m68k_pulse_reset();
    } else if (!on) {
        p->m68k_on = 0;
    }
}

uint16_t scsp_reg_read(saturn_t *s, uint32_t off)
{
    scsp_t *p = &s->scsp;
    off &= 0xFFE;
    switch (off) {
    case R_SCIEB: return p->scieb;
    case R_SCIPD: return p->scipd;
    case R_SCILV0: return p->scilv[0];
    case R_SCILV1: return p->scilv[1];
    case R_SCILV2: return p->scilv[2];
    case R_MCIEB: return p->mcieb;
    case R_MCIPD: return p->mcipd;
    case R_TIMA: return (uint16_t)((SR(R_TIMA) & 0x700) | (p->timer_count[0] & 0xFF));
    case R_TIMB: return (uint16_t)((SR(R_TIMB) & 0x700) | (p->timer_count[1] & 0xFF));
    case R_TIMC: return (uint16_t)((SR(R_TIMC) & 0x700) | (p->timer_count[2] & 0xFF));
    case 0x408: {                                       /* slot monitor: MSLC, CA, SGC/EG */
        int n = SR(0x408) >> 11;
        uint16_t v = SR(0x408) & 0xF800;
        if (p->slot[n].playing)
            v |= (uint16_t)(((p->slot[n].pos >> 28) & 0xF) << 7 | p->slot[n].eg_state << 5 | p->slot[n].att >> 5);
        else v |= 0x7F;                                 /* release, silent */
        return v;
    }
    default: return SR(off);
    }
}

static int g_dsp_dirty = 1;

void scsp_reg_write(saturn_t *s, uint32_t off, uint16_t v, uint16_t mask)
{
    scsp_t *p = &s->scsp;
    off &= 0xFFE;
    uint16_t old = SR(off);
    uint16_t nv = (uint16_t)((old & ~mask) | (v & mask));
    SR(off) = nv;
    if (off >= 0x800 && off < 0xC00) g_dsp_dirty = 1;
    if (off < 0x400 && (off & 0x1F) == 0 && (nv & 0x1000)) {    /* KYONEX */
        SR(off) = nv & (uint16_t)~0x1000;
        key_on_off(s);
        return;
    }
    switch (off) {
    case R_TIMA: if (mask & 0xFF) p->timer_count[0] = nv & 0xFF; break;
    case R_TIMB: if (mask & 0xFF) p->timer_count[1] = nv & 0xFF; break;
    case R_TIMC: if (mask & 0xFF) p->timer_count[2] = nv & 0xFF; break;
    case R_SCIEB: p->scieb = nv & 0x7FF; update_68k_irq(s); break;
    case R_SCIPD:
        if (v & mask & 0x20) { p->scipd |= 0x20; update_68k_irq(s); }       /* CPU-requested interrupt */
        break;
    case R_SCIRE: p->scipd &= (uint16_t)~(v & mask); update_68k_irq(s); break;
    case R_SCILV0: p->scilv[0] = nv; update_68k_irq(s); break;
    case R_SCILV1: p->scilv[1] = nv; update_68k_irq(s); break;
    case R_SCILV2: p->scilv[2] = nv; update_68k_irq(s); break;
    case R_MCIEB: p->mcieb = nv & 0x7FF; update_main_irq(s); break;
    case R_MCIPD:
        if (v & mask & 0x20) { p->mcipd |= 0x20; update_main_irq(s); }
        break;
    case R_MCIRE: p->mcipd &= (uint16_t)~(v & mask); break;
    default: break;
    }
}

/* ----------------------------------------------------------- slots
 *
 * Per slot (registers at slot*0x20):
 *   +00 KYONEX KYONB SBCTL SSCTL LPCTL PCM8B SA[19:16]   +02 SA[15:0]   +04 LSA   +06 LEA
 *   +08 D2R D1R EGHOLD AR    +0A LPSLNK KRS DL RR    +0C STWINH SDIR TL    +0E MDL MDXSL MDYSL
 *   +10 OCT FNS              +12 LFORE LFOF PLFOWS PLFOS ALFOWS ALFOS
 *   +14 ISEL IMXL            +16 DISDL DIPAN EFSDL EFPAN
 * Levels are attenuations: 64 units = 6 dB, so linear gain = 2^(-units / 64). The envelope
 * is 10 bits (0x3FF = silent); TL adds 4 units per step (0.375 dB). */

enum { EG_ATTACK, EG_DECAY1, EG_DECAY2, EG_RELEASE };

#define SLOT(n, r) SR((n) * 0x20 + (r))

static int32_t gain_q16[1024];  /* 2^(-u/64) in 16.16 for u = 0..1023 */
static uint32_t eg_inc_lut[64];
static int tables_ready;

static void make_tables(void)
{
    if (tables_ready) return;
    for (int u = 0; u < 1024; u++) {
        double g = 1.0;
        for (int k = 0; k < u / 64; k++) g *= 0.5;
        /* 2^(-(u%64)/64) without libm: exp2 by a short series around 0 */
        double x = -(double)(u % 64) / 64.0 * 0.69314718055994530942, t = 1.0, e = 1.0;
        for (int i = 1; i < 12; i++) { t *= x / i; e += t; }
        gain_q16[u] = (int32_t)(g * e * 65536.0 + 0.5);
    }
    eg_inc_lut[0] = 0;
    for (int rate = 1; rate < 64; rate++) {
        uint64_t base = (uint64_t)(4 + (rate & 3)) << 14;
        int sh = (rate >> 2) - 11;
        eg_inc_lut[rate] = (uint32_t)(sh >= 0 ? base << sh : base >> -sh);
    }
    tables_ready = 1;
}

static inline int oct_of(uint16_t pitch) { int o = (pitch >> 11) & 0xF; return o & 8 ? o - 16 : o; }

/* Effective envelope rate 0..63 from a 5-bit rate and key rate scaling. */
static inline int eg_rate(int r, uint16_t pitch, int krs)
{
    if (r == 0) return 0;
    int rate = r * 2;
    if (krs != 0xF) rate += krs + 2 * oct_of(pitch) + ((pitch >> 9) & 1);
    if (rate < 0) rate = 0;
    return rate > 63 ? 63 : rate;
}

static inline uint32_t eg_inc(int rate) { return eg_inc_lut[rate]; }

static void key_on_off(saturn_t *s)
{
    scsp_t *p = &s->scsp;
    for (int n = 0; n < 32; n++) {
        uint16_t r0 = SLOT(n, 0);
        int kb = (r0 >> 11) & 1;
        if (kb && !p->slot[n].keyed) {
            p->slot[n].keyed = 1;
            p->slot[n].playing = 1;
            p->slot[n].pos = 0;
            p->slot[n].dir = 1;
            p->slot[n].eg_frac = 0;
            if (SLOT(n, 0x08) & 0x20) { p->slot[n].att = 0; p->slot[n].eg_state = EG_DECAY1; }   /* EGHOLD */
            else { p->slot[n].att = 0x3FF; p->slot[n].eg_state = EG_ATTACK; }
        } else if (!kb && p->slot[n].keyed) {
            p->slot[n].keyed = 0;
            if (p->slot[n].playing) p->slot[n].eg_state = EG_RELEASE;
        }
    }
}

static inline int32_t read_sample(const uint8_t *ram, uint16_t r0, uint32_t sa, int32_t i)
{
    int32_t v;
    if (r0 & 0x10) {
        v = (int8_t)ram[(sa + (uint32_t)i) & 0x7FFFF] << 8;                  /* PCM8B */
    } else {
        uint32_t a = (sa + 2u * (uint32_t)i) & 0x7FFFE;
        v = (int16_t)(ram[a] << 8 | ram[a + 1]);
    }
    int sbctl = (r0 >> 9) & 3;                          /* bit 0 flips the magnitude, bit 1 the sign */
    if (__builtin_expect(sbctl != 0, 0)) {
        if (sbctl & 1) v ^= 0x7FFF;
        if (sbctl & 2) v ^= 0x8000;
        v = (int16_t)v;
    }
    return v;
}

static void eg_step(saturn_t *s, int n)
{
    scsp_t *p = &s->scsp;
    uint16_t pitch = SLOT(n, 0x10), r4 = SLOT(n, 0x08), r5 = SLOT(n, 0x0A);
    int krs = (r5 >> 10) & 0xF;
    int r;
    switch (p->slot[n].eg_state) {
    case EG_ATTACK: r = r4 & 0x1F; break;
    case EG_DECAY1: r = (r4 >> 6) & 0x1F; break;
    case EG_DECAY2: r = (r4 >> 11) & 0x1F; break;
    default: r = r5 & 0x1F; break;
    }
#if defined(__ANDROID__)
    p->slot[n].eg_frac += s->msh2.native_run ? eg_inc(eg_rate(r, pitch, krs)) : (eg_inc(eg_rate(r, pitch, krs)) << 1);
#elif defined(__aarch64__) || defined(__arm__)
    p->slot[n].eg_frac += eg_inc(eg_rate(r, pitch, krs)) << 1;
#else
    p->slot[n].eg_frac += eg_inc(eg_rate(r, pitch, krs));
#endif
    int steps = (int)(p->slot[n].eg_frac >> 16);
    p->slot[n].eg_frac &= 0xFFFF;
    int att = p->slot[n].att;
    if (p->slot[n].eg_state == EG_ATTACK) {
        if (r == 0x1F) att = 0;
        while (steps-- > 0 && att > 0) att -= (att >> 4) + 1;          /* exponential approach */
        if (att <= 0) { att = 0; if (!(r5 & 0x4000)) p->slot[n].eg_state = EG_DECAY1; }
    } else {
        att += steps;
        if (att > 0x3FF) att = 0x3FF;
        if (p->slot[n].eg_state == EG_DECAY1 && att >= (int)(((r5 >> 5) & 0x1F) << 5)) p->slot[n].eg_state = EG_DECAY2;
        if (p->slot[n].eg_state == EG_RELEASE && att >= 0x3FF) p->slot[n].playing = 0;
    }
    p->slot[n].att = att;
}

/* One slot, one sample: returns the slot output after envelope and TL (before panning). */
static int32_t slot_sample(saturn_t *s, int n)
{
    scsp_t *p = &s->scsp;
    uint16_t r0 = SLOT(n, 0), pitch = SLOT(n, 0x10), r7 = SLOT(n, 0x0E), r6 = SLOT(n, 0x0C);
    uint32_t sa = ((uint32_t)(r0 & 0xF) << 16 | SLOT(n, 0x02)) & 0x7FFFF;
    int32_t lsa = SLOT(n, 0x04), lea = SLOT(n, 0x06);
    int lpctl = (r0 >> 5) & 3;

    /* sample with FM: the stack offset moves the read position by up to +-2^(MDL-6) samples */
    int32_t idx = (int32_t)(p->slot[n].pos >> 16);
    int mdl = (r7 >> 12) & 0xF;
    if (mdl >= 5) {
        int x = (r7 >> 6) & 0x3F, y = r7 & 0x3F;
        int32_t m = (int32_t)p->stack[(p->stack_pos + (uint32_t)x) & 63] + p->stack[(p->stack_pos + (uint32_t)y) & 63];
        idx += m >> (16 - mdl + 1);
        if (idx < 0) idx = 0;
    }
    int ssctl = (r0 >> 7) & 3;
    int32_t v;
    if (__builtin_expect(ssctl == 0, 1)) {
        const uint8_t *ram = p->ram;
        int32_t idx1 = idx + 1 > lea ? (lpctl ? lsa : idx) : idx + 1;
        int32_t a = read_sample(ram, r0, sa, idx);
        int32_t b = read_sample(ram, r0, sa, idx1);
        int32_t f = (int32_t)(p->slot[n].pos & 0xFFFF);
        v = a + (int32_t)(((int64_t)(b - a) * f) >> 16);
    } else if (ssctl == 1) {
        v = (int16_t)(p->noise >> 8);
    } else v = 0;

    eg_step(s, n);
    int32_t out;
    if (r6 & 0x1000) {                                  /* SDIR: bypass EG and TL */
        out = v;
    } else {
        int units = p->slot[n].att + ((r6 & 0xFF) << 2);
        out = units >= 1024 ? 0 : (int32_t)(((int64_t)v * gain_q16[units]) >> 16);
    }

    /* advance the address */
    int oct = oct_of(pitch);
    uint32_t step = (uint32_t)(1024 + (pitch & 0x3FF)) << 6;
    step = oct >= 0 ? step << oct : step >> -oct;
#if defined(__ANDROID__)
    if (!s->msh2.native_run) step <<= 1;
#elif defined(__aarch64__) || defined(__arm__)
    step <<= 1;
#endif
    if (p->slot[n].dir > 0) {
        uint64_t pos = (uint64_t)p->slot[n].pos + (uint64_t)step;
        if ((int64_t)(pos >> 16) > (int64_t)lea) {
            switch (lpctl) {
            case 0:
                p->slot[n].playing = 0;
                p->slot[n].eg_state = EG_RELEASE;
                p->slot[n].att = 0x3FF;
                pos = (uint64_t)(uint32_t)lea << 16;
                break;
            case 1: {
                uint64_t len = (uint64_t)(uint32_t)(lea - lsa + 1) << 16;
                uint64_t end = (uint64_t)(uint32_t)(lea + 1) << 16;
                pos = ((uint64_t)(uint32_t)lsa << 16) + (len ? (pos - end) % len : 0);
                break;
            }
            case 2: p->slot[n].dir = -1; pos = (uint64_t)(uint32_t)lea << 16; break;   /* reverse: LEA back to LSA */
            default: p->slot[n].dir = -1; pos = (uint64_t)(uint32_t)lea << 16; break; /* alternate */
            }
        }
        if ((SLOT(n, 0x0A) & 0x4000) && p->slot[n].eg_state == EG_ATTACK && (int64_t)(pos >> 16) >= lsa) p->slot[n].eg_state = EG_DECAY1;
        p->slot[n].pos = (uint32_t)pos;
    } else {
        int32_t pos = (int32_t)p->slot[n].pos - (int32_t)step;
        if ((pos >> 16) < lsa) {
            if (lpctl == 3) { p->slot[n].dir = 1; pos = lsa << 16; }
            else pos = lea << 16;
        }
        p->slot[n].pos = (uint32_t)pos;
    }
    return out;
}
/* ----------------------------------------------------------- effect DSP
 *
 * 128 steps per sample, each a 64-bit word at 0x800 + 8*step:
 *   w0: TRA[14:8] TWT[7] TWA[6:0]
 *   w1: XSEL[15] YSEL[14:13] IRA[11:6] IWT[5] IWA[4:0]
 *   w2: TABLE[15] MWT[14] MRD[13] EWT[12] EWA[11:8] ADRL[7] FRCL[6] SHFT[5:4] YRL[3] NEGB[2]
 *       ZERO[1] BSEL[0]
 *   w3: NOFL[15] COEF[14:9] MASA[6:2] ADREB[1] NXADR[0]
 * COEF (0x700) are 13-bit signed in the upper bits, MADRS (0x780) word addresses. The ring
 * buffer in sound RAM starts at RBP << 13 bytes and holds 8K << RBL words; values are kept
 * there in a 16-bit float format (sign, 4-bit shift, 11-bit mantissa) unless NOFL. */

static int32_t sx(int32_t v, int bits) { return (int32_t)((uint32_t)v << (32 - bits)) >> (32 - bits); }

static inline uint16_t dsp_pack(int32_t v)
{
    v = sx(v, 24);
    uint32_t sign = (uint32_t)v >> 31;
    uint32_t m23 = (((uint32_t)v ^ (0u - sign)) & 0x7FFFFFu) << 9;
    int e = m23 ? __builtin_clz(m23) : 12;
    if (e > 12) e = 12;
    uint32_t mant = e < 12 ? (((uint32_t)v << e) >> 11) & 0x7FFu : ((uint32_t)v & 0x7FFu);
    return (uint16_t)(sign << 15 | (uint32_t)e << 11 | mant);
}

static inline int32_t dsp_unpack(uint16_t f)
{
    /* Word 0 unpacks to +0.5 on paper (float zero is 0x6000). Games clear the ring with 0 before
     * moving it there, and Yabause plays that as silence; doing the same avoids a loud DC thump. */
    if (f == 0) return 0;
    int sign = f >> 15, e = (f >> 11) & 0xF;
    uint32_t v = (uint32_t)(f & 0x7FF) << 11;
    if (e > 11) e = 11;
    else v |= (uint32_t)(sign ^ 1) << 22;               /* the implicit leading bit */
    v |= (uint32_t)sign << 23;
    return sx((int32_t)v, 24) >> e;
}

typedef struct {
    uint8_t tra, twa, ira, iwa, ewa, coef, masa, shft;
    uint8_t ysel, flags0, flags1;
} scsp_dsp_op_t;
/* flags0: b0=twt, b1=xsel, b2=iwt, b3=table, b4=mwt, b5=mrd, b6=ewt, b7=adrl
 * flags1: b0=frcl, b1=yrl, b2=negb, b3=zero, b4=bsel, b5=nofl, b6=adreb, b7=nxadr */
static scsp_dsp_op_t g_scsp_dsp_ops[128];
static uint16_t g_scsp_dsp_raw[512];
static int g_scsp_dsp_nops;

static void dsp_rebuild_cache(const scsp_t *p)
{
    const uint16_t *base = &p->regs[0x800 >> 1];
    memcpy(g_scsp_dsp_raw, base, sizeof g_scsp_dsp_raw);
    int n = 0;
    for (int step = 0; step < 128; step++) {
        const uint16_t *w = &base[step * 4];
        if (!(w[0] | w[1] | w[2] | w[3])) continue;
        scsp_dsp_op_t o;
        o.tra = (uint8_t)((w[0] >> 8) & 0x7F);
        o.twa = (uint8_t)(w[0] & 0x7F);
        o.ira = (uint8_t)((w[1] >> 6) & 0x3F);
        o.iwa = (uint8_t)(w[1] & 0x1F);
        o.ewa = (uint8_t)((w[2] >> 8) & 0xF);
        o.coef = (uint8_t)((w[3] >> 9) & 0x3F);
        o.masa = (uint8_t)((w[3] >> 2) & 0x1F);
        o.shft = (uint8_t)((w[2] >> 4) & 3);
        o.ysel = (uint8_t)((w[1] >> 13) & 3);
        o.flags0 = (uint8_t)(
            (((w[0] >> 7) & 1) << 0) | (((w[1] >> 15) & 1) << 1) |
            (((w[1] >> 5) & 1) << 2) | (((w[2] >> 15) & 1) << 3) |
            (((w[2] >> 14) & 1) << 4) | (((w[2] >> 13) & 1) << 5) |
            (((w[2] >> 12) & 1) << 6) | (((w[2] >> 7) & 1) << 7));
        o.flags1 = (uint8_t)(
            (((w[2] >> 6) & 1) << 0) | (((w[2] >> 3) & 1) << 1) |
            (((w[2] >> 2) & 1) << 2) | (((w[2] >> 1) & 1) << 3) |
            (((w[2] >> 0) & 1) << 4) | (((w[3] >> 15) & 1) << 5) |
            (((w[3] >> 1) & 1) << 6) | (((w[3] >> 0) & 1) << 7));
        g_scsp_dsp_ops[n++] = o;
    }
    g_scsp_dsp_nops = n;
    g_dsp_dirty = 0;
}

static void dsp_run(saturn_t *s)
{
    scsp_t *p = &s->scsp;
    if (g_scsp_dsp_nops <= 0) { memset(p->dsp.mixs, 0, sizeof p->dsp.mixs); return; }
    int32_t acc = 0, shifted = 0, x, y, b, inputs = 0, memval = 0, frc = 0, yreg = 0, adrs = 0;
    uint16_t rbreg = SR(0x402);
    uint32_t rbp = (uint32_t)(rbreg & 0x7F) << 12, rbl = 0x2000u << ((rbreg >> 7) & 3);   /* words */
    uint32_t dec = p->dsp.dec;
    const uint16_t *coefs = &p->regs[0x700 >> 1];
    const uint16_t *madrs = &p->regs[0x780 >> 1];
    uint8_t *ram = p->ram;
    memset(p->dsp.efreg, 0, sizeof p->dsp.efreg);
    for (int i = 0; i < g_scsp_dsp_nops; i++) {
        const scsp_dsp_op_t *o = &g_scsp_dsp_ops[i];
        const uint8_t f0 = o->flags0, f1 = o->flags1;

        /* the previous step's accumulator, shifted and limited */
        switch (o->shft) {
        case 0: shifted = acc > 0x7FFFFF ? 0x7FFFFF : acc < -0x800000 ? -0x800000 : acc; break;
        case 1: { int32_t a = acc * 2; shifted = a > 0x7FFFFF ? 0x7FFFFF : a < -0x800000 ? -0x800000 : a; break; }
        case 2: shifted = sx(acc * 2, 24); break;
        default: shifted = sx(acc, 24); break;
        }

        const int ira = o->ira;
        if (ira <= 0x1F) inputs = p->dsp.mems[ira];
        else if (ira <= 0x2F) inputs = sx(p->dsp.mixs[ira - 0x20], 20) << 4;
        else if (ira <= 0x31) inputs = sx(p->dsp.exts[ira - 0x30], 16) << 8;
        else inputs = 0;
        inputs = sx(inputs, 24);
        if (f0 & 0x04) p->dsp.mems[o->iwa] = memval;

        int32_t tval = p->dsp.temp[(o->tra + dec) & 0x7F];
        if (f1 & 0x08) b = 0;
        else {
            b = (f1 & 0x10) ? acc : tval;
            if (f1 & 0x04) b = -b;
        }
        x = (f0 & 0x02) ? inputs : tval;
        switch (o->ysel) {
        case 0: y = sx(frc, 13); break;
        case 1: y = sx((int16_t)coefs[o->coef] >> 3, 13); break;
        case 2: y = sx(yreg >> 11, 13); break;
        default: y = (yreg >> 4) & 0xFFF; break;
        }
        if (f1 & 0x02) yreg = inputs;

        if (f0 & 0x01) p->dsp.temp[(o->twa + dec) & 0x7F] = shifted;
        if (f1 & 0x01) frc = o->shft == 3 ? (shifted & 0xFFF) : ((shifted >> 11) & 0x1FFF);

        if (f0 & 0x30) {
            uint32_t addr = madrs[o->masa];
            if (!(f0 & 0x08)) addr += dec;
            if (f1 & 0x40) addr += (uint32_t)(adrs & 0xFFF);
            if (f1 & 0x80) addr++;
            if (!(f0 & 0x08)) addr &= rbl - 1;
            else addr &= 0xFFFF;
            uint32_t ba = ((addr + rbp) * 2) & 0x7FFFE;
            if (f0 & 0x20) {
                uint16_t v = (uint16_t)(ram[ba] << 8 | ram[ba + 1]);
                memval = (f1 & 0x20) ? sx(v, 16) << 8 : dsp_unpack(v);
            }
            if (f0 & 0x10) {
                uint16_t v = (f1 & 0x20) ? (uint16_t)(shifted >> 8) : dsp_pack(shifted);
                ram[ba] = (uint8_t)(v >> 8);
                ram[ba + 1] = (uint8_t)v;
            }
        }
        if (f0 & 0x80) adrs = o->shft == 3 ? (shifted >> 12) & 0xFFF : (inputs >> 16);
        if (f0 & 0x40) p->dsp.efreg[o->ewa] = (int16_t)(p->dsp.efreg[o->ewa] + (shifted >> 8));

        acc = (int32_t)(((int64_t)x * y) >> 12) + b;
        acc = sx(acc, 26);
    }
    p->dsp.dec = dec - 1;
    memset(p->dsp.mixs, 0, sizeof p->dsp.mixs);
}

/* Pan: DIPAN/EFPAN bits 3..0 attenuate one side in 3 dB steps (15 = off), bit 4 picks the side. */
static void pan_gains(int level, int pan, int32_t *gl, int32_t *gr)
{
    if (level == 0) { *gl = *gr = 0; return; }
    int units = (7 - level) * 64;                       /* send level: 6 dB per step */
    int side = (pan & 0xF) == 0xF ? 1024 : (pan & 0xF) * 32;
    int ul = units + ((pan & 0x10) ? 0 : side), ur = units + ((pan & 0x10) ? side : 0);
    *gl = ul >= 1024 ? 0 : gain_q16[ul];
    *gr = ur >= 1024 ? 0 : gain_q16[ur];
}

static void generate_sample(saturn_t *s)
{
    scsp_t *p = &s->scsp;
    int64_t l = 0, r = 0;
    p->noise = p->noise * 1103515245u + 12345u;
    for (int n = 0; n < 32; n++) {
        int32_t o = 0;
        if (p->slot[n].playing) {
            o = slot_sample(s, n);
            uint16_t r11 = SLOT(n, 0x16);
            int dlvl = (r11 >> 13) & 7;
            if (dlvl) {
                int32_t gl, gr;
                pan_gains(dlvl, (r11 >> 8) & 0x1F, &gl, &gr);
                l += ((int64_t)o * gl) >> 16;
                r += ((int64_t)o * gr) >> 16;
            }
            if (g_scsp_dsp_nops > 0) {
                uint16_t r10 = SLOT(n, 0x14);
                int imxl = r10 & 7;
                if (imxl) p->dsp.mixs[(r10 >> 3) & 0xF] += (o << 4) >> (7 - imxl);    /* 6 dB per step */
            }
        }
        p->slot[n].out = (int16_t)(o > 32767 ? 32767 : o < -32768 ? -32768 : o);
        p->stack[p->stack_pos & 63] = p->slot[n].out;
        p->stack_pos++;
    }
    /* CD-DA is the external input: into the DSP as EXTS0/1, and out through slots 16 (left)
     * and 17 (right) EFSDL/EFPAN */
    cdb_t *c = &s->cdb;
    p->dsp.exts[0] = p->dsp.exts[1] = 0;
    if (c->cdda_rd != c->cdda_wr) {
        p->dsp.exts[0] = c->cdda_ring[(c->cdda_rd & 8191) * 2];
        p->dsp.exts[1] = c->cdda_ring[(c->cdda_rd & 8191) * 2 + 1];
        c->cdda_rd++;
    }
    if (g_scsp_dsp_nops > 0) dsp_run(s);
    int ef_start = (g_scsp_dsp_nops <= 0) ? 16 : 0;
    for (int n = ef_start; n < 18; n++) {
        uint16_t e = SLOT(n, 0x16);
        int lvl = (e >> 5) & 7;
        if (!lvl) continue;
        int32_t v = n < 16 ? p->dsp.efreg[n] : p->dsp.exts[n - 16], gl, gr;
        pan_gains(lvl, e & 0x1F, &gl, &gr);
        l += ((int64_t)v * gl) >> 16;
        r += ((int64_t)v * gr) >> 16;
    }
    int mvol = SR(0x400) & 0xF;
    int32_t mg = mvol ? gain_q16[(15 - mvol) * 32] : 0;
    l = (l * mg) >> 16;
    r = (r * mg) >> 16;
    if (p->out_count < 8192) {
        p->out[p->out_count * 2] = (int16_t)(l > 32767 ? 32767 : l < -32768 ? -32768 : l);
        p->out[p->out_count * 2 + 1] = (int16_t)(r > 32767 ? 32767 : r < -32768 ? -32768 : r);
        p->out_count++;
    }
}

int scsp_take_samples(saturn_t *s, int16_t *dst, int max)
{
    scsp_t *p = &s->scsp;
    int n = (int)p->out_count < max ? (int)p->out_count : max;
    memcpy(dst, p->out, (size_t)n * 4);
    memmove(p->out, p->out + n * 2, (size_t)(p->out_count - (uint32_t)n) * 4);
    p->out_count -= (uint32_t)n;
    return n;
}

/* One scanline. The SCSP runs at 44.1 kHz from its own crystal and the 68000 at 256 clocks per
 * sample (11.2896 MHz); samples per line follow the SH-2 clock (26.8465 or 28.6364 MHz). */
void scsp_run_line(saturn_t *s)
{
    scsp_t *p = &s->scsp;
    make_tables();
    if (g_dsp_dirty || (s->line == 0 && memcmp(g_scsp_dsp_raw, &p->regs[0x800 >> 1], sizeof g_scsp_dsp_raw) != 0))
        dsp_rebuild_cache(p);
    uint64_t master = s->smpc.clock352 ? 28636360u : 26846591u;
    p->sample_frac += (uint32_t)(44100u * (uint32_t)s->cycles_per_line);
    int samples = 0;
    while (p->sample_frac >= master) { p->sample_frac -= (uint32_t)master; samples++; }
    for (int n = 0; n < samples; n++) {
        for (int t = 0; t < 3; t++) {
            int presc = (SR(R_TIMA + t * 2) >> 8) & 7;
            if (++p->timer_sub[t] >= (1 << presc)) {
                p->timer_sub[t] = 0;
                if (++p->timer_count[t] > 0xFF) {
                    p->timer_count[t] = 0;
                    raise_sound(s, 6 + t);
                }
            }
        }
        if (p->scieb & 0x400) { p->scipd |= 0x400; update_68k_irq(s); }
#if defined(__ANDROID__)
        /* Native AOT keeps full 44.1 kHz SCSP mixing; pure-interpreter CI builds (no FH_DISC)
         * use half-rate mixing (exact 44.1 kHz pitch/CD-DA cadence, half the SCSP CPU cost). */
        if (s->msh2.native_run || (p->out_count & 1) == 0 || p->out_count == 0) {
            generate_sample(s);
        } else {
            cdb_t *c = &s->cdb;
            if (c->cdda_rd != c->cdda_wr) c->cdda_rd++;
            if (p->out_count < 8192) {
                p->out[p->out_count * 2] = p->out[(p->out_count - 1) * 2];
                p->out[p->out_count * 2 + 1] = p->out[(p->out_count - 1) * 2 + 1];
                p->out_count++;
            }
        }
#elif defined(__aarch64__) || defined(__arm__)
        /* Half-rate mix (22.05 kHz -> 2x stereo hold to 44.1 kHz) on ARM handhelds:
         * exact 44.1 kHz pitch/timers/CD-DA cadence, half the SCSP slot+DSP CPU cost. */
        if ((p->out_count & 1) == 0 || p->out_count == 0) {
            generate_sample(s);
        } else {
            cdb_t *c = &s->cdb;
            if (c->cdda_rd != c->cdda_wr) c->cdda_rd++;
            if (p->out_count < 8192) {
                p->out[p->out_count * 2] = p->out[(p->out_count - 1) * 2];
                p->out[p->out_count * 2 + 1] = p->out[(p->out_count - 1) * 2 + 1];
                p->out_count++;
            }
        }
#else
        generate_sample(s);
#endif
    }
    if (p->m68k_on && samples > 0) {
#if defined(__ANDROID__)
        p->m68k_cycles += (s->msh2.native_run ? 256 : 128) * samples;
#elif defined(__aarch64__) || defined(__arm__)
        p->m68k_cycles += 128 * samples;
#else
        p->m68k_cycles += 256 * samples;
#endif
        int done = m68k_execute((int)p->m68k_cycles);
        p->m68k_cycles -= done;
    }
}

/* ----------------------------------------------------------- 68K bus */

static unsigned rd(unsigned a, int size)
{
    saturn_t *s = g_sat;
    a &= 0xFFFFFF;
    if (a < 0x100000) {
        a &= 0x7FFFF;
        const uint8_t *m = s->scsp.ram;
        if (size == 1) return m[a];
        if (size == 2) return (unsigned)(m[a] << 8 | m[(a + 1) & 0x7FFFF]);
        return (unsigned)m[a] << 24 | m[(a + 1) & 0x7FFFF] << 16 | m[(a + 2) & 0x7FFFF] << 8 | m[(a + 3) & 0x7FFFF];
    }
    if (a < 0x100EE4) {
        uint32_t off = a & 0xFFF;
        if (size == 1) { uint16_t w = scsp_reg_read(s, off & ~1u); return (off & 1) ? (w & 0xFF) : (w >> 8); }
        if (size == 2) return scsp_reg_read(s, off);
        return (unsigned)scsp_reg_read(s, off) << 16 | scsp_reg_read(s, off + 2);
    }
    return 0;
}

static void wr(unsigned a, unsigned v, int size)
{
    saturn_t *s = g_sat;
    a &= 0xFFFFFF;
    if (a < 0x100000) {
        a &= 0x7FFFF;
        uint8_t *m = s->scsp.ram;
        if (size == 1) m[a] = (uint8_t)v;
        else if (size == 2) { m[a] = (uint8_t)(v >> 8); m[(a + 1) & 0x7FFFF] = (uint8_t)v; }
        else { m[a] = (uint8_t)(v >> 24); m[(a + 1) & 0x7FFFF] = (uint8_t)(v >> 16); m[(a + 2) & 0x7FFFF] = (uint8_t)(v >> 8); m[(a + 3) & 0x7FFFF] = (uint8_t)v; }
        return;
    }
    if (a < 0x100EE4) {
        uint32_t off = a & 0xFFF;
        if (size == 1) scsp_reg_write(s, off & ~1u, (off & 1) ? (uint16_t)(v & 0xFF) : (uint16_t)(v << 8), (off & 1) ? 0x00FF : 0xFF00);
        else if (size == 2) scsp_reg_write(s, off, (uint16_t)v, 0xFFFF);
        else { scsp_reg_write(s, off, (uint16_t)(v >> 16), 0xFFFF); scsp_reg_write(s, off + 2, (uint16_t)v, 0xFFFF); }
    }
}

unsigned int m68k_read_memory_8(unsigned int a) { return rd(a, 1); }
unsigned int m68k_read_memory_16(unsigned int a) { return rd(a, 2); }
unsigned int m68k_read_memory_32(unsigned int a) { return rd(a, 4); }
void m68k_write_memory_8(unsigned int a, unsigned int v) { wr(a, v, 1); }
void m68k_write_memory_16(unsigned int a, unsigned int v) { wr(a, v, 2); }
void m68k_write_memory_32(unsigned int a, unsigned int v) { wr(a, v, 4); }
unsigned int m68k_read_disassembler_8(unsigned int a) { return rd(a, 1); }
unsigned int m68k_read_disassembler_16(unsigned int a) { return rd(a, 2); }
unsigned int m68k_read_disassembler_32(unsigned int a) { return rd(a, 4); }
