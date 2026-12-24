/* FireHearth recomp: VDP2, registers and the software reference renderer.
 *
 * Renders NBG0-NBG3 (cell and bitmap modes, scroll, NBG0/1 zoom, line scroll, vertical cell
 * scroll), RBG0 (rotation parameter A, per-line coefficients off), the VDP1 sprite layer, the
 * back screen, windows W0/W1 (+ line windows), priorities, colour calculation (ratio / add),
 * shadow and colour offset. Registers are sampled per scanline so raster effects work. */
#include "saturn.h"
#include "video_log.h"

#include <stdlib.h>
#include <string.h>
#if !defined(_WIN32)
#include <pthread.h>
#endif

#define REG(r, off) ((r)[(off) >> 1])

enum { L_NBG0, L_NBG1, L_NBG2, L_NBG3, L_RBG0, L_SPR, L_COUNT };

typedef struct {
    uint32_t rgb;               /* 0x00RRGGBB */
    uint8_t prio;               /* 0 = transparent */
    uint8_t cc;                 /* colour calculation enabled for this pixel */
    uint8_t ratio;              /* 0..31 */
    uint8_t shadow;             /* sprite shadow pixel */
} px_t;

void vdp2_reset(saturn_t *s)
{
    vdp2_t *v = &s->vdp2;
    memset(v->vram, 0, sizeof v->vram);
    memset(v->cram, 0, sizeof v->cram);
    memset(v->regs, 0, sizeof v->regs);
    memset(v->line_regs_valid, 0, sizeof v->line_regs_valid);
    v->vram_dirty = ~0ULL;
    v->line_regs_used = 0;
    v->cram_dirty = 1;
    v->disp_lines = 224;
    v->disp_width = 320;
    v->frame_w = 320;
    v->frame_h = 224;
}

static void update_mode(vdp2_t *v)
{
    uint16_t tvmd = v->regs[0];
    static const int widths[8] = {320, 352, 640, 704, 320, 352, 640, 704};
    static const int heights[4] = {224, 240, 256, 256};
    v->disp_width = widths[tvmd & 7];
    v->disp_lines = heights[(tvmd >> 4) & 3];
    if (v->disp_lines > 240) v->disp_lines = 240;      /* NTSC */
}

uint16_t vdp2_reg_read(saturn_t *s, uint32_t off)
{
    vdp2_t *v = &s->vdp2;
    off &= 0x1FE;
    switch (off) {
    case 0x004:                                         /* TVSTAT */
        return (uint16_t)((v->vblank ? 8 : 0) | (v->hblank ? 4 : 0) | (v->odd ? 2 : 0));
    case 0x008: return (uint16_t)(v->hblank ? v->disp_width : 0);
    case 0x00A: return (uint16_t)(v->line & 0x3FF);
    case 0x006: return 0;                               /* VRSIZE: 4 Mbit, version 0 */
    default: return off < 0x120 ? v->regs[off >> 1] : 0;
    }
}

void vdp2_reg_write(saturn_t *s, uint32_t off, uint16_t val)
{
    vdp2_t *v = &s->vdp2;
    off &= 0x1FE;
    if (off >= 0x120) return;
    if (off == 0x004 || off == 0x008 || off == 0x00A) return;
    if (v->regs[off >> 1] != val) {
        if (!v->vblank && v->line > 0 && !v->line_regs_used) {
            for (int l = 0; l < v->line && l < 256; l++) {
                memcpy(v->line_regs[l], v->line_regs[0], sizeof v->regs);
                v->line_regs_valid[l] = 1;
            }
            v->line_regs_used = 1;
        }
        v->regs[off >> 1] = val;
        if (off == 0x000) update_mode(v);
        if (off == 0x00E) v->cram_dirty = 1;
    }
}

void vdp2_latch_line(saturn_t *s, int line)
{
    vdp2_t *v = &s->vdp2;
    if (line < 0 || line >= 256) return;
    if (line == 0) {
        memcpy(v->line_regs[0], v->regs, sizeof v->regs);
        v->line_regs_used = 0;
        return;
    }
    if (v->line_regs_used) {
        memcpy(v->line_regs[line], v->regs, sizeof v->regs);
        v->line_regs_valid[line] = 1;
    }
}

/* ---------------------------------------------------------------- colour */

static inline uint16_t vram16(const vdp2_t *v, uint32_t a) { a &= 0x7FFFE; return (uint16_t)(v->vram[a] << 8 | v->vram[a + 1]); }
static inline uint32_t vram32(const vdp2_t *v, uint32_t a) { return (uint32_t)vram16(v, a) << 16 | vram16(v, a + 2); }

/* VDP2 works on 8 bits per channel: a 5-bit colour enters as c << 3 with the low bits zero
 * (so the brightest 5-bit white is 0xF8), and colour calculation and colour offset act on
 * those 8-bit values. The picture keeps them as the hardware outputs them. */
static inline uint32_t rgb555(uint16_t c)
{
    uint32_t r = c & 0x1F, g = (c >> 5) & 0x1F, b = (c >> 10) & 0x1F;
    return r << 19 | g << 11 | b << 3;
}

/* Precomputed per-frame CRAM lookup table: bit 31 = MSB, bits 23..0 = 0xRRGGBB. */
static uint32_t g_cram_lut[2048];
static uint32_t g_cram_mask = 0x3FF;

static void vdp2_build_cram_lut(const vdp2_t *v)
{
    int mode = (v->regs[0x0E >> 1] >> 12) & 3;
    if (mode == 2) {
        g_cram_mask = 0x3FF;
        for (uint32_t i = 0; i < 1024; i++) {
            uint32_t a = i * 4;
            uint32_t c = (uint32_t)v->cram[a] << 24 | (uint32_t)v->cram[a + 1] << 16 |
                         (uint32_t)v->cram[a + 2] << 8 | v->cram[a + 3];
            uint32_t rgb = ((c & 0xFF) << 16) | (c & 0xFF00) | ((c >> 16) & 0xFF);
            g_cram_lut[i] = (c & 0x80000000u) | rgb;
        }
    } else {
        uint32_t n = (mode == 1) ? 2048u : 1024u;
        g_cram_mask = n - 1u;
        for (uint32_t i = 0; i < n; i++) {
            uint32_t a = i * 2;
            uint16_t c = (uint16_t)(v->cram[a] << 8 | v->cram[a + 1]);
            g_cram_lut[i] = ((uint32_t)(c >> 15) << 31) | rgb555(c);
        }
    }
}

static inline uint32_t cram_color(const vdp2_t *v, const uint16_t *r, uint32_t idx, uint8_t *msb)
{
    (void)v; (void)r;
    uint32_t e = g_cram_lut[idx & g_cram_mask];
    *msb = (uint8_t)(e >> 31);
    return e & 0x00FFFFFFu;
}

/* --------------------------------------------------------------- windows */

static inline int window_enabled(const uint16_t *r, int layer)
{
    static const uint16_t wctl_off[L_COUNT] = {0xD0, 0xD0, 0xD2, 0xD2, 0xD4, 0xD6};
    static const int shift[L_COUNT] = {0, 8, 0, 8, 0, 0};
    return ((REG(r, wctl_off[layer]) >> shift[layer]) & 0x0A) != 0;
}

/* Returns 1 if (x,y) is inside the layer's window region (i.e. the layer is masked there). */
static int window_masked(const vdp2_t *v, const uint16_t *r, int layer, int x, int y)
{
    static const uint16_t wctl_off[L_COUNT] = {0xD0, 0xD0, 0xD2, 0xD2, 0xD4, 0xD6};
    static const int shift[L_COUNT] = {0, 8, 0, 8, 0, 0};
    uint8_t w = (uint8_t)(REG(r, wctl_off[layer]) >> shift[layer]);
    int en0 = w & 0x02, en1 = w & 0x08;
    if (!en0 && !en1) return 0;
    int res[2], n = 0;
    for (int i = 0; i < 2; i++) {
        int en = i ? en1 : en0;
        if (!en) continue;
        int area_out = i ? (w & 0x04) : (w & 0x01);    /* 1 = outside of the window is the area */
        int sx = REG(r, 0xC0 + i * 8) & 0x3FF, sy = REG(r, 0xC2 + i * 8) & 0x1FF;
        int ex = REG(r, 0xC4 + i * 8) & 0x3FF, ey = REG(r, 0xC6 + i * 8) & 0x1FF;
        uint32_t lwta = ((uint32_t)REG(r, 0xD8 + i * 4) << 16 | REG(r, 0xDA + i * 4));
        if (lwta & 0x80000000u) {                       /* line window table */
            uint32_t a = ((lwta & 0x7FFFF) * 2) + (uint32_t)y * 4;
            sx = vram16(v, a) & 0x3FF;
            ex = vram16(v, a + 2) & 0x3FF;
        }
        if (v->disp_width <= 352) { sx >>= 1; ex >>= 1; }   /* coordinates are in hi-res units */
        int in = x >= sx && x <= ex && y >= sy && y <= ey;
        res[n++] = area_out ? !in : in;
    }
    int logic_and = (w & 0x80) != 0;
    int m = res[0];
    for (int i = 1; i < n; i++) m = logic_and ? (m && res[i]) : (m || res[i]);
    return m;
}

/* -------------------------------------------------------------- NBG layers */

typedef struct {
    int layer, enabled, bitmap, colors, charsize, pn1word, cnsm, splt, spcn, sp_prio, sp_cc;
    int plsz, mapofs, caos, prio, transparent_off, bmsz, bmpal, bm_sprio, bm_scc;
    uint32_t map[16];
} nbg_cfg_t;

static void nbg_config(const uint16_t *r, int n, nbg_cfg_t *c)
{
    memset(c, 0, sizeof *c);
    c->layer = n;
    uint16_t bgon = REG(r, 0x20);
    c->enabled = (bgon >> n) & 1;
    c->transparent_off = (bgon >> (8 + n)) & 1;
    uint16_t chctla = REG(r, 0x28), chctlb = REG(r, 0x2A);
    switch (n) {
    case 0: c->colors = (chctla >> 4) & 7; c->bitmap = (chctla >> 1) & 1; c->bmsz = (chctla >> 2) & 3; c->charsize = chctla & 1; break;
    case 1: c->colors = (chctla >> 12) & 3; c->bitmap = (chctla >> 9) & 1; c->bmsz = (chctla >> 10) & 3; c->charsize = (chctla >> 8) & 1; break;
    case 2: c->colors = (chctlb >> 1) & 1; c->charsize = chctlb & 1; break;
    case 3: c->colors = (chctlb >> 5) & 1; c->charsize = (chctlb >> 4) & 1; break;
    }
    uint16_t pncn = REG(r, 0x30 + 2 * n);
    c->pn1word = (pncn >> 15) & 1;
    c->cnsm = (pncn >> 14) & 1;
    c->sp_prio = (pncn >> 9) & 1;
    c->sp_cc = (pncn >> 8) & 1;
    c->splt = (pncn >> 5) & 7;
    c->spcn = pncn & 0x1F;
    c->plsz = (REG(r, 0x3A) >> (2 * n)) & 3;
    c->mapofs = (REG(r, 0x3C) >> (4 * n)) & 7;
    c->caos = (REG(r, 0xE4) >> (4 * n)) & 7;
    c->prio = (n < 2 ? REG(r, 0xF8) : REG(r, 0xFA)) >> ((n & 1) * 8) & 7;
    uint16_t bmpn = n < 2 ? REG(r, 0x2C) : REG(r, 0x2E);
    bmpn = (uint16_t)(bmpn >> ((n & 1) * 8));
    c->bmpal = bmpn & 7;
    c->bm_sprio = (bmpn >> 5) & 1;
    c->bm_scc = (bmpn >> 4) & 1;
    /* plane map addresses A..D */
    uint32_t page = c->pn1word ? (c->charsize ? 0x800 : 0x2000) : (c->charsize ? 0x1000 : 0x4000);
    uint16_t ab = REG(r, 0x40 + 4 * n), cd = REG(r, 0x42 + 4 * n);
    int mp[4] = { ab & 0x3F, (ab >> 8) & 0x3F, cd & 0x3F, (cd >> 8) & 0x3F };
    for (int i = 0; i < 4; i++) {
        uint32_t num = (uint32_t)(c->mapofs << 6 | mp[i]);
        if (c->plsz == 1) num &= ~1u;
        else if (c->plsz == 3) num &= ~3u;
        c->map[i] = (num * page) & 0x7FFFF;
    }
}

static const int kDotBits[5] = {4, 8, 16, 16, 32};

typedef struct {
    uint32_t last_pa;
    uint32_t charnum, pal;
    int hf, vf, sprio, scc;
    int valid;
} nbg_tcache_t;

/* Fetch one dot of a cell-mode layer at plane coordinates (px, py) (wrapping over 4 planes). */
static inline int nbg_cell_dot(const vdp2_t *v, const uint16_t *r, const nbg_cfg_t *c,
                               uint32_t px, uint32_t py, px_t *out, nbg_tcache_t *tc)
{
    const int pages_w = (c->plsz & 1) ? 2 : 1;
    const uint32_t plane_w = 512u << (c->plsz & 1), plane_h = 512u << ((c->plsz >> 1) & 1);
    px &= (plane_w << 1) - 1u;
    py &= (plane_h << 1) - 1u;
    int plane = (int)(((py >= plane_h) << 1) | (px >= plane_w));
    uint32_t x = px & (plane_w - 1u), y = py & (plane_h - 1u);
    int page = (int)((y >> 9) * (uint32_t)pages_w + (x >> 9));
    x &= 511u; y &= 511u;
    const int cshift = c->charsize ? 4 : 3;
    const uint32_t cmask = c->charsize ? 15u : 7u;
    const int cpp_shift = c->charsize ? 5 : 6;          /* 32 or 64 chars per page row */
    uint32_t cx = x >> cshift, cy = y >> cshift;
    uint32_t pn_shift = c->pn1word ? 1u : 2u;
    uint32_t page_bytes = 1u << (cpp_shift * 2 + pn_shift);
    uint32_t pa = c->map[plane] + (uint32_t)page * page_bytes + (((cy << cpp_shift) + cx) << pn_shift);
    uint32_t charnum, pal;
    int hf, vf, sprio, scc;
    if (tc && tc->valid && tc->last_pa == pa) {
        charnum = tc->charnum; pal = tc->pal;
        hf = tc->hf; vf = tc->vf; sprio = tc->sprio; scc = tc->scc;
    } else {
        if (!c->pn1word) {
            uint16_t d1 = vram16(v, pa), d2 = vram16(v, pa + 2);
            charnum = d2 & 0x7FFF;
            hf = (d1 >> 14) & 1; vf = (d1 >> 15) & 1;
            pal = d1 & 0x7F;
            sprio = (d1 >> 13) & 1; scc = (d1 >> 12) & 1;
        } else {
            uint16_t d = vram16(v, pa);
            if (c->colors == 0) pal = (uint32_t)((d >> 12) & 0xF) | (uint32_t)c->splt << 4;
            else pal = (uint32_t)((d >> 12) & 7) << 4;
            if (!c->cnsm) {
                hf = (d >> 10) & 1; vf = (d >> 11) & 1;
                if (!c->charsize) charnum = (d & 0x3FFu) | (uint32_t)(c->spcn & 0x1F) << 10;
                else charnum = ((d & 0x3FFu) << 2) | (uint32_t)(c->spcn & 3) | (uint32_t)(c->spcn & 0x1C) << 10;
            } else {
                hf = vf = 0;
                if (!c->charsize) charnum = (d & 0xFFFu) | (uint32_t)(c->spcn & 0x1C) << 10;
                else charnum = ((d & 0xFFFu) << 2) | (uint32_t)(c->spcn & 3) | (uint32_t)(c->spcn & 0x10) << 10;
            }
            sprio = c->sp_prio; scc = c->sp_cc;
        }
        if (tc) {
            tc->last_pa = pa; tc->charnum = charnum; tc->pal = pal;
            tc->hf = hf; tc->vf = vf; tc->sprio = sprio; tc->scc = scc;
            tc->valid = 1;
        }
    }
    int dx = (int)(x & cmask), dy = (int)(y & cmask);
    if (hf) dx = (int)cmask - dx;
    if (vf) dy = (int)cmask - dy;
    const int bits = kDotBits[c->colors > 4 ? 4 : c->colors];
    const uint32_t cell_bytes = (uint32_t)bits << 3;
    uint32_t ca = charnum << 5;
    if (c->charsize) ca += (uint32_t)(((dy >= 8) << 1) | (dx >= 8)) * cell_bytes;
    dx &= 7; dy &= 7;
    uint32_t dot_index = (uint32_t)((dy << 3) | dx);
    uint32_t dot;
    switch (bits) {
    case 4: { uint8_t b = v->vram[(ca + (dot_index >> 1)) & 0x7FFFF]; dot = (dx & 1) ? (b & 0xF) : (b >> 4); break; }
    case 8: dot = v->vram[(ca + dot_index) & 0x7FFFF]; break;
    case 16: dot = vram16(v, ca + (dot_index << 1)); break;
    default: dot = vram32(v, ca + (dot_index << 2)); break;
    }
    uint8_t msb = 0;
    switch (c->colors) {
    case 0: if (!dot && !c->transparent_off) return 0;
        out->rgb = cram_color(v, r, (pal << 4 | dot) + ((uint32_t)c->caos << 8), &msb); break;
    case 1: if (!dot && !c->transparent_off) return 0;
        out->rgb = cram_color(v, r, ((pal & 0x70) << 4 | dot) + ((uint32_t)c->caos << 8), &msb); break;
    case 2: if (!(dot & 0x7FF) && !c->transparent_off) return 0;
        out->rgb = cram_color(v, r, (dot & 0x7FF) + ((uint32_t)c->caos << 8), &msb); break;
    case 3: if (!(dot & 0x8000) && !c->transparent_off) return 0;
        out->rgb = rgb555((uint16_t)dot); msb = 1; break;
    default: if (!(dot & 0x80000000u) && !c->transparent_off) return 0;
        out->rgb = ((dot & 0xFF) << 16) | (dot & 0xFF00) | ((dot >> 16) & 0xFF); msb = 1; break;
    }
    int sfprmd = (REG(r, 0xEA) >> (2 * c->layer)) & 3;
    int prio = c->prio;
    if (sfprmd == 1) prio = (prio & ~1) | sprio;
    out->prio = (uint8_t)prio;
    int sfccmd = (REG(r, 0xEE) >> (2 * c->layer)) & 3;
    out->cc = (uint8_t)(sfccmd == 1 ? scc : sfccmd == 3 ? msb : 1);
    return 1;
}

static int nbg_bitmap_dot(const vdp2_t *v, const uint16_t *r, const nbg_cfg_t *c, uint32_t px, uint32_t py, px_t *out)
{
    static const int bw[4] = {512, 512, 1024, 1024}, bh[4] = {256, 512, 256, 512};
    uint32_t w = (uint32_t)bw[c->bmsz], h = (uint32_t)bh[c->bmsz];
    px &= w - 1; py &= h - 1;
    uint32_t base = (uint32_t)c->mapofs * 0x20000u;
    const int bits = kDotBits[c->colors > 4 ? 4 : c->colors];
    uint32_t i = py * w + px, dot;
    switch (bits) {
    case 4: { uint8_t b = v->vram[(base + i / 2) & 0x7FFFF]; dot = (px & 1) ? (b & 0xF) : (b >> 4); break; }
    case 8: dot = v->vram[(base + i) & 0x7FFFF]; break;
    case 16: dot = vram16(v, base + i * 2); break;
    default: dot = vram32(v, base + i * 4); break;
    }
    uint8_t msb = 0;
    uint32_t pal = (uint32_t)c->bmpal << 4;
    switch (c->colors) {
    case 0: if (!dot && !c->transparent_off) return 0;
        out->rgb = cram_color(v, r, (pal << 4 | dot) + ((uint32_t)c->caos << 8), &msb); break;
    case 1: if (!dot && !c->transparent_off) return 0;
        out->rgb = cram_color(v, r, (pal << 4 | dot) + ((uint32_t)c->caos << 8), &msb); break;
    case 2: if (!(dot & 0x7FF) && !c->transparent_off) return 0;
        out->rgb = cram_color(v, r, (dot & 0x7FF) + ((uint32_t)c->caos << 8), &msb); break;
    case 3: if (!(dot & 0x8000) && !c->transparent_off) return 0;
        out->rgb = rgb555((uint16_t)dot); msb = 1; break;
    default: if (!(dot & 0x80000000u) && !c->transparent_off) return 0;
        out->rgb = ((dot & 0xFF) << 16) | (dot & 0xFF00) | ((dot >> 16) & 0xFF); msb = 1; break;
    }
    int sfprmd = (REG(r, 0xEA) >> (2 * c->layer)) & 3;
    int prio = c->prio;
    if (sfprmd == 1) prio = (prio & ~1) | c->bm_sprio;
    out->prio = (uint8_t)prio;
    int sfccmd = (REG(r, 0xEE) >> (2 * c->layer)) & 3;
    out->cc = (uint8_t)(sfccmd == 1 ? c->bm_scc : sfccmd == 3 ? msb : 1);
    return 1;
}

static int render_nbg_line(const vdp2_t *v, const uint16_t *r, int n, int y, int width, px_t *out)
{
    nbg_cfg_t c;
    nbg_config(r, n, &c);
    if (!c.enabled || !c.prio) return 0;
    int64_t sx, sy, dx = 0x10000, dy = 0x10000;
    int line_y = 0;                                     /* vertical line scroll gives the row directly */
    if (n < 2) {
        uint32_t base = n ? 0x80 : 0x70;
        sx = (int64_t)(REG(r, base) & 0x7FF) << 16 | (int64_t)(REG(r, base + 2) & 0xFF00);
        sy = (int64_t)(REG(r, base + 4) & 0x7FF) << 16 | (int64_t)(REG(r, base + 6) & 0xFF00);
        dx = (int64_t)(REG(r, base + 8) & 7) << 16 | (REG(r, base + 10) & 0xFF00);
        dy = (int64_t)(REG(r, base + 12) & 7) << 16 | (REG(r, base + 14) & 0xFF00);
        if (!dx) dx = 0x10000;
        if (!dy) dy = 0x10000;
        /* line scroll table */
        uint16_t scrctl = (uint16_t)(REG(r, 0x9A) >> (n * 8));
        if (scrctl & 0x0E) {
            uint32_t lsta = (((uint32_t)REG(r, 0xA0 + n * 4) << 16 | REG(r, 0xA2 + n * 4)) & 0x7FFFE) * 2;
            int interval = 1 << ((scrctl >> 4) & 3);
            uint32_t entry = 0;
            if (scrctl & 2) entry++;
            if (scrctl & 4) entry++;
            if (scrctl & 8) entry++;
            uint32_t a = lsta + (uint32_t)(y / interval) * entry * 4;
            if (scrctl & 2) { sx += (int64_t)((vram32(v, a) >> 8) & 0x7FFFF) << 8; a += 4; }
            if (scrctl & 4) { sy += (int64_t)((vram32(v, a) >> 8) & 0x7FFFF) << 8; a += 4; line_y = 1; }
            if (scrctl & 8) { dx = (int64_t)((vram32(v, a) >> 8) & 0x7FF) << 8; if (!dx) dx = 0x10000; }
        }
        if (!line_y) sy += (int64_t)y * dy;
    } else {
        uint32_t base = n == 2 ? 0x90 : 0x94;
        sx = (int64_t)(REG(r, base) & 0x7FF) << 16;
        sy = ((int64_t)(REG(r, base + 2) & 0x7FF) + y) << 16;
    }
    const int win_en = window_enabled(r, n);
    const int is_bm = (c.bitmap && n < 2);
    const uint32_t py = (uint32_t)(sy >> 16);
    int64_t cur_sx = sx;

    /* Fast path: 1:1 non-zoomed 4bpp/8bpp cell NBG without window (99% of NBG0..3 layers). */
    if (!is_bm && dx == 0x10000 && !win_en && c.colors <= 1) {
        const int pages_w = (c.plsz & 1) ? 2 : 1;
        const uint32_t plane_w = 512u << (c.plsz & 1), plane_h = 512u << ((c.plsz >> 1) & 1);
        const uint32_t pw_mask = (plane_w << 1) - 1u, ph_mask = (plane_h << 1) - 1u;
        const uint32_t py_w = py & ph_mask;
        const int plane_y = (py_w >= plane_h) ? 2 : 0;
        const uint32_t y_in_plane = py_w & (plane_h - 1u);
        const int page_y = (int)(y_in_plane >> 9) * pages_w;
        const uint32_t y_in_page = y_in_plane & 511u;
        const int cshift = c.charsize ? 4 : 3;
        const uint32_t cmask = c.charsize ? 15u : 7u;
        const int cpp_shift = c.charsize ? 5 : 6;
        const uint32_t cy_shift = (y_in_page >> cshift) << cpp_shift;
        const uint32_t pn_shift = c.pn1word ? 1u : 2u;
        const uint32_t page_bytes = 1u << (cpp_shift * 2 + pn_shift);
        const uint32_t dy_base = y_in_page & cmask;
        const uint32_t caos_base = (uint32_t)c.caos << 8;
        const int sfprmd = (REG(r, 0xEA) >> (2 * c.layer)) & 3;
        const int sfccmd = (REG(r, 0xEE) >> (2 * c.layer)) & 3;
        const uint32_t cell_bytes = (c.colors == 0) ? 32u : 64u;
        const uint32_t cram_mask = g_cram_mask;
        const uint32_t *const clut = g_cram_lut;
        const uint8_t *const vram = v->vram;
        const int transp_off = c.transparent_off;

        memset(out, 0, (size_t)width * sizeof(px_t));
        int has_px = 0;
        uint32_t px = (uint32_t)(cur_sx >> 16);
        int x = 0;
        while (x < width) {
            uint32_t px_w = px & pw_mask;
            int plane = plane_y | (px_w >= plane_w);
            uint32_t x_in_plane = px_w & (plane_w - 1u);
            int page = page_y + (int)(x_in_plane >> 9);
            uint32_t x_in_page = x_in_plane & 511u;
            uint32_t cx = x_in_page >> cshift;
            uint32_t pa = c.map[plane] + (uint32_t)page * page_bytes + ((cy_shift + cx) << pn_shift);

            uint32_t charnum, pal;
            int hf, vf, sprio, scc;
            if (!c.pn1word) {
                uint16_t d1 = vram16(v, pa), d2 = vram16(v, pa + 2);
                charnum = d2 & 0x7FFF;
                hf = (d1 >> 14) & 1; vf = (d1 >> 15) & 1;
                pal = d1 & 0x7F;
                sprio = (d1 >> 13) & 1; scc = (d1 >> 12) & 1;
            } else {
                uint16_t d = vram16(v, pa);
                if (c.colors == 0) pal = (uint32_t)((d >> 12) & 0xF) | (uint32_t)c.splt << 4;
                else pal = (uint32_t)((d >> 12) & 7) << 4;
                if (!c.cnsm) {
                    hf = (d >> 10) & 1; vf = (d >> 11) & 1;
                    if (!c.charsize) charnum = (d & 0x3FFu) | (uint32_t)(c.spcn & 0x1F) << 10;
                    else charnum = ((d & 0x3FFu) << 2) | (uint32_t)(c.spcn & 3) | (uint32_t)(c.spcn & 0x1C) << 10;
                } else {
                    hf = vf = 0;
                    if (!c.charsize) charnum = (d & 0xFFFu) | (uint32_t)(c.spcn & 0x1C) << 10;
                    else charnum = ((d & 0xFFFu) << 2) | (uint32_t)(c.spcn & 3) | (uint32_t)(c.spcn & 0x10) << 10;
                }
                sprio = c.sp_prio; scc = c.sp_cc;
            }
            uint32_t dy = vf ? (cmask - dy_base) : dy_base;
            uint32_t ca_base = charnum << 5;
            if (c.charsize && dy >= 8) ca_base += 2u * cell_bytes;
            uint32_t dy7 = dy & 7u;
            uint32_t pal_base = (c.colors == 0 ? (pal << 4) : ((pal & 0x70u) << 4)) + caos_base;
            uint8_t prio_val = (uint8_t)((sfprmd == 1) ? ((c.prio & ~1) | sprio) : c.prio);

            uint32_t dx_start = x_in_page & cmask;
            int span = (int)(cmask + 1u - dx_start);
            if (x + span > width) span = width - x;
            /* Fast skip completely transparent 8px/16px tile rows (huge win on HUD NBG3 & sparse clouds). */
            if (!transp_off && !c.charsize) {
                if (c.colors == 0) {
                    uint32_t row4;
                    memcpy(&row4, vram + ((ca_base + (dy7 << 2)) & 0x7FFFCu), 4);
                    if (row4 == 0) { x += span; px += (uint32_t)span; continue; }
                } else {
                    uint64_t row8;
                    memcpy(&row8, vram + ((ca_base + (dy7 << 3)) & 0x7FFF8u), 8);
                    if (row8 == 0) { x += span; px += (uint32_t)span; continue; }
                }
            } else if (!transp_off && c.charsize) {
                if (c.colors == 0) {
                    uint32_t r0, r1;
                    memcpy(&r0, vram + ((ca_base + (dy7 << 2)) & 0x7FFFCu), 4);
                    memcpy(&r1, vram + ((ca_base + cell_bytes + (dy7 << 2)) & 0x7FFFCu), 4);
                    if ((r0 | r1) == 0) { x += span; px += (uint32_t)span; continue; }
                } else {
                    uint64_t r0, r1;
                    memcpy(&r0, vram + ((ca_base + (dy7 << 3)) & 0x7FFF8u), 8);
                    memcpy(&r1, vram + ((ca_base + cell_bytes + (dy7 << 3)) & 0x7FFF8u), 8);
                    if ((r0 | r1) == 0) { x += span; px += (uint32_t)span; continue; }
                }
            }
            for (int i = 0; i < span; i++) {
                uint32_t dx_cur = dx_start + (uint32_t)i;
                if (hf) dx_cur = cmask - dx_cur;
                uint32_t ca = ca_base + ((c.charsize && dx_cur >= 8) ? cell_bytes : 0u);
                uint32_t dx7 = dx_cur & 7u;
                uint32_t dot;
                if (c.colors == 0) {
                    uint8_t b = vram[(ca + ((dy7 << 2) | (dx7 >> 1))) & 0x7FFFFu];
                    dot = (dx7 & 1u) ? (b & 0xFu) : (b >> 4);
                } else {
                    dot = vram[(ca + ((dy7 << 3) | dx7)) & 0x7FFFFu];
                }
                if (dot || transp_off) {
                    uint32_t e = clut[(pal_base | dot) & cram_mask];
                    uint8_t msb = (uint8_t)(e >> 31);
                    out[x + i].rgb = e & 0x00FFFFFFu;
                    out[x + i].prio = prio_val;
                    out[x + i].cc = (uint8_t)(sfccmd == 1 ? scc : sfccmd == 3 ? msb : 1);
                    has_px = 1;
                }
            }
            x += span;
            px += (uint32_t)span;
        }
        return has_px;
    }

    memset(out, 0, (size_t)width * sizeof(px_t));
    int has_px = 0;
    nbg_tcache_t tc = {0};
    for (int x = 0; x < width; x++) {
        uint32_t px = (uint32_t)(cur_sx >> 16);
        cur_sx += dx;
        px_t p = {0};
        int ok = is_bm ? nbg_bitmap_dot(v, r, &c, px, py, &p) : nbg_cell_dot(v, r, &c, px, py, &p, &tc);
        if (!ok) continue;
        if (win_en && window_masked(v, r, n, x, y)) continue;
        out[x] = p;
        has_px = 1;
    }
    return has_px;
}

/* ------------------------------------------------------------ sprites */

static int render_sprite_line(const saturn_t *s, const uint16_t *r, int y, int width,
                              const uint8_t *fb, int vdp1_die, px_t *out)
{
    const vdp2_t *v = &s->vdp2;
    const vdp1_t *v1 = &s->vdp1;
    uint16_t spctl = REG(r, 0xE0);
    int type = spctl & 0xF, clmd = (spctl >> 5) & 1;
    int caos = (REG(r, 0xE6) >> 4) & 7;
    int ccen = (REG(r, 0xEC) >> 6) & 1;
    int cccs = (spctl >> 12) & 3, ccn = (spctl >> 8) & 7;
    const int eight = (v1->tvmr & 1) != 0;
    const int dd_interlace = ((v->regs[0] >> 6) & 3) == 3;
    const int sy_div = (dd_interlace && !vdp1_die) ? 1 : 0;
    const int src_y = y >> sy_div;
    const int fb_h = vdp1_die ? 512 : 256;
    if (src_y >= fb_h) return 0;
    const int win_en = window_enabled(r, L_SPR);
    uint8_t spr_prio[8], spr_ratio[8];
    for (int i = 0; i < 8; i++) {
        spr_prio[i] = (uint8_t)((REG(r, 0xF0 + (i >> 1) * 2) >> ((i & 1) * 8)) & 7);
        spr_ratio[i] = (uint8_t)((REG(r, 0x100 + (i >> 1) * 2) >> ((i & 1) * 8)) & 0x1F);
    }
    const uint32_t caos_base = (uint32_t)caos << 8;
    const uint32_t cram_mask = g_cram_mask;
    const uint32_t *const clut = g_cram_lut;

    /* Fast path: 16-bit VDP1 FB, standard width <= 512, no window, mixed RGB+palette (clmd=1). */
    if (!eight && width <= 512 && !win_en && clmd) {
        const uint8_t *row = fb + (size_t)src_y * 1024u;
        const uint8_t rgb_prio = spr_prio[0];
        const uint8_t rgb_ratio = spr_ratio[0];
        const uint8_t rgb_cc = (uint8_t)(ccen && (cccs == 0 ? rgb_prio <= ccn : cccs == 1 ? rgb_prio == ccn : cccs == 2 ? rgb_prio >= ccn : 1));
        int has_px = 0;
        for (int x = 0; x < width; ) {
            /* Skip 4 transparent pixels (8 zero bytes) at a time. */
            if (((x & 3) == 0) && x + 4 <= width) {
                uint64_t blk;
                memcpy(&blk, row + (size_t)x * 2u, 8);
                if (blk == 0) { x += 4; continue; }
            }
            uint16_t pix = (uint16_t)(row[x * 2] << 8 | row[x * 2 + 1]);
            if (!pix) { x++; continue; }
            if (pix & 0x8000) {
                if (rgb_prio) {
                    if (!has_px) { memset(out, 0, (size_t)width * sizeof(px_t)); has_px = 1; }
                    out[x].rgb = rgb555(pix);
                    out[x].prio = rgb_prio;
                    out[x].ratio = rgb_ratio;
                    out[x].cc = rgb_cc;
                }
                x++;
                continue;
            }
            int pr = 0, cc = 0, sd = 0;
            uint32_t dc;
            switch (type) {
            case 0: pr = (pix >> 14) & 3; cc = (pix >> 11) & 7; dc = pix & 0x7FF; break;
            case 1: pr = (pix >> 13) & 7; cc = (pix >> 11) & 3; dc = pix & 0x7FF; break;
            case 2: sd = pix >> 15; pr = (pix >> 14) & 1; cc = (pix >> 11) & 7; dc = pix & 0x7FF; break;
            case 3: sd = pix >> 15; pr = (pix >> 13) & 3; cc = (pix >> 11) & 3; dc = pix & 0x7FF; break;
            case 4: sd = pix >> 15; pr = (pix >> 13) & 3; cc = (pix >> 10) & 7; dc = pix & 0x3FF; break;
            case 5: sd = pix >> 15; pr = (pix >> 12) & 7; cc = (pix >> 11) & 1; dc = pix & 0x7FF; break;
            case 6: sd = pix >> 15; pr = (pix >> 12) & 7; cc = (pix >> 10) & 3; dc = pix & 0x3FF; break;
            case 7: sd = pix >> 15; pr = (pix >> 12) & 7; cc = (pix >> 9) & 7; dc = pix & 0x1FF; break;
            case 8: pr = (pix >> 7) & 1; dc = pix & 0x7F; break;
            case 9: pr = (pix >> 7) & 1; cc = (pix >> 6) & 1; dc = pix & 0x3F; break;
            case 10: pr = (pix >> 6) & 3; dc = pix & 0x3F; break;
            case 11: cc = (pix >> 6) & 3; dc = pix & 0x3F; break;
            case 12: pr = (pix >> 7) & 1; dc = pix & 0xFF; break;
            case 13: pr = (pix >> 7) & 1; cc = (pix >> 6) & 1; dc = pix & 0xFF; break;
            case 14: pr = (pix >> 6) & 3; dc = pix & 0xFF; break;
            default: cc = (pix >> 6) & 3; dc = pix & 0xFF; break;
            }
            uint8_t sh = (uint8_t)(sd && (dc == 0x7FE || dc == 0x3FE || dc == 0x1FE));
            if (!dc && !sh) { x++; continue; }
            uint8_t prio = spr_prio[pr];
            if (!prio) { x++; continue; }
            uint32_t e = clut[(dc + caos_base) & cram_mask];
            uint8_t msb = (uint8_t)(e >> 31);
            int cc_ok = cccs == 0 ? prio <= ccn : cccs == 1 ? prio == ccn : cccs == 2 ? prio >= ccn : msb;
            if (!has_px) { memset(out, 0, (size_t)width * sizeof(px_t)); has_px = 1; }
            out[x].rgb = e & 0x00FFFFFFu;
            out[x].prio = prio;
            out[x].ratio = spr_ratio[cc];
            out[x].shadow = sh;
            out[x].cc = (uint8_t)(ccen && cc_ok);
            x++;
        }
        return has_px;
    }

    int has_px = 0;
    for (int x = 0; x < width; x++) {
        uint16_t pix;
        if (eight) pix = fb[src_y * 1024 + x];
        else {
            int sx = (width > 512) ? (x >> 1) : x;
            pix = (uint16_t)(fb[(src_y * 512 + sx) * 2] << 8 | fb[(src_y * 512 + sx) * 2 + 1]);
        }
        if (!pix) continue;
        if (win_en && window_masked(v, r, L_SPR, x, y)) continue;
        px_t p = {0};
        uint8_t p_msb = 0;
        int pr = 0, cc = 0;
        uint32_t dc;
        if (!eight && clmd && (pix & 0x8000)) {         /* RGB sprite pixel */
            p.rgb = rgb555(pix);
            p_msb = 1;
            pr = 0;
            dc = 0;
            cc = 0;
        } else {
            int sd = 0;
            switch (type) {
            case 0: pr = (pix >> 14) & 3; cc = (pix >> 11) & 7; dc = pix & 0x7FF; break;
            case 1: pr = (pix >> 13) & 7; cc = (pix >> 11) & 3; dc = pix & 0x7FF; break;
            case 2: sd = pix >> 15; pr = (pix >> 14) & 1; cc = (pix >> 11) & 7; dc = pix & 0x7FF; break;
            case 3: sd = pix >> 15; pr = (pix >> 13) & 3; cc = (pix >> 11) & 3; dc = pix & 0x7FF; break;
            case 4: sd = pix >> 15; pr = (pix >> 13) & 3; cc = (pix >> 10) & 7; dc = pix & 0x3FF; break;
            case 5: sd = pix >> 15; pr = (pix >> 12) & 7; cc = (pix >> 11) & 1; dc = pix & 0x7FF; break;
            case 6: sd = pix >> 15; pr = (pix >> 12) & 7; cc = (pix >> 10) & 3; dc = pix & 0x3FF; break;
            case 7: sd = pix >> 15; pr = (pix >> 12) & 7; cc = (pix >> 9) & 7; dc = pix & 0x1FF; break;
            case 8: pr = (pix >> 7) & 1; dc = pix & 0x7F; break;
            case 9: pr = (pix >> 7) & 1; cc = (pix >> 6) & 1; dc = pix & 0x3F; break;
            case 10: pr = (pix >> 6) & 3; dc = pix & 0x3F; break;
            case 11: cc = (pix >> 6) & 3; dc = pix & 0x3F; break;
            case 12: pr = (pix >> 7) & 1; dc = pix & 0xFF; break;
            case 13: pr = (pix >> 7) & 1; cc = (pix >> 6) & 1; dc = pix & 0xFF; break;
            case 14: pr = (pix >> 6) & 3; dc = pix & 0xFF; break;
            default: cc = (pix >> 6) & 3; dc = pix & 0xFF; break;
            }
            if (sd && (dc == 0x7FE || dc == 0x3FE || dc == 0x1FE)) { p.shadow = 1; }
            if (!dc && !p.shadow) continue;
            p.rgb = cram_color(v, r, dc + ((uint32_t)caos << 8), &p_msb);
        }
        p.prio = spr_prio[pr];
        if (!p.prio) continue;
        p.ratio = spr_ratio[cc];
        int cc_ok = 0;
        switch (cccs) {
        case 0: cc_ok = p.prio <= ccn; break;
        case 1: cc_ok = p.prio == ccn; break;
        case 2: cc_ok = p.prio >= ccn; break;
        default: cc_ok = p_msb; break;
        }
        p.cc = (uint8_t)(ccen && cc_ok);
        if (!has_px) { memset(out, 0, (size_t)width * sizeof(px_t)); has_px = 1; }
        out[x] = p;
    }
    return has_px;
}

/* -------------------------------------------------------------- RBG0 */

static int render_rbg0_line(const vdp2_t *v, const uint16_t *r, int y, int width, px_t *out)
{
    if (!(REG(r, 0x20) & 0x10)) return 0;
    int prio = REG(r, 0xFC) & 7;
    if (!prio) return 0;
    /* Sega Saturn VDP2 rotation parameter table A:
     *   Xst/Yst/Zst, dXst/dYst, dX/dY, Mx/My, KAst/dKAst/dKAx are signed 13.16 (or 11.16)
     *   fixed-point (1.0 == 0x10000); A..F and kx/ky are signed 6.16 fixed-point.
     *   Px/Py/Pz and Cx/Cy/Cz are signed 14-bit integers. */
    uint32_t rpta = (((uint32_t)REG(r, 0xBC) << 16 | REG(r, 0xBE)) & 0x7FFFE) * 2;
    #define FX32(a) ((int64_t)(int32_t)vram32(v, rpta + (a)))
    #define FXMAT(a) ((int64_t)(int32_t)(vram32(v, rpta + (a)) << 6) >> 6)
    int64_t Xst = FX32(0x00), Yst = FX32(0x04), Zst = FX32(0x08);
    int64_t dXst = FX32(0x0C), dYst = FX32(0x10), dX = FX32(0x14), dY = FX32(0x18);
    int64_t A = FXMAT(0x1C), B = FXMAT(0x20), C = FXMAT(0x24), D = FXMAT(0x28), E = FXMAT(0x2C), F = FXMAT(0x30);
    int32_t Px = (int16_t)(vram16(v, rpta + 0x34) << 2) >> 2, Py = (int16_t)(vram16(v, rpta + 0x36) << 2) >> 2;
    int32_t Pz = (int16_t)(vram16(v, rpta + 0x38) << 2) >> 2;
    int32_t Cx = (int16_t)(vram16(v, rpta + 0x3C) << 2) >> 2, Cy = (int16_t)(vram16(v, rpta + 0x3E) << 2) >> 2;
    int32_t Cz = (int16_t)(vram16(v, rpta + 0x40) << 2) >> 2;
    int64_t Mx = FX32(0x44), My = FX32(0x48), kx = FXMAT(0x4C), ky = FXMAT(0x50);
    #undef FX32
    #undef FXMAT
    /* rotation BG uses the NBG plane fetch with RBG's own configuration */
    nbg_cfg_t c;
    memset(&c, 0, sizeof c);
    c.layer = 4;
    c.enabled = 1;
    uint16_t chctlb = REG(r, 0x2A);
    c.colors = (chctlb >> 12) & 7; c.bitmap = (chctlb >> 9) & 1; c.bmsz = (chctlb >> 10) & 1; c.charsize = (chctlb >> 8) & 1;
    uint16_t pncr = REG(r, 0x38);
    c.pn1word = (pncr >> 15) & 1; c.cnsm = (pncr >> 14) & 1; c.sp_prio = (pncr >> 9) & 1; c.sp_cc = (pncr >> 8) & 1;
    c.splt = (pncr >> 5) & 7; c.spcn = pncr & 0x1F;
    c.plsz = (REG(r, 0x3A) >> 8) & 3;
    c.mapofs = REG(r, 0x3E) & 7;
    c.caos = REG(r, 0xE6) & 7;
    c.prio = prio;
    c.transparent_off = (REG(r, 0x20) >> 12) & 1;
    uint32_t page = c.pn1word ? (c.charsize ? 0x800 : 0x2000) : (c.charsize ? 0x1000 : 0x4000);
    for (int i = 0; i < 4; i++) {
        uint16_t m = REG(r, 0x50 + (i >> 1) * 2);
        uint32_t num = (uint32_t)(c.mapofs << 6 | ((m >> ((i & 1) * 8)) & 0x3F));
        if (c.plsz == 1) num &= ~1u; else if (c.plsz == 3) num &= ~3u;
        c.map[i] = (num * page) & 0x7FFFF;
    }
    int64_t xsp = (A * ((Xst + dXst * y) - ((int64_t)Px << 16)) + B * ((Yst + dYst * y) - ((int64_t)Py << 16)) + C * (Zst - ((int64_t)Pz << 16))) >> 16;
    int64_t ysp = (D * ((Xst + dXst * y) - ((int64_t)Px << 16)) + E * ((Yst + dYst * y) - ((int64_t)Py << 16)) + F * (Zst - ((int64_t)Pz << 16))) >> 16;
    int64_t dxp = (A * dX + B * dY) >> 16, dyp = (D * dX + E * dY) >> 16;
    int64_t xp = ((A * ((int64_t)(Px - Cx) << 16) + B * ((int64_t)(Py - Cy) << 16) + C * ((int64_t)(Pz - Cz) << 16)) >> 16) + ((int64_t)Cx << 16) + Mx;
    int64_t yp = ((D * ((int64_t)(Px - Cx) << 16) + E * ((int64_t)(Py - Cy) << 16) + F * ((int64_t)(Pz - Cz) << 16)) >> 16) + ((int64_t)Cy << 16) + My;
    if (!kx) kx = 1 << 16;
    if (!ky) ky = 1 << 16;
    /* Coefficient table (KTCTL bit 0 = enable for RBG0 parameter A, bit 1 = 1-word mode). */
    const uint16_t ktctl = REG(r, 0xB4);
    const int k_enable = (ktctl & 1) != 0;
    const int k_word1 = (ktctl & 2) != 0;
    const int k_mode = (ktctl >> 2) & 3;
    const uint32_t k_base = (uint32_t)(REG(r, 0xB6) & 7) << 17;
    int64_t ka = 0, dkast = 0, dkax = 0;
    if (k_enable) {
        ka = (int64_t)(uint64_t)vram32(v, rpta + 0x54);
        dkast = (int64_t)(int32_t)vram32(v, rpta + 0x58);
        dkax = (int64_t)(int32_t)vram32(v, rpta + 0x5C);
        ka += dkast * y;
    }
    const int win_en = window_enabled(r, L_RBG0);
    int64_t cur_xsp = xsp, cur_ysp = ysp;

    /* Fast path: cell-mode 4bpp/8bpp RBG0 without window (Stage 1..7 3D ground/sky). */
    if (!c.bitmap && !win_en && c.colors <= 1) {
        const int pages_w = (c.plsz & 1) ? 2 : 1;
        const uint32_t plane_w = 512u << (c.plsz & 1), plane_h = 512u << ((c.plsz >> 1) & 1);
        const uint32_t pw_mask = (plane_w << 1) - 1u, ph_mask = (plane_h << 1) - 1u;
        const uint32_t pwx_mask = plane_w - 1u, phy_mask = plane_h - 1u;
        const int cshift = c.charsize ? 4 : 3;
        const uint32_t cmask = c.charsize ? 15u : 7u;
        const int cpp_shift = c.charsize ? 5 : 6;
        const uint32_t pn_shift = c.pn1word ? 1u : 2u;
        const uint32_t page_bytes = 1u << (cpp_shift * 2 + pn_shift);
        const uint32_t caos_base = (uint32_t)c.caos << 8;
        const int sfprmd = (REG(r, 0xEA) >> (2 * c.layer)) & 3;
        const int sfccmd = (REG(r, 0xEE) >> (2 * c.layer)) & 3;
        const uint32_t cell_bytes = (c.colors == 0) ? 32u : 64u;
        const uint32_t cram_mask = g_cram_mask;
        const uint32_t *const clut = g_cram_lut;
        const uint8_t *const vram = v->vram;
        const int transp_off = c.transparent_off;

        uint32_t last_pa = 0xFFFFFFFFu, charnum = 0, pal_base = 0;
        int hf = 0, vf = 0, scc = 0;
        uint8_t prio_val = (uint8_t)c.prio;

        /* When k_enable==0 or dkax==0 (constant coefficient across the scanline — standard
         * Saturn 3D horizon/floor RBG0), hoist coefficient fetch and 64-bit multiplies out
         * of the per-pixel loop! */
        const int line_const_k = (!k_enable || dkax == 0);
        int64_t fx = 0, fy = 0, dfx = 0, dfy = 0;
        if (line_const_k) {
            int64_t lkx = kx, lky = ky;
            if (k_enable) {
                const uint32_t idx = (uint32_t)((uint64_t)ka >> 16) & 0xFFFFu;
                if (k_word1) {
                    uint16_t cw = vram16(v, k_base + ((idx * 2u) & 0x3FFFEu));
                    if (cw & 0x8000) return 0;
                    int64_t kv = (int64_t)((int32_t)(int16_t)(cw << 1) >> 1) << 6;
                    if (k_mode == 0) { lkx = lky = kv; }
                    else if (k_mode == 1) lkx = kv;
                    else if (k_mode == 2) lky = kv;
                } else {
                    uint32_t cd = vram32(v, k_base + ((idx * 4u) & 0x3FFFCu));
                    if (cd & 0x80000000u) return 0;
                    int64_t kv = (int64_t)(int32_t)(cd << 8) >> 8;
                    if (k_mode == 0) { lkx = lky = kv; }
                    else if (k_mode == 1) lkx = kv;
                    else if (k_mode == 2) lky = kv;
                }
            }
            fx = ((lkx * cur_xsp) >> 16) + xp;
            fy = ((lky * cur_ysp) >> 16) + yp;
            dfx = (lkx * dxp) >> 16;
            dfy = (lky * dyp) >> 16;
        }

        memset(out, 0, (size_t)width * sizeof(px_t));
        int has_px = 0;
        for (int x = 0; x < width; x++) {
            uint32_t px, py;
            if (line_const_k) {
                px = (uint32_t)(fx >> 16) & pw_mask;
                py = (uint32_t)(fy >> 16) & ph_mask;
                fx += dfx;
                fy += dfy;
            } else {
                int64_t cur_kx = kx, cur_ky = ky;
                const uint32_t idx = (uint32_t)((uint64_t)ka >> 16) & 0xFFFFu;
                ka += dkax;
                if (k_word1) {
                    uint16_t cw = vram16(v, k_base + ((idx * 2u) & 0x3FFFEu));
                    if (cw & 0x8000) { cur_xsp += dxp; cur_ysp += dyp; continue; }
                    int64_t kv = (int64_t)((int32_t)(int16_t)(cw << 1) >> 1) << 6;
                    if (k_mode == 0) { cur_kx = cur_ky = kv; }
                    else if (k_mode == 1) cur_kx = kv;
                    else if (k_mode == 2) cur_ky = kv;
                } else {
                    uint32_t cd = vram32(v, k_base + ((idx * 4u) & 0x3FFFCu));
                    if (cd & 0x80000000u) { cur_xsp += dxp; cur_ysp += dyp; continue; }
                    int64_t kv = (int64_t)(int32_t)(cd << 8) >> 8;
                    if (k_mode == 0) { cur_kx = cur_ky = kv; }
                    else if (k_mode == 1) cur_kx = kv;
                    else if (k_mode == 2) cur_ky = kv;
                }
                px = (uint32_t)((((cur_kx * cur_xsp) >> 16) + xp) >> 16) & pw_mask;
                py = (uint32_t)((((cur_ky * cur_ysp) >> 16) + yp) >> 16) & ph_mask;
                cur_xsp += dxp;
                cur_ysp += dyp;
            }

            int plane = (int)(((py >= plane_h) << 1) | (px >= plane_w));
            uint32_t xi = px & pwx_mask, yi = py & phy_mask;
            int page = (int)((yi >> 9) * (uint32_t)pages_w + (xi >> 9));
            xi &= 511u; yi &= 511u;
            uint32_t pa = c.map[plane] + (uint32_t)page * page_bytes + ((((yi >> cshift) << cpp_shift) + (xi >> cshift)) << pn_shift);
            if (pa != last_pa) {
                last_pa = pa;
                uint32_t pal;
                int sprio;
                if (!c.pn1word) {
                    uint16_t d1 = vram16(v, pa), d2 = vram16(v, pa + 2);
                    charnum = d2 & 0x7FFF;
                    hf = (d1 >> 14) & 1; vf = (d1 >> 15) & 1;
                    pal = d1 & 0x7F;
                    sprio = (d1 >> 13) & 1; scc = (d1 >> 12) & 1;
                } else {
                    uint16_t d = vram16(v, pa);
                    if (c.colors == 0) pal = (uint32_t)((d >> 12) & 0xF) | (uint32_t)c.splt << 4;
                    else pal = (uint32_t)((d >> 12) & 7) << 4;
                    if (!c.cnsm) {
                        hf = (d >> 10) & 1; vf = (d >> 11) & 1;
                        if (!c.charsize) charnum = (d & 0x3FFu) | (uint32_t)(c.spcn & 0x1F) << 10;
                        else charnum = ((d & 0x3FFu) << 2) | (uint32_t)(c.spcn & 3) | (uint32_t)(c.spcn & 0x1C) << 10;
                    } else {
                        hf = vf = 0;
                        if (!c.charsize) charnum = (d & 0xFFFu) | (uint32_t)(c.spcn & 0x1C) << 10;
                        else charnum = ((d & 0xFFFu) << 2) | (uint32_t)(c.spcn & 3) | (uint32_t)(c.spcn & 0x10) << 10;
                    }
                    sprio = c.sp_prio; scc = c.sp_cc;
                }
                pal_base = (c.colors == 0 ? (pal << 4) : ((pal & 0x70u) << 4)) + caos_base;
                prio_val = (uint8_t)((sfprmd == 1) ? ((c.prio & ~1) | sprio) : c.prio);
            }
            uint32_t dx_cur = xi & cmask, dy_cur = yi & cmask;
            if (hf) dx_cur = cmask - dx_cur;
            if (vf) dy_cur = cmask - dy_cur;
            uint32_t ca = charnum << 5;
            if (c.charsize) ca += (uint32_t)(((dy_cur >= 8) << 1) | (dx_cur >= 8)) * cell_bytes;
            uint32_t dx7 = dx_cur & 7u, dy7 = dy_cur & 7u;
            uint32_t dot;
            if (c.colors == 0) {
                uint8_t b = vram[(ca + ((dy7 << 2) | (dx7 >> 1))) & 0x7FFFFu];
                dot = (dx7 & 1u) ? (b & 0xFu) : (b >> 4);
            } else {
                dot = vram[(ca + ((dy7 << 3) | dx7)) & 0x7FFFFu];
            }
            if (dot || transp_off) {
                uint32_t e = clut[(pal_base | dot) & cram_mask];
                uint8_t msb = (uint8_t)(e >> 31);
                out[x].rgb = e & 0x00FFFFFFu;
                out[x].prio = prio_val;
                out[x].cc = (uint8_t)(sfccmd == 1 ? scc : sfccmd == 3 ? msb : 1);
                has_px = 1;
            }
        }
        return has_px;
    }

    memset(out, 0, (size_t)width * sizeof(px_t));
    int has_px = 0;
    nbg_tcache_t tc = {0};
    for (int x = 0; x < width; x++) {
        int64_t cur_kx = kx, cur_ky = ky;
        if (k_enable) {
            const uint32_t idx = (uint32_t)((uint64_t)ka >> 16) & 0xFFFFu;
            ka += dkax;
            if (k_word1) {
                uint16_t cw = vram16(v, k_base + ((idx * 2u) & 0x3FFFEu));
                if (cw & 0x8000) { cur_xsp += dxp; cur_ysp += dyp; continue; }
                int64_t kv = (int64_t)((int32_t)(int16_t)(cw << 1) >> 1) << 6;
                if (k_mode == 0) { cur_kx = cur_ky = kv; }
                else if (k_mode == 1) cur_kx = kv;
                else if (k_mode == 2) cur_ky = kv;
            } else {
                uint32_t cd = vram32(v, k_base + ((idx * 4u) & 0x3FFFCu));
                if (cd & 0x80000000u) { cur_xsp += dxp; cur_ysp += dyp; continue; }
                int64_t kv = (int64_t)(int32_t)(cd << 8) >> 8;
                if (k_mode == 0) { cur_kx = cur_ky = kv; }
                else if (k_mode == 1) cur_kx = kv;
                else if (k_mode == 2) cur_ky = kv;
            }
        }
        int64_t X = ((cur_kx * cur_xsp) >> 16) + xp;
        int64_t Y = ((cur_ky * cur_ysp) >> 16) + yp;
        cur_xsp += dxp;
        cur_ysp += dyp;
        uint32_t px = (uint32_t)(X >> 16), py = (uint32_t)(Y >> 16);
        px_t p = {0};
        int ok = c.bitmap ? nbg_bitmap_dot(v, r, &c, px, py, &p) : nbg_cell_dot(v, r, &c, px, py, &p, &tc);
        if (!ok || (win_en && window_masked(v, r, L_RBG0, x, y))) continue;
        out[x] = p;
        has_px = 1;
    }
    return has_px;
}

/* ------------------------------------------------------------ compose */

static inline uint32_t blend(uint32_t top, uint32_t under, int ratio, int add)
{
    if (add) {
        uint32_t r = ((top >> 16) & 0xFFu) + ((under >> 16) & 0xFFu);
        uint32_t g = ((top >> 8) & 0xFFu) + ((under >> 8) & 0xFFu);
        uint32_t b = (top & 0xFFu) + (under & 0xFFu);
        if (r > 255u) r = 255u;
        if (g > 255u) g = 255u;
        if (b > 255u) b = 255u;
        return (r << 16) | (g << 8) | b;
    }
    if (ratio == 0) return top;
    const uint32_t a = (uint32_t)(32 - ratio), b = (uint32_t)ratio;
    const uint32_t rb = (((top & 0x00FF00FFu) * a + (under & 0x00FF00FFu) * b) >> 5) & 0x00FF00FFu;
    const uint32_t g  = (((top & 0x0000FF00u) * a + (under & 0x0000FF00u) * b) >> 5) & 0x0000FF00u;
    return rb | g;
}

static inline uint32_t apply_co(uint32_t rgb, int orr, int og, int ob)
{
    int R = (int)((rgb >> 16) & 0xFF) + orr;
    int G = (int)((rgb >> 8) & 0xFF) + og;
    int B = (int)(rgb & 0xFF) + ob;
    R = R < 0 ? 0 : R > 255 ? 255 : R;
    G = G < 0 ? 0 : G > 255 ? 255 : G;
    B = B < 0 ? 0 : B > 255 ? 255 : B;
    return (uint32_t)(R << 16 | G << 8 | B);
}

static void vdp2_render_band(saturn_t *s, int y_start, int y_end, int y_step,
                             const uint8_t *spr_fb, int spr_die)
{
    vdp2_t *v = &s->vdp2;
    const int width = v->disp_width;
    px_t lay_buf[L_COUNT * 704];
    px_t *lay[L_COUNT];
    for (int l = 0; l < L_COUNT; l++) lay[l] = lay_buf + (size_t)l * (size_t)width;
    static const int cc_bit[L_COUNT] = {0, 1, 2, 3, 4, 6};
    static const int co_bit[L_COUNT + 1] = {0, 1, 2, 3, 4, 6, 5};

    const int dd_interlace = ((v->regs[0] >> 6) & 3) == 3;
    for (int y = y_start; y < y_end; y += y_step) {
        const int lr_y = dd_interlace ? (y >> 1) : y;
        const uint16_t *r = v->line_regs_valid[lr_y] ? v->line_regs[lr_y] : v->regs;
        uint32_t *dst = v->frame + (size_t)y * (size_t)width;
        if (!(REG(r, 0x00) & 0x8000)) {                 /* display off */
            memset(dst, 0, (size_t)width * 4);
            continue;
        }
        const uint16_t bgon = REG(r, 0x20);
        int active[L_COUNT];
        int nactive = 0;

        /* Render only enabled layers and omit completely transparent rows from compositing. */
        if (render_sprite_line(s, r, y, width, spr_fb, spr_die, lay[L_SPR]))
            active[nactive++] = L_SPR;

        if ((bgon & 0x10) && render_rbg0_line(v, r, y, width, lay[L_RBG0]))
            active[nactive++] = L_RBG0;

        for (int n = 0; n < 4; n++) {
            if ((bgon & (1u << n)) && render_nbg_line(v, r, n, y, width, lay[n]))
                active[nactive++] = n;
        }

        /* Hoist per-line color offset, ratio and CC parameters out of the x loop. */
        const uint16_t co_en_reg = REG(r, 0x110), co_sel_reg = REG(r, 0x112);
        const int coa_r = (int16_t)(REG(r, 0x114) << 7) >> 7;
        const int coa_g = (int16_t)(REG(r, 0x116) << 7) >> 7;
        const int coa_b = (int16_t)(REG(r, 0x118) << 7) >> 7;
        const int cob_r = (int16_t)(REG(r, 0x11A) << 7) >> 7;
        const int cob_g = (int16_t)(REG(r, 0x11C) << 7) >> 7;
        const int cob_b = (int16_t)(REG(r, 0x11E) << 7) >> 7;
        int co_en[L_COUNT + 1], co_r[L_COUNT + 1], co_g[L_COUNT + 1], co_b[L_COUNT + 1];
        int any_co = 0;
        for (int l = 0; l <= L_COUNT; l++) {
            co_en[l] = (co_en_reg >> co_bit[l]) & 1;
            if ((co_sel_reg >> co_bit[l]) & 1) { co_r[l] = cob_r; co_g[l] = cob_g; co_b[l] = cob_b; }
            else { co_r[l] = coa_r; co_g[l] = coa_g; co_b[l] = coa_b; }
            if (co_en[l] && (co_r[l] | co_g[l] | co_b[l]) == 0) co_en[l] = 0;
            any_co |= co_en[l];
        }
        const int l_ratio[L_COUNT] = {
            REG(r, 0x108) & 0x1F, (REG(r, 0x108) >> 8) & 0x1F,
            REG(r, 0x10A) & 0x1F, (REG(r, 0x10A) >> 8) & 0x1F,
            REG(r, 0x10C) & 0x1F, 0
        };

        /* back screen & line color screen */
        uint32_t bkta = (((uint32_t)REG(r, 0xAC) << 16 | REG(r, 0xAE)) & 0x7FFFF) * 2;
        uint32_t back = rgb555(vram16(v, (REG(r, 0xAC) & 0x8000) ? bkta + (uint32_t)y * 2 : bkta));
        uint32_t back_co = co_en[L_COUNT] ? apply_co(back, co_r[L_COUNT], co_g[L_COUNT], co_b[L_COUNT]) : back;
        const uint16_t lnclen = REG(r, 0xE8);
        uint32_t lncl = 0;
        if (lnclen & 0x3Fu) {
            uint32_t lcta_reg = ((uint32_t)REG(r, 0xA8) << 16) | REG(r, 0xAA);
            uint32_t lcta = (lcta_reg & 0x7FFFFu) * 2u;
            uint16_t lc_entry = vram16(v, (lcta_reg & 0x80000000u) ? lcta + (uint32_t)y * 2u : lcta);
            uint8_t lc_msb;
            lncl = cram_color(v, r, lc_entry & 0x7FFu, &lc_msb);
        }
        const uint16_t ccctl = REG(r, 0xEC);
        const int cc_add = (ccctl >> 8) & 1;

        if (!any_co && (ccctl & 0x7Fu) == 0) {
            /* Fast path: no active color offset and no color calculation on this scanline. */
            for (int x = 0; x < width; x++) {
                int top = -1, tp = 0, shadow = 0;
                for (int k = 0; k < nactive; k++) {
                    int l = active[k];
                    const px_t *p = &lay[l][x];
                    if (!p->prio) continue;
                    if (l == L_SPR && p->shadow) { shadow = 1; continue; }
                    if (p->prio > tp) { top = l; tp = p->prio; }
                }
                if (top < 0) { dst[x] = back; continue; }
                uint32_t col = lay[top][x].rgb;
                if (shadow && top != L_SPR) col = (col >> 1) & 0x7F7F7F;
                dst[x] = col;
            }
        } else {
            for (int x = 0; x < width; x++) {
                int top = -1, second = -1, tp = 0, sp = 0;
                int shadow = 0;
                for (int k = 0; k < nactive; k++) {
                    int l = active[k];
                    const px_t *p = &lay[l][x];
                    if (!p->prio) continue;
                    if (l == L_SPR && p->shadow) { shadow = 1; continue; }
                    if (p->prio > tp) { second = top; sp = tp; top = l; tp = p->prio; }
                    else if (p->prio > sp) { second = l; sp = p->prio; }
                }
                if (top < 0) { dst[x] = back_co; continue; }
                uint32_t col = lay[top][x].rgb;
                if (co_en[top]) col = apply_co(col, co_r[top], co_g[top], co_b[top]);
                int cc_layer_en = top == L_SPR ? lay[top][x].cc : ((ccctl >> cc_bit[top]) & 1) && lay[top][x].cc;
                if (cc_layer_en) {
                    int ratio = top == L_SPR ? lay[top][x].ratio : l_ratio[top];
                    if (cc_add || ratio != 0) {
                        uint32_t under;
                        if ((lnclen >> top) & 1) {
                            under = lncl;
                        } else if (second >= 0) {
                            under = lay[second][x].rgb;
                            if (co_en[second]) under = apply_co(under, co_r[second], co_g[second], co_b[second]);
                        } else {
                            under = back_co;
                        }
                        col = blend(col, under, ratio, cc_add);
                    }
                }
                if (shadow && top != L_SPR) col = (col >> 1) & 0x7F7F7F;
                dst[x] = col;
            }
        }
    }
}

#if !defined(_WIN32)
#ifdef __SWITCH__
#define VDP2_WORKERS 2
#else
#define VDP2_WORKERS 3
#endif
typedef struct {
    saturn_t sat_snap;          /* only vdp2 + vdp1.fb/tvmr are populated for async render */
    uint8_t vdp1_fb512[0x80000];
    int vdp1_die;
    uint32_t *frame_buf[2];
    int back_idx;
    int pending;
    int out_w, out_h;
    pthread_mutex_t mu;
    pthread_cond_t cv_go;
    pthread_cond_t cv_done;
    pthread_t th[VDP2_WORKERS];
    int y0[VDP2_WORKERS], y1[VDP2_WORKERS];
    uint64_t gen;
    int remaining;
    int started;
} vdp2_pool_t;

static vdp2_pool_t g_vdp2_pool;

static void *vdp2_worker_fn(void *arg)
{
    int id = (int)(intptr_t)arg;
    uint64_t seen = 0;
    for (;;) {
        pthread_mutex_lock(&g_vdp2_pool.mu);
        while (g_vdp2_pool.gen == seen)
            pthread_cond_wait(&g_vdp2_pool.cv_go, &g_vdp2_pool.mu);
        seen = g_vdp2_pool.gen;
        int y0 = g_vdp2_pool.y0[id], y1 = g_vdp2_pool.y1[id];
        pthread_mutex_unlock(&g_vdp2_pool.mu);

        if (y0 < y1) {
            const uint8_t *sfb = g_vdp2_pool.vdp1_die ? g_vdp2_pool.vdp1_fb512
                                                      : g_vdp2_pool.sat_snap.vdp1.fb[g_vdp2_pool.sat_snap.vdp1.draw_fb ^ 1];
            vdp2_render_band(&g_vdp2_pool.sat_snap, y0, y1, VDP2_WORKERS, sfb, g_vdp2_pool.vdp1_die);
        }

        pthread_mutex_lock(&g_vdp2_pool.mu);
        if (--g_vdp2_pool.remaining == 0)
            pthread_cond_signal(&g_vdp2_pool.cv_done);
        pthread_mutex_unlock(&g_vdp2_pool.mu);
    }
    return NULL;
}

static void vdp2_pool_init(saturn_t *s)
{
    if (g_vdp2_pool.started) return;
    g_vdp2_pool.frame_buf[0] = s->vdp2.frame;
    g_vdp2_pool.frame_buf[1] = (uint32_t *)calloc(704 * 512, 4);
    g_vdp2_pool.back_idx = 1;
    pthread_mutex_init(&g_vdp2_pool.mu, NULL);
    pthread_cond_init(&g_vdp2_pool.cv_go, NULL);
    pthread_cond_init(&g_vdp2_pool.cv_done, NULL);
    for (int i = 0; i < VDP2_WORKERS; i++)
        pthread_create(&g_vdp2_pool.th[i], NULL, vdp2_worker_fn, (void *)(intptr_t)i);
    g_vdp2_pool.started = 1;
}

void vdp2_sync(saturn_t *s)
{
    if (!g_vdp2_pool.started || !g_vdp2_pool.pending) return;
    pthread_mutex_lock(&g_vdp2_pool.mu);
    while (g_vdp2_pool.remaining > 0)
        pthread_cond_wait(&g_vdp2_pool.cv_done, &g_vdp2_pool.mu);
    pthread_mutex_unlock(&g_vdp2_pool.mu);
    g_vdp2_pool.pending = 0;
    if (s) {
        s->vdp2.frame = g_vdp2_pool.frame_buf[g_vdp2_pool.back_idx];
        s->vdp2.frame_w = g_vdp2_pool.out_w;
        s->vdp2.frame_h = g_vdp2_pool.out_h;
        g_vdp2_pool.back_idx ^= 1;
    }
}
#else
void vdp2_sync(saturn_t *s) { (void)s; }
#endif

void vdp2_render_frame(saturn_t *s)
{
    vdp2_t *v = &s->vdp2;
    const int width = v->disp_width;
    const int dd_interlace = ((v->regs[0] >> 6) & 3) == 3;
    const int height = dd_interlace ? (v->disp_lines * 2) : v->disp_lines;
    vlog_compose(s);
    if (s->skip_video == 2) {
        v->frame_w = width;
        v->frame_h = height;
        memset(v->line_regs_valid, 0, sizeof v->line_regs_valid);
        v->line_regs_used = 0;
        return;
    }
#if !defined(_WIN32)
    vdp2_pool_init(s);
    /* Wait for previous frame's async VDP2 render (normally already done while CPU ran!)
     * and publish it as the front buffer. */
    vdp2_sync(s);

    /* Snapshot only dirty 8 KB VDP2 VRAM chunks + active line_regs + displayed VDP1 FB lines. */
    vdp2_t *sv = &g_vdp2_pool.sat_snap.vdp2;
    vdp1_t *sv1 = &g_vdp2_pool.sat_snap.vdp1;
    uint64_t dm = v->vram_dirty;
    v->vram_dirty = 0;
    while (dm) {
        int c = __builtin_ctzll(dm);
        dm &= dm - 1;
        memcpy(sv->vram + ((size_t)c << 13), v->vram + ((size_t)c << 13), 8192);
    }
    if (v->cram_dirty) {
        memcpy(sv->cram, v->cram, sizeof v->cram);
    }
    memcpy(sv->regs, v->regs, sizeof v->regs);
    if (v->line_regs_used) {
        memcpy(sv->line_regs, v->line_regs, (size_t)v->disp_lines * sizeof v->line_regs[0]);
        memcpy(sv->line_regs_valid, v->line_regs_valid, (size_t)v->disp_lines);
    } else {
        memset(sv->line_regs_valid, 0, (size_t)v->disp_lines);
    }
    sv->disp_width = v->disp_width;
    sv->disp_lines = v->disp_lines;
    sv->frame = g_vdp2_pool.frame_buf[g_vdp2_pool.back_idx];
    sv1->tvmr = s->vdp1.tvmr;
    sv1->draw_fb = s->vdp1.draw_fb;
    int spr_die = 0;
    const uint8_t *src_fb = vdp1_fb_ptr(s, s->vdp1.draw_fb ^ 1, &spr_die);
    g_vdp2_pool.vdp1_die = spr_die;
    if (spr_die) {
        size_t fb_bytes = (size_t)height * 1024u;
        if (fb_bytes > sizeof g_vdp2_pool.vdp1_fb512) fb_bytes = sizeof g_vdp2_pool.vdp1_fb512;
        memcpy(g_vdp2_pool.vdp1_fb512, src_fb, fb_bytes);
    } else {
        size_t fb_bytes = (size_t)v->disp_lines * 1024u;
        if (fb_bytes > sizeof sv1->fb[0]) fb_bytes = sizeof sv1->fb[0];
        memcpy(sv1->fb[sv1->draw_fb ^ 1], src_fb, fb_bytes);
    }

    if (v->cram_dirty) {
        vdp2_build_cram_lut(sv);
        v->cram_dirty = 0;
    }
    g_vdp2_pool.out_w = width;
    g_vdp2_pool.out_h = height;

    pthread_mutex_lock(&g_vdp2_pool.mu);
    for (int i = 0; i < VDP2_WORKERS; i++) {
        g_vdp2_pool.y0[i] = i;
        g_vdp2_pool.y1[i] = height;
    }
    g_vdp2_pool.remaining = VDP2_WORKERS;
    g_vdp2_pool.pending = 1;
    g_vdp2_pool.gen++;
    pthread_cond_broadcast(&g_vdp2_pool.cv_go);
    pthread_mutex_unlock(&g_vdp2_pool.mu);
#if !defined(RG_SDL2) && !defined(__SWITCH__) && !defined(__ANDROID__)
    /* On desktop, wait synchronously (~0.25 ms across 3 threads) to eliminate 1 full frame of
     * async software-VDP2 input latency. Handhelds and Android keep async overlap for throughput. */
    vdp2_sync(s);
#else
    if (v->frame_w == 0) { v->frame_w = width; v->frame_h = height; }
#endif
#else
    if (v->cram_dirty) {
        vdp2_build_cram_lut(v);
        v->cram_dirty = 0;
    }
    v->frame_w = width;
    v->frame_h = height;
    int spr_die = 0;
    const uint8_t *src_fb = vdp1_fb_ptr(s, s->vdp1.draw_fb ^ 1, &spr_die);
    vdp2_render_band(s, 0, height, 1, src_fb, spr_die);
#endif
    memset(v->line_regs_valid, 0, sizeof v->line_regs_valid);
    v->line_regs_used = 0;
}
