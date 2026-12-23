/* FireHearth recomp: SH-2 interpreter. See sh2.h. Written from the SH-1/SH-2 programming
 * manual's instruction descriptions; no emulator code was copied. */
#include "sh2_ops.h"

int64_t sh2_slice_until;
int sh2_irq_dirty;
int sh2_native_ran;

/* ---------------------------------------------------------------- on-chip */

static void frt_sync(sh2_t *c)
{
    static const int div[4] = { 8, 32, 128, 1 };
    int d = div[c->tcr & 3];
    if ((c->tcr & 3) == 3) {            /* external clock: not used on Saturn */
        c->frc_base_cycles = c->cycles;
        return;
    }
    int64_t ticks = (c->cycles - c->frc_base_cycles) / d;
    if (ticks <= 0) return;
    uint32_t old = c->frc;
    uint32_t nv = old + (uint32_t)ticks;
    const uint8_t flags = c->ftcsr;
    /* Output compare A/B flags (no interrupt modelling beyond the flag unless enabled). */
    if (old < c->ocra && nv >= c->ocra) { c->ftcsr |= 0x08; if (c->ftcsr & 1) nv = (nv - c->ocra) % (c->ocra + 1u); }
    if (old < c->ocrb && nv >= c->ocrb) c->ftcsr |= 0x04;
    if (nv > 0xFFFF) c->ftcsr |= 0x02;  /* overflow */
    c->frc = (uint16_t)nv;
    c->frc_base_cycles += ticks * d;
    if (c->ftcsr != flags) sh2_irq_dirty = 1;
}

void sh2_frt_input_capture(sh2_t *c)
{
    frt_sync(c);
    c->icr = c->frc;
    c->ftcsr |= 0x80;
    c->sleeping = 0;
    sh2_irq_dirty = 1;
}

static void divu_32(sh2_t *c)
{
    int32_t dvd = (int32_t)c->dvdnt, dvs = (int32_t)c->dvsr;
    if (dvs == 0 || (dvd == INT32_MIN && dvs == -1)) {
        c->dvcr |= 1;
        c->dvdntl = c->dvdnt = dvd < 0 ? 0x80000000u : 0x7FFFFFFFu;
        c->dvdnth = 0;
        return;
    }
    c->dvdntl = c->dvdnt = (uint32_t)(dvd / dvs);
    c->dvdnth = (uint32_t)(dvd % dvs);
}

static void divu_64(sh2_t *c)
{
    int64_t dvd = (int64_t)((uint64_t)c->dvdnth << 32 | c->dvdntl);
    int64_t dvs = (int32_t)c->dvsr;
    if (dvs == 0) {
        c->dvcr |= 1;
        c->dvdntl = c->dvdnt = dvd < 0 ? 0x80000000u : 0x7FFFFFFFu;
        return;
    }
    int64_t q = dvd / dvs, r = dvd % dvs;
    if (q > INT32_MAX || q < INT32_MIN) {
        c->dvcr |= 1;
        c->dvdntl = c->dvdnt = q < 0 ? 0x80000000u : 0x7FFFFFFFu;
        return;
    }
    c->dvdntl = c->dvdnt = (uint32_t)q;
    c->dvdnth = (uint32_t)r;
}

uint32_t sh2_onchip_read(sh2_t *c, uint32_t a, int size)
{
    uint32_t off = a & 0x1FF;
    switch (off) {
    case 0x010: return c->tier;                         /* FRT */
    case 0x011: return c->ftcsr;
    case 0x012: frt_sync(c); return size == 2 ? c->frc : (uint32_t)(c->frc >> 8);
    case 0x013: frt_sync(c); return c->frc & 0xFF;
    case 0x014: return c->ocra >> 8;
    case 0x015: return c->ocra & 0xFF;
    case 0x016: return c->tcr;
    case 0x017: return c->tocr;
    case 0x018: return size == 2 ? c->icr : (uint32_t)(c->icr >> 8);
    case 0x019: return c->icr & 0xFF;
    case 0x060: return size == 2 ? c->iprb : (uint32_t)(c->iprb >> 8);
    case 0x062: return c->vcra;
    case 0x064: return c->vcrb;
    case 0x066: return c->vcrc;
    case 0x068: return c->vcrd;
    case 0x0E0: return c->icr_intc;
    case 0x0E2: return c->ipra;
    case 0x0E4: return c->vcrwdt;
    case 0x100: case 0x120: return c->dvsr;
    case 0x104: case 0x124: return c->dvdnt;
    case 0x108: case 0x128: return c->dvcr;
    case 0x10C: case 0x12C: return c->vcrdiv;
    case 0x110: case 0x130: return c->dvdnth;
    case 0x114: case 0x134: return c->dvdntl;
    case 0x1E0: case 0x1E2: {                           /* BCR1: bit 15 tells the slave apart */
        uint32_t v = (uint32_t)(c->onchip[0x1E2] << 8 | c->onchip[0x1E3]) | (c->is_slave ? 0x8000u : 0);
        if (size == 4) return v;
        if (off == 0x1E0) return 0;
        return size == 2 ? v : v >> 8;
    }
    default: break;
    }
    if (size == 4) return (uint32_t)c->onchip[off] << 24 | c->onchip[off + 1] << 16 | c->onchip[off + 2] << 8 | c->onchip[off + 3];
    if (size == 2) return (uint32_t)(c->onchip[off] << 8 | c->onchip[off + 1]);
    return c->onchip[off];
}


/* On-chip DMAC (channels 0/1). Only auto-request mode is used by the game; the transfer is
 * done at once when the channel and DMAOR are enabled. */
static uint32_t oc32(sh2_t *c, uint32_t off)
{
    return (uint32_t)c->onchip[off] << 24 | c->onchip[off + 1] << 16 | c->onchip[off + 2] << 8 | c->onchip[off + 3];
}

static void oc32_set(sh2_t *c, uint32_t off, uint32_t v)
{
    c->onchip[off] = (uint8_t)(v >> 24); c->onchip[off + 1] = (uint8_t)(v >> 16);
    c->onchip[off + 2] = (uint8_t)(v >> 8); c->onchip[off + 3] = (uint8_t)v;
}


static void dmac_run(sh2_t *c)
{
    uint32_t dmaor = oc32(c, 0x1B0);
    if ((dmaor & 7) != 1) return;                       /* DME set, no NMIF/AE */
    for (int ch = 0; ch < 2; ch++) {
        uint32_t base = 0x180 + (uint32_t)ch * 0x10;
        uint32_t chcr = oc32(c, base + 0xC);
        if ((chcr & 3) != 1 || !(chcr & 0x200)) continue;   /* DE, !TE, auto request */
        uint32_t sar = oc32(c, base), dar = oc32(c, base + 4), tcr = oc32(c, base + 8) & 0xFFFFFF;
        if (!tcr) tcr = 0x1000000;
        int ts = (chcr >> 10) & 3;
        int unit = ts == 0 ? 1 : ts == 1 ? 2 : 4;
        int sm = (chcr >> 12) & 3, dm = (chcr >> 14) & 3;
        uint32_t n = ts == 3 ? tcr : tcr;               /* 16-byte units count longwords */
        for (uint32_t i = 0; i < n; i++) {
            uint32_t v = unit == 1 ? rd8(c, sar) : unit == 2 ? rd16(c, sar) : rd32(c, sar);
            if (unit == 1) wr8(c, dar, (uint8_t)v); else if (unit == 2) wr16(c, dar, (uint16_t)v); else wr32(c, dar, v);
            if (sm == 1) sar += (uint32_t)unit; else if (sm == 2) sar -= (uint32_t)unit;
            if (dm == 1) dar += (uint32_t)unit; else if (dm == 2) dar -= (uint32_t)unit;
        }
        c->cycles += (int64_t)n;
        oc32_set(c, base, sar); oc32_set(c, base + 4, dar); oc32_set(c, base + 8, 0);
        oc32_set(c, base + 0xC, chcr | 2);              /* TE */
        if (chcr & 4) { c->dma_irq |= 1u << ch; sh2_irq_dirty = 1; }
    }
}

void sh2_onchip_write(sh2_t *c, uint32_t a, uint32_t v, int size)
{
    uint32_t off = a & 0x1FF;
    sh2_irq_dirty = 1;          /* interrupt enables, priorities, vectors, flags */
    switch (off) {
    case 0x010: c->tier = (uint8_t)v; return;
    case 0x011: c->ftcsr = (uint8_t)((c->ftcsr & v & 0xFE) | (v & 1)); return;   /* flags clear by writing 0 */
    case 0x012:
        frt_sync(c);
        if (size == 2) c->frc = (uint16_t)v; else c->frc = (uint16_t)((c->frc & 0xFF) | (v & 0xFF) << 8);
        c->frc_base_cycles = c->cycles;
        return;
    case 0x013: frt_sync(c); c->frc = (uint16_t)((c->frc & 0xFF00) | (v & 0xFF)); return;
    case 0x014:
        if (c->tocr & 0x10) c->ocrb = (uint16_t)((c->ocrb & 0xFF) | (v & 0xFF) << 8);
        else c->ocra = (uint16_t)((c->ocra & 0xFF) | (v & 0xFF) << 8);
        return;
    case 0x015:
        if (c->tocr & 0x10) c->ocrb = (uint16_t)((c->ocrb & 0xFF00) | (v & 0xFF));
        else c->ocra = (uint16_t)((c->ocra & 0xFF00) | (v & 0xFF));
        return;
    case 0x016: frt_sync(c); c->tcr = (uint8_t)v; return;
    case 0x017: c->tocr = (uint8_t)v; return;
    case 0x060: if (size == 2) c->iprb = (uint16_t)v; else c->iprb = (uint16_t)((c->iprb & 0xFF) | (v & 0xFF) << 8); return;
    case 0x062: c->vcra = (uint16_t)v; return;
    case 0x064: c->vcrb = (uint16_t)v; return;
    case 0x066: c->vcrc = (uint16_t)v; return;
    case 0x068: c->vcrd = (uint16_t)v; return;
    case 0x0E0: c->icr_intc = (uint16_t)v; return;
    case 0x0E2: c->ipra = (uint16_t)v; return;
    case 0x0E4: c->vcrwdt = (uint16_t)v; return;
    case 0x100: case 0x120: c->dvsr = v; return;
    case 0x104: case 0x124: c->dvdnt = v; divu_32(c); return;
    case 0x108: case 0x128: c->dvcr = v; return;
    case 0x10C: case 0x12C: c->vcrdiv = v; return;
    case 0x110: case 0x130: c->dvdnth = v; return;
    case 0x114: case 0x134: c->dvdntl = v; divu_64(c); return;
    default: break;
    }
    if (size == 4) {
        c->onchip[off] = (uint8_t)(v >> 24); c->onchip[off + 1] = (uint8_t)(v >> 16);
        c->onchip[off + 2] = (uint8_t)(v >> 8); c->onchip[off + 3] = (uint8_t)v;
    } else if (size == 2) {
        c->onchip[off] = (uint8_t)(v >> 8); c->onchip[off + 1] = (uint8_t)v;
    } else {
        c->onchip[off] = (uint8_t)v;
    }
    if (off >= 0x18C && off <= 0x18F && !(c->onchip[0x18F] & 2)) c->dma_irq &= ~1u;
    if (off >= 0x19C && off <= 0x19F && !(c->onchip[0x19F] & 2)) c->dma_irq &= ~2u;
    if ((off >= 0x18C && off <= 0x18F) || (off >= 0x19C && off <= 0x19F) || (off >= 0x1B0 && off <= 0x1B3)) dmac_run(c);
}

/* ------------------------------------------------------------- exceptions */

void sh2_exception(sh2_t *c, int vector, int level)
{
    R[15] -= 4; wr32(c, R[15], c->sr);
    R[15] -= 4; wr32(c, R[15], c->pc);
    if (level >= 0) c->sr = (c->sr & ~0xF0u) | (uint32_t)(level << 4);
    c->pc = rd32(c, c->vbr + (uint32_t)vector * 4);
    c->cycles += 13;
    c->sleeping = 0;
}

/* Pending on-chip interrupt (FRT input capture / compare) as level<<8|vector, or 0. */
static int onchip_pending(sh2_t *c)
{
    int lvl = (c->iprb >> 8) & 0xF;
    if (!lvl) return 0;
    if ((c->ftcsr & 0x80) && (c->tier & 0x80)) return lvl << 8 | ((c->vcrc >> 8) & 0x7F);
    if ((c->ftcsr & 0x08) && (c->tier & 0x08)) return lvl << 8 | (c->vcrc & 0x7F);
    if ((c->ftcsr & 0x02) && (c->tier & 0x02)) return lvl << 8 | ((c->vcrd >> 8) & 0x7F);
    return 0;
}

static int dmac_pending(sh2_t *c)
{
    int lvl = (c->ipra >> 8) & 0xF;
    if (!lvl || !c->dma_irq) return 0;
    int ch = (c->dma_irq & 1) ? 0 : 1;
    return lvl << 8 | (c->onchip[0x1A3 + ch * 8] & 0x7F);
}

static int check_interrupts(sh2_t *c)
{
    int imask = (int)((c->sr >> 4) & 0xF);
    int on = (c->tier & 0x8A) ? onchip_pending(c) : 0;
    int dm = dmac_pending(c);
    if ((dm >> 8) > (on >> 8)) on = dm;
    int on_lvl = on >> 8;
    if (c->irl > imask && c->irl >= on_lvl) {
        int lvl = c->irl;
        int vec = c->bus.irq_ack(c->bus.ctx, c, lvl);
        if (vec < 0) return 0;
        sh2_exception(c, vec, lvl);
        return 1;
    }
    if (on_lvl > imask) {
        sh2_exception(c, on & 0x7F, on_lvl);
        return 1;
    }
    return 0;
}

static void exec_one(sh2_t *c)
{
    uint32_t pc = c->pc;
    uint16_t op = fetch(c, pc);
    if (c->entry_map && pc - c->entry_base < c->entry_len && pc != c->last_pc + 2)
        c->entry_map[(pc - c->entry_base) >> 1] = 1;
    c->last_pc = pc;
    c->interp_insns++;
    if (c->interp_probe) c->interp_probe(c->interp_probe_ctx, pc);
    if (c->trace) {
        char buf[64];
        sh2_disasm(pc, op, buf, sizeof buf);
        if (c->trace > 1)
            fprintf(stderr, "%s %08x: %04x %-24s r0=%08x r1=%08x r2=%08x r3=%08x r4=%08x r5=%08x sr=%03x\n", c->name, pc, op, buf,
                    c->r[0], c->r[1], c->r[2], c->r[3], c->r[4], c->r[5], c->sr);
        else
            fprintf(stderr, "%s %08x: %04x %s\n", c->name, pc, op, buf);
    }
    exec(c, op, pc, 0);
}

void sh2_step(sh2_t *c)
{
    if (check_interrupts(c)) return;
    if (c->sleeping) { c->cycles += 1; return; }
    exec_one(c);
}

int sh2_check_idle(sh2_t *c, uint32_t pc0, int64_t until)
{
    if (!c->wram_hi || (pc0 & 0x07F00000u) != 0x06000000u) return 0;
    const uint8_t *p = &c->wram_hi[pc0 & 0xFFFFEu];
    /* Pattern 1: pure WRAM-HI 4-insn poll loop:
     *   mov.l @(disp,pc), rN; mov.{b,w,l} @rN, r0; tst r0, r0; bf/bt -5
     * (e.g., 0x060284C0, 0x060284E6, 0x0602907E, 0x0602908A). */
    if ((p[0] & 0xF0u) == 0xD0u && p[2] == 0x60u && p[4] == 0x20u && p[5] == 0x08u &&
        (p[6] == 0x8Bu || p[6] == 0x89u) && p[7] == 0xFBu) {
        const uint32_t rn = p[0] & 0x0Fu;
        const uint32_t sz = p[3] & 0x0Fu;
        if (((uint32_t)(p[3] >> 4) == rn) && sz <= 2u) {
            const uint32_t lit = ((pc0 + 4u) & ~3u) + (uint32_t)p[1] * 4u;
            const uint8_t *lp = &c->wram_hi[lit & 0xFFFFCu];
            const uint32_t a = (uint32_t)lp[0] << 24 | (uint32_t)lp[1] << 16 |
                               (uint32_t)lp[2] << 8 | (uint32_t)lp[3];
            if ((a & 0x07F00000u) == 0x06000000u) {
                uint32_t val;
                if (sz == 0u) val = (uint32_t)(int32_t)(int8_t)c->wram_hi[a & 0xFFFFFu];
                else if (sz == 1u) {
                    const uint8_t *vp = &c->wram_hi[a & 0xFFFFEu];
                    val = (uint32_t)(int32_t)(int16_t)(vp[0] << 8 | vp[1]);
                } else {
                    const uint8_t *vp = &c->wram_hi[a & 0xFFFFCu];
                    val = (uint32_t)vp[0] << 24 | (uint32_t)vp[1] << 16 |
                          (uint32_t)vp[2] << 8 | (uint32_t)vp[3];
                }
                const int loop_if_nz = (p[6] == 0x8Bu);
                if (loop_if_nz ? (val != 0u) : (val == 0u)) {
                    c->r[rn] = a;
                    c->r[0] = val;
                    if (val == 0u) c->sr |= 1u; else c->sr &= ~1u;
                    c->cycles = until;
                    return 1;
                }
            }
        }
        return 0;
    }
    /* Patterns 2..5: dt-based SGL / Thunder Force V spin-wait loops. */
    if (p[3] != 0x10u || (p[2] != 0x44u && p[2] != 0x45u)) return 0;
    uint16_t op0 = (uint16_t)(p[0] << 8 | p[1]);
    uint16_t op2 = (uint16_t)(p[4] << 8 | p[5]);
    uint16_t op3 = (uint16_t)(p[6] << 8 | p[7]);
    if (op2 != 0x8FFDu) return 0;
    /* TF5 Master VBlank/sync wait #1 (0x06026DF0):
     *   mov r6,r4; dt r4; bf/s -3; add #1,r5; mov.l @(pc),r3; mov.b @r3,r0; extu.b r0,r0; cmp/eq #1,r0; bt -10 */
    if (!c->is_slave && p[2] == 0x44u && op0 == 0x6463u && op3 == 0x7501u &&
        p[8] == 0xD3u && p[10] == 0x60u && p[11] == 0x30u && p[12] == 0x60u && p[13] == 0x0Cu &&
        p[14] == 0x88u && p[15] == 0x01u && p[16] == 0x89u && p[17] == 0xF6u &&
        c->r[6] > 0u && c->r[6] <= 64u) {
        const uint32_t lit = ((pc0 + 8u + 4u) & ~3u) + (uint32_t)p[9] * 4u;
        const uint8_t *lp = &c->wram_hi[lit & 0xFFFFCu];
        const uint32_t a = (uint32_t)lp[0] << 24 | (uint32_t)lp[1] << 16 |
                           (uint32_t)lp[2] << 8 | (uint32_t)lp[3];
        if ((a & 0x07F00000u) == 0x06000000u && c->wram_hi[a & 0xFFFFFu] == 1u) {
            const int64_t per_iter = (int64_t)c->r[6] * 3 + 8;
            const int64_t iters = (until - c->cycles) / per_iter + 1;
            c->r[5] += (uint32_t)(iters * (int64_t)c->r[6]);
            c->r[4] = 0;
            c->r[3] = a;
            c->r[0] = 1;
            c->sr |= 1u;
            c->cycles = until;
            return 1;
        }
    }
    /* TF5 Master VBlank/sync wait #2 (0x06026D6C):
     *   mov r7,r5; dt r5; bf/s -3; add #1,r6; mov.l @(pc),r2; mov.b @r2,r3; extu.b r3,r3; cmp/hs r4,r3; bf -10 */
    if (!c->is_slave && p[2] == 0x45u && op0 == 0x6573u && op3 == 0x7601u &&
        p[8] == 0xD2u && p[10] == 0x63u && p[11] == 0x20u && p[12] == 0x63u && p[13] == 0x3Cu &&
        p[14] == 0x33u && p[15] == 0x42u && p[16] == 0x8Bu && p[17] == 0xF6u &&
        c->r[7] > 0u && c->r[7] <= 64u) {
        const uint32_t lit = ((pc0 + 8u + 4u) & ~3u) + (uint32_t)p[9] * 4u;
        const uint8_t *lp = &c->wram_hi[lit & 0xFFFFCu];
        const uint32_t a = (uint32_t)lp[0] << 24 | (uint32_t)lp[1] << 16 |
                           (uint32_t)lp[2] << 8 | (uint32_t)lp[3];
        if ((a & 0x07F00000u) == 0x06000000u) {
            const uint32_t v = c->wram_hi[a & 0xFFFFFu];
            if (v < c->r[4]) {
                const int64_t per_iter = (int64_t)c->r[7] * 3 + 8;
                const int64_t iters = (until - c->cycles) / per_iter + 1;
                c->r[6] += (uint32_t)(iters * (int64_t)c->r[7]);
                c->r[5] = 0;
                c->r[2] = a;
                c->r[3] = v;
                c->sr &= ~1u;
                c->cycles = until;
                return 1;
            }
        }
    }
    if (p[2] != 0x44u) return 0;
    if (c->is_slave && op0 == 0x64B3u && op3 == 0x7501u &&
        c->r[13] == 0xFFFFFE11u && (c->ftcsr & (uint8_t)c->r[10]) == 0 &&
        p[8] == 0x63 && p[9] == 0xD0 && p[14] == 0x89 && p[15] == 0xF7 &&
        c->r[11] > 0 && c->r[11] <= 64) {
        int64_t per_iter = (int64_t)c->r[11] * 3 + 6;
        int64_t iters = (until - c->cycles) / per_iter + 1;
        c->r[5] += (uint32_t)(iters * (int64_t)c->r[11]);
        c->cycles = until;
        return 1;
    }
    if (!c->is_slave && op0 == 0x64D3u && op3 == 0x7601u &&
        p[8] == 0xD3 && p[10] == 0x61 && p[11] == 0x30 && p[12] == 0x21 && p[13] == 0x18 &&
        p[14] == 0x89 && p[15] == 0x08 &&
        p[34] == 0xD3 && p[36] == 0x62 && p[37] == 0x30 && p[38] == 0x22 && p[39] == 0x28 &&
        p[40] == 0x8B && p[41] == 0xEA &&
        c->r[13] > 0 && c->r[13] <= 64) {
        uint32_t lit1 = ((pc0 + 8u + 4u) & ~3u) + (uint32_t)p[9] * 4u;
        uint32_t lit2 = ((pc0 + 34u + 4u) & ~3u) + (uint32_t)p[35] * 4u;
        const uint8_t *lp1 = &c->wram_hi[lit1 & 0xFFFFCu];
        const uint8_t *lp2 = &c->wram_hi[lit2 & 0xFFFFCu];
        uint32_t a1 = (uint32_t)lp1[0] << 24 | (uint32_t)lp1[1] << 16 | lp1[2] << 8 | lp1[3];
        uint32_t a2 = (uint32_t)lp2[0] << 24 | (uint32_t)lp2[1] << 16 | lp2[2] << 8 | lp2[3];
        if ((a1 & 0x07F00000u) == 0x06000000u && (a2 & 0x07F00000u) == 0x06000000u &&
            c->wram_hi[a1 & 0xFFFFFu] == 0 && c->wram_hi[a2 & 0xFFFFFu] != 0) {
            int64_t per_iter = (int64_t)c->r[13] * 3 + 12;
            int64_t iters = (until - c->cycles) / per_iter + 1;
            c->r[6] += (uint32_t)(iters * (int64_t)c->r[13]);
            c->cycles = until;
            return 1;
        }
    }
    return 0;
}

/* Returns: 0 = not matched / continue executing at pc, 1 = jumped to loop exit (continue loop),
 * 2 = slice cycle budget exhausted (exit loop). */
int sh2_check_zsort_fastpath(sh2_t *c, uint32_t pc, int64_t until)
{
    /* Fast-path SGL Z-sort empty bucket scan (0x060206A6). */
    if (__builtin_expect(pc == 0x060206A6u && c->wram_hi && (c->r[14] & 0x07F00000u) == 0x06000000u, 0)) {
        const uint8_t *code = &c->wram_hi[0x206A6u];
        if (code[0] == 0x63 && code[1] == 0xE1 && code[2] == 0x23 && code[3] == 0x38 &&
            code[4] == 0x89 && code[5] == 0x0D && code[0x2A] == 0x8F && code[0x2B] == 0xE9) {
            uint32_t r11 = c->r[11], r10 = c->r[10], r12 = c->r[12], r13 = c->r[13], r14 = c->r[14];
            int64_t cyc = c->cycles;
            while (r11 < r10 && cyc < until && (r14 & 0x07F00000u) == 0x06000000u) {
                const uint8_t *bp = &c->wram_hi[r14 & 0xFFFFEu];
                if (bp[0] | bp[1]) break;
                r11 += 1; r12 += 8; r13 += 2; r14 += 2;
                cyc += 9;
            }
            c->r[11] = r11; c->r[12] = r12; c->r[13] = r13; c->r[14] = r14;
            c->cycles = cyc;
            if (r11 >= r10) {
                c->r[3] = 0; c->sr |= 1u; c->pc = 0x060206D4u;
                return 1;
            }
            if (cyc >= until) return 2;
        }
    }
    /* Fast-path Slave Z-sort empty bucket scan (0x060286DE). */
    if (__builtin_expect(pc == 0x060286DEu && c->wram_hi && (c->r[11] & 0x07F00000u) == 0x06000000u, 0)) {
        const uint8_t *code = &c->wram_hi[0x286DEu];
        if (code[0] == 0x65 && code[1] == 0xB2 && code[2] == 0x25 && code[3] == 0x58 &&
            code[4] == 0x8D && code[5] == 0x09 && code[6] == 0x2B && code[7] == 0x72 &&
            code[0x1A] == 0x3B && code[0x1B] == 0x90 && code[0x1C] == 0x8F && code[0x1D] == 0xF0) {
            uint32_t r11 = c->r[11], r9 = c->r[9], r7 = c->r[7];
            int64_t cyc = c->cycles;
            int ran_any = 0;
            while (cyc < until && (r11 & 0x07F00000u) == 0x06000000u) {
                uint8_t *bp = &c->wram_hi[r11 & 0xFFFFCu];
                if (bp[0] | bp[1] | bp[2] | bp[3]) break;
                if (r7 != 0) {
                    bp[0] = (uint8_t)(r7 >> 24); bp[1] = (uint8_t)(r7 >> 16);
                    bp[2] = (uint8_t)(r7 >> 8);  bp[3] = (uint8_t)r7;
                    c->wram_hi_gen[(r11 >> 12) & 0xFFu]++;
                }
                ran_any = 1;
                if (r11 == r9) {
                    c->r[11] = r11; c->r[5] = 0; c->sr |= 1u;
                    c->cycles = cyc + 7;
                    c->pc = 0x060286FEu;
                    return 1;
                }
                r11 -= 4u;
                cyc += 9;
            }
            if (ran_any == 1) {
                c->r[11] = r11; c->r[5] = 0; c->sr &= ~1u;
                c->cycles = cyc;
                if (cyc >= until) return 2;
            }
        }
    }
    return 0;
}

void sh2_run(sh2_t *c, int64_t until)
{
    sh2_slice_until = until;
    if (__builtin_expect(c->native_run != NULL && !c->sleeping, 1)) {
        if (__builtin_expect((c->irl | c->dma_irq | (c->ftcsr & c->tier & 0x8Eu) | (c->tier & 0x0Cu)) == 0, 1)) {
            if (c->native_run(c, until)) return;
        }
    }
    /* Fast interpreter slice (used by CI/no-disc builds and --interpret): avoids per-instruction
     * debug/hook checks and applies the same spin-wait and Z-sort fast paths as native AOT. */
    if (__builtin_expect(!c->native_run && !c->native_hook && !c->trace && !c->interp_probe && !c->entry_map, 0)) {
        uint32_t prev_pc = 0xFFFFFFFFu;
        while (c->cycles < until) {
            if (c->sleeping) {
                if (!check_interrupts(c)) { c->cycles = until; return; }
                prev_pc = 0xFFFFFFFFu;
                continue;
            }
            if (__builtin_expect((c->irl | c->dma_irq | (c->ftcsr & c->tier & 0x8Eu) | (c->tier & 0x0Cu)) != 0, 0)) {
                if (check_interrupts(c)) { prev_pc = 0xFFFFFFFFu; continue; }
            }
            const uint32_t pc = c->pc;
            if (__builtin_expect(pc == 0x060206A6u || pc == 0x060286DEu, 0)) {
                const int zr = sh2_check_zsort_fastpath(c, pc, until);
                if (zr == 1) { prev_pc = 0xFFFFFFFFu; continue; }
                if (zr == 2) return;
            }
            if (__builtin_expect(pc <= prev_pc, 0)) {
                if (sh2_check_idle(c, pc, until)) return;
            }
            prev_pc = pc;
            c->last_pc = pc;
            c->interp_insns++;
            const uint16_t op = fetch(c, pc);
            exec(c, op, pc, 0);
        }
        return;
    }
    while (c->cycles < until) {
        if (c->sleeping) {
            if (!check_interrupts(c)) { c->cycles = until; return; }
            continue;
        }
        if (__builtin_expect((c->irl | c->dma_irq | (c->ftcsr & c->tier & 0x8Eu) | (c->tier & 0x0Cu)) != 0, 0)) {
            if (check_interrupts(c)) continue;
        }
        if (c->native_run && c->native_run(c, until)) return;
        if (c->native_hook && c->native_hook(c)) continue;
        exec_one(c);
    }
}

void sh2_init(sh2_t *c, const sh2_bus_t *bus, int is_slave)
{
    memset(c, 0, sizeof *c);
    c->bus = *bus;
    c->is_slave = is_slave;
    c->name = is_slave ? "SSH2" : "MSH2";
}

void sh2_reset(sh2_t *c)
{
    memset(c->r, 0, sizeof c->r);
    c->sr = 0xF0;
    c->vbr = 0;
    c->gbr = c->mach = c->macl = c->pr = 0;
    c->pc = rd32(c, 0);
    R[15] = rd32(c, 4);
    c->sleeping = 0;
    c->irl = 0;
    c->tcr = 0; c->tier = 1; c->ftcsr = 0; c->frc = 0; c->ocra = c->ocrb = 0xFFFF;
    c->frc_base_cycles = c->cycles;
    c->ipra = c->iprb = 0; c->vcra = c->vcrb = c->vcrc = c->vcrd = 0;
}

/* ------------------------------------------------------------- disassembly */

void sh2_disasm(uint32_t pc, uint16_t op, char *o, int sz)
{
    const int n = (op >> 8) & 0xF, m = (op >> 4) & 0xF;
    const int d8 = op & 0xFF, d4 = op & 0xF;
    const int32_t d12 = (int32_t)((uint32_t)(op & 0xFFF) << 20) >> 19;
    static const char *const f0[16] = { 0 };
    (void)f0;
    switch (op >> 12) {
    case 0x1: snprintf(o, sz, "mov.l r%d,@(%d,r%d)", m, d4 * 4, n); return;
    case 0x5: snprintf(o, sz, "mov.l @(%d,r%d),r%d", d4 * 4, m, n); return;
    case 0x7: snprintf(o, sz, "add #%d,r%d", (int8_t)d8, n); return;
    case 0x9: snprintf(o, sz, "mov.w @(%08x),r%d", pc + 4 + d8 * 2, n); return;
    case 0xA: snprintf(o, sz, "bra %08x", pc + 4 + d12); return;
    case 0xB: snprintf(o, sz, "bsr %08x", pc + 4 + d12); return;
    case 0xD: snprintf(o, sz, "mov.l @(%08x),r%d", ((pc + 4) & ~3u) + d8 * 4, n); return;
    case 0xE: snprintf(o, sz, "mov #%d,r%d", (int8_t)d8, n); return;
    case 0x8:
        switch (n) {
        case 0x9: snprintf(o, sz, "bt %08x", pc + 4 + (int8_t)d8 * 2); return;
        case 0xB: snprintf(o, sz, "bf %08x", pc + 4 + (int8_t)d8 * 2); return;
        case 0xD: snprintf(o, sz, "bt/s %08x", pc + 4 + (int8_t)d8 * 2); return;
        case 0xF: snprintf(o, sz, "bf/s %08x", pc + 4 + (int8_t)d8 * 2); return;
        case 0x8: snprintf(o, sz, "cmp/eq #%d,r0", (int8_t)d8); return;
        default: break;
        }
        break;
    case 0x4:
        if ((op & 0xFF) == 0x0B) { snprintf(o, sz, "jsr @r%d", n); return; }
        if ((op & 0xFF) == 0x2B) { snprintf(o, sz, "jmp @r%d", n); return; }
        break;
    case 0x0:
        if (op == 0x000B) { snprintf(o, sz, "rts"); return; }
        if (op == 0x002B) { snprintf(o, sz, "rte"); return; }
        if (op == 0x0009) { snprintf(o, sz, "nop"); return; }
        break;
    default: break;
    }
    snprintf(o, sz, ".word 0x%04x (n=%d m=%d)", op, n, m);
}
