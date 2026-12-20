/* FireHearth recomp: SCU (System Control Unit): interrupt controller, DMA levels 0-2, timers. */
#include "saturn.h"

#include <stdio.h>

static const uint8_t kVecLevel[32][2] = {
    {0x40, 15}, {0x41, 14}, {0x42, 13}, {0x43, 12}, {0x44, 11}, {0x45, 10}, {0x46, 9}, {0x47, 8},
    {0x48, 8}, {0x49, 6}, {0x4A, 6}, {0x4B, 5}, {0x4C, 3}, {0x4D, 2}, {0, 0}, {0, 0},
    {0x50, 7}, {0x51, 7}, {0x52, 7}, {0x53, 7}, {0x54, 4}, {0x55, 4}, {0x56, 4}, {0x57, 4},
    {0x58, 1}, {0x59, 1}, {0x5A, 1}, {0x5B, 1}, {0x5C, 1}, {0x5D, 1}, {0x5E, 1}, {0x5F, 1},
};

static uint32_t masked(const scu_t *u, int bit)
{
    if (bit >= 16) return u->ims & 0x8000u;
    return u->ims & (1u << bit);
}

static uint32_t pending(const scu_t *u)
{
    uint32_t p = u->ist & ~u->delivered, out = 0;
    for (int b = 0; b < 32; b++)
        if ((p >> b & 1) && kVecLevel[b][1] && !masked(u, b)) out |= 1u << b;
    return out;
}

void scu_update_irl(saturn_t *s)
{
    uint32_t p = pending(&s->scu);
    int lvl = 0;
    for (int b = 0; b < 32; b++)
        if ((p >> b & 1) && kVecLevel[b][1] > lvl) lvl = kVecLevel[b][1];
    if (s->msh2.irl != lvl) sh2_irq_dirty = 1;
    s->msh2.irl = lvl;
}

void scu_raise(saturn_t *s, int bit)
{
    s->scu.ist |= 1u << bit;
    s->scu.delivered &= ~(1u << bit);
    scu_update_irl(s);
}

int scu_irq_ack(saturn_t *s, int level)
{
    uint32_t p = pending(&s->scu);
    for (int b = 0; b < 32; b++) {
        if ((p >> b & 1) && kVecLevel[b][1] == level) {
            s->scu.delivered |= 1u << b;
            scu_update_irl(s);
            return kVecLevel[b][0];
        }
    }
    scu_update_irl(s);
    return -1;
}

void scu_reset(saturn_t *s)
{
    scu_t *u = &s->scu;
    for (int i = 0; i < 3; i++) { u->dr[i] = u->dw[i] = u->dc[i] = u->dad[i] = u->den[i] = u->dmd[i] = 0; u->dad[i] = 0x101; }
    u->ims = 0xBFFF;
    u->ist = 0;
    u->delivered = 0;
    u->t0c = u->t1s = u->t1md = 0;
    u->timer0_count = 0;
}

/* ------------------------------------------------------------------- DMA */

static int is_bbus(uint32_t a)
{
    a &= 0x07FFFFFFu;
    return a >= 0x05A00000u && a < 0x05FE0000u;
}

static void dma_transfer(saturn_t *s, uint32_t r, uint32_t w, uint32_t count, uint32_t ad, uint32_t *r_out, uint32_t *w_out)
{
    if (s->verbose > 1) fprintf(stderr, "SCU DMA %08x -> %08x count %x ad %x\n", r, w, count, ad);
    uint32_t radd = (ad & 0x100) ? 4 : 0;
    uint32_t wadd = (ad & 7) ? 1u << (ad & 7) : 0;
    if (is_bbus(w)) {
        /* B-bus destination: 16-bit writes, write address advances by the add value each. */
        for (uint32_t i = 0; i < count; i += 2) {
            /* fixed read address (radd 0) repeats the same 32-bit word, half by half */
            uint16_t v = sat_rd16(s, radd ? r + i : r + (i & 2));
            sat_wr16(s, w, v);
            w += wadd;
        }
        if (radd) r += (count + 3) & ~3u;
    } else {
        for (uint32_t i = 0; i < count; i += 4) {
            uint32_t v = sat_rd32(s, r);
            r += radd;
            sat_wr32(s, w, v);
            w += wadd ? (wadd < 4 ? 4 : wadd) : 0;
        }
    }
    if (r_out) *r_out = r;
    if (w_out) *w_out = w;
}

static void dma_run(saturn_t *s, int lvl)
{
    scu_t *u = &s->scu;
    uint32_t md = u->dmd[lvl], ad = u->dad[lvl];
    if (md & 0x01000000u) {                  /* indirect: table of {count, write, read|end} */
        uint32_t t = u->dw[lvl];
        for (int guard = 0; guard < 4096; guard++) {
            uint32_t cnt = sat_rd32(s, t), wa = sat_rd32(s, t + 4), ra = sat_rd32(s, t + 8);
            int end = (ra & 0x80000000u) != 0;
            ra &= 0x07FFFFFFu;
            if (cnt == 0) cnt = lvl == 0 ? 0x100000u : 0x1000u;
            dma_transfer(s, ra, wa, cnt, ad, NULL, NULL);
            t += 12;
            if (end) break;
        }
        if (md & 0x100) u->dw[lvl] = t;
    } else {
        uint32_t cnt = u->dc[lvl] & (lvl == 0 ? 0xFFFFFu : 0xFFFu);
        if (cnt == 0) cnt = lvl == 0 ? 0x100000u : 0x1000u;
        uint32_t r2, w2;
        dma_transfer(s, u->dr[lvl], u->dw[lvl], cnt, ad, &r2, &w2);
        if (md & 0x10000) u->dr[lvl] = r2;
        if (md & 0x100) u->dw[lvl] = w2;
    }
    scu_raise(s, lvl == 0 ? SCU_DMA0 : lvl == 1 ? SCU_DMA1 : SCU_DMA2);
}

void scu_dma_trigger(saturn_t *s, int factor)
{
    for (int l = 0; l < 3; l++)
        if ((s->scu.den[l] & 0x100) && (int)(s->scu.dmd[l] & 7) == factor) dma_run(s, l);
}

/* -------------------------------------------------------------- registers */

uint32_t scu_read(saturn_t *s, uint32_t off)
{
    scu_t *u = &s->scu;
    off &= 0xFC;
    if (off < 0x60) {
        int l = (int)(off / 0x20);
        switch (off & 0x1F) {
        case 0x00: return u->dr[l];
        case 0x04: return u->dw[l];
        case 0x08: return u->dc[l];
        case 0x0C: return u->dad[l];
        case 0x10: return u->den[l];
        case 0x14: return u->dmd[l];
        default: return 0;
        }
    }
    switch (off) {
    case 0x7C: return 0;                    /* DSTA: DMA always finished */
    case 0x80: case 0x84: case 0x88: case 0x8C: return scu_dsp_read(s, off);
    case 0x90: return u->t0c;
    case 0x94: return u->t1s;
    case 0x98: return u->t1md;
    case 0xA0: return u->ims;
    case 0xA4: return u->ist;
    case 0xA8: return u->aiack;
    case 0xB0: return u->asr0;
    case 0xB4: return u->asr1;
    case 0xB8: return u->aref;
    case 0xC4: return u->rsel;
    case 0xC8: return 4;                    /* version */
    default: return 0;
    }
}

void scu_write(saturn_t *s, uint32_t off, uint32_t v)
{
    scu_t *u = &s->scu;
    off &= 0xFC;
    if (off < 0x60) {
        int l = (int)(off / 0x20);
        switch (off & 0x1F) {
        case 0x00: u->dr[l] = v & 0x07FFFFFFu; break;
        case 0x04: u->dw[l] = v & 0x07FFFFFFu; break;
        case 0x08: u->dc[l] = v; break;
        case 0x0C: u->dad[l] = v; break;
        case 0x10:
            u->den[l] = v & 0x101;
            if ((v & 0x101) == 0x101 && (u->dmd[l] & 7) == 7) dma_run(s, l);
            break;
        case 0x14: u->dmd[l] = v; break;
        default: break;
        }
        return;
    }
    switch (off) {
    case 0x60: break;                       /* DSTP */
    case 0x80: case 0x84: case 0x88: case 0x8C: scu_dsp_write(s, off, v); break;
    case 0x90: u->t0c = v & 0x3FF; break;
    case 0x94: u->t1s = v & 0x1FF; break;
    case 0x98: u->t1md = v; break;
    case 0xA0: u->ims = v & 0xBFFF; scu_update_irl(s); break;
    case 0xA4: u->ist &= v; u->delivered &= v; scu_update_irl(s); break;
    case 0xA8: u->aiack = v & 1; break;
    case 0xB0: u->asr0 = v; break;
    case 0xB4: u->asr1 = v; break;
    case 0xB8: u->aref = v; break;
    case 0xC4: u->rsel = v & 1; break;
    default: break;
    }
}

/* ----------------------------------------------------------------- timers */

void scu_vblank_out(saturn_t *s)
{
    s->scu.timer0_count = 0;
}

void scu_hblank_in(saturn_t *s)
{
    scu_t *u = &s->scu;
    int t0match = 0;
    scu_raise(s, SCU_HBI);
    scu_dma_trigger(s, 2);
    if (u->t1md & 1) {
        if ((uint32_t)u->timer0_count == u->t0c) {
            scu_raise(s, SCU_TIM0);
            scu_dma_trigger(s, 3);
            t0match = 1;
        }
        if (!(u->t1md & 0x100) || t0match) {
            scu_raise(s, SCU_TIM1);
            scu_dma_trigger(s, 4);
        }
    }
    u->timer0_count++;
}
