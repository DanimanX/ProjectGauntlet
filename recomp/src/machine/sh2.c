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

void sh2_run(sh2_t *c, int64_t until)
{
    sh2_slice_until = until;
    if (__builtin_expect(c->native_run != NULL && !c->sleeping, 1)) {
        if (__builtin_expect((c->irl | c->dma_irq | (c->ftcsr & c->tier & 0x8Eu) | (c->tier & 0x0Cu)) == 0, 1)) {
            if (c->native_run(c, until)) return;
        }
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
