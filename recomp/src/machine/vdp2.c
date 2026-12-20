/* FireHearth recomp: VDP2, registers and the software reference renderer.
 *
 * Renders NBG0-NBG3 (cell and bitmap modes, scroll, NBG0/1 zoom, line scroll, vertical cell
 * scroll), RBG0 (rotation parameter A, per-line coefficients off), the VDP1 sprite layer, the
 * back screen, windows W0/W1 (+ line windows), priorities, colour calculation (ratio / add),
 * shadow and colour offset. Registers are sampled per scanline so raster effects work. */
#include "saturn.h"
#include "video_log.h"

#include <string.h>

#define REG(r, off) ((r)[(off) >> 1])

enum { L_NBG0, L_NBG1, L_NBG2, L_NBG3, L_RBG0, L_SPR, L_COUNT };

typedef struct {
    uint32_t rgb;               /* 0x00RRGGBB */
    uint8_t prio;               /* 0 = transparent */
    uint8_t cc;                 /* colour calculation enabled for this pixel */
    uint8_t ratio;              /* 0..31 */
    uint8_t shadow;             /* sprite shadow pixel */
    uint8_t msb;                /* colour data MSB (for special functions) */
} px_t;

void vdp2_reset(saturn_t *s)
{
    vdp2_t *v = &s->vdp2;
    memset(v->vram, 0, sizeof v->vram);
    memset(v->cram, 0, sizeof v->cram);
    memset(v->regs, 0, sizeof v->regs);
    memset(v->line_regs_valid, 0, sizeof v->line_regs_valid);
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
    v->regs[off >> 1] = val;
    if (off == 0x000) update_mode(v);
}

void vdp2_latch_line(saturn_t *s, int line)
{
    vdp2_t *v = &s->vdp2;
    if (line < 0 || line >= 256) return;
    memcpy(v->line_regs[line], v->regs, sizeof v->regs);
    v->line_regs_valid[line] = 1;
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

static uint32_t cram_color(const vdp2_t *v, const uint16_t *r, uint32_t idx, uint8_t *msb)
{
    int mode = (REG(r, 0x0E) >> 12) & 3;
    if (mode == 2) {
        uint32_t a = (idx & 0x3FF) * 4;
        uint32_t c = (uint32_t)v->cram[a] << 24 | v->cram[a + 1] << 16 | v->cram[a + 2] << 8 | v->cram[a + 3];
        *msb = (uint8_t)(c >> 31);
        return (c & 0xFF) << 16 | (c & 0xFF00) | ((c >> 16) & 0xFF);
    }
    uint32_t a = (idx & (mode == 1 ? 0x7FF : 0x3FF)) * 2;
    uint16_t c = (uint16_t)(v->cram[a] << 8 | v->cram[a + 1]);
    *msb = (uint8_t)(c >> 15);
    return rgb555(c);
}

/* --------------------------------------------------------------- windows */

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

/* Fetch one dot of a cell-mode layer at plane coordinates (px, py) (wrapping over 4 planes). */
static int nbg_cell_dot(const vdp2_t *v, const uint16_t *r, const nbg_cfg_t *c, uint32_t px, uint32_t py, px_t *out)
{
    const int pages_w = (c->plsz & 1) ? 2 : 1, pages_h = (c->plsz & 2) ? 2 : 1;
    const uint32_t plane_w = 512u * (uint32_t)pages_w, plane_h = 512u * (uint32_t)pages_h;
    px &= 2 * plane_w - 1;
    py &= 2 * plane_h - 1;
    int plane = (int)((py >= plane_h) * 2 + (px >= plane_w));
    uint32_t x = px % plane_w, y = py % plane_h;
    int page = (int)((y / 512) * (uint32_t)pages_w + x / 512);
    x &= 511; y &= 511;
    const int cpp = c->charsize ? 32 : 64;              /* characters per page row */
    const int csz = c->charsize ? 16 : 8;
    uint32_t cx = x / (uint32_t)csz, cy = y / (uint32_t)csz;
    uint32_t pn_size = c->pn1word ? 2 : 4;
    uint32_t page_bytes = (uint32_t)(cpp * cpp) * pn_size;
    uint32_t pa = c->map[plane] + (uint32_t)page * page_bytes + (cy * (uint32_t)cpp + cx) * pn_size;
    uint32_t charnum, pal;
    int hf, vf, sprio, scc;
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
    int dx = (int)(x % (uint32_t)csz), dy = (int)(y % (uint32_t)csz);
    if (hf) dx = csz - 1 - dx;
    if (vf) dy = csz - 1 - dy;
    const int bits = kDotBits[c->colors > 4 ? 4 : c->colors];
    const uint32_t cell_bytes = 8u * 8u * (uint32_t)bits / 8u;
    uint32_t ca = charnum * 0x20;
    if (csz == 16) ca += (uint32_t)((dy >= 8) * 2 + (dx >= 8)) * cell_bytes;
    dx &= 7; dy &= 7;
    uint32_t dot_index = (uint32_t)(dy * 8 + dx);
    uint32_t dot;
    switch (bits) {
    case 4: { uint8_t b = v->vram[(ca + dot_index / 2) & 0x7FFFF]; dot = (dx & 1) ? (b & 0xF) : (b >> 4); break; }
    case 8: dot = v->vram[(ca + dot_index) & 0x7FFFF]; break;
    case 16: dot = vram16(v, ca + dot_index * 2); break;
    default: dot = vram32(v, ca + dot_index * 4); break;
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
    out->msb = msb;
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
    out->msb = msb;
    int sfccmd = (REG(r, 0xEE) >> (2 * c->layer)) & 3;
    out->cc = (uint8_t)(sfccmd == 1 ? c->bm_scc : sfccmd == 3 ? msb : 1);
    return 1;
}

static void render_nbg_line(const vdp2_t *v, const uint16_t *r, int n, int y, int width, px_t *out)
{
    nbg_cfg_t c;
    nbg_config(r, n, &c);
    if (!c.enabled || !c.prio) return;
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
            if (scrctl & 2) { sx = (int64_t)((vram32(v, a) >> 8) & 0x7FFFF) << 8; a += 4; }
            if (scrctl & 4) { sy = (int64_t)((vram32(v, a) >> 8) & 0x7FFFF) << 8; a += 4; line_y = 1; }
            if (scrctl & 8) { dx = (int64_t)((vram32(v, a) >> 8) & 0x7FF) << 8; if (!dx) dx = 0x10000; }
        }
        if (!line_y) sy += (int64_t)y * dy;
    } else {
        uint32_t base = n == 2 ? 0x90 : 0x94;
        sx = (int64_t)(REG(r, base) & 0x7FF) << 16;
        sy = ((int64_t)(REG(r, base + 2) & 0x7FF) + y) << 16;
    }
    for (int x = 0; x < width; x++) {
        uint32_t px = (uint32_t)((sx + (int64_t)x * dx) >> 16), py = (uint32_t)(sy >> 16);
        px_t p;
        memset(&p, 0, sizeof p);
        int ok = (c.bitmap && n < 2) ? nbg_bitmap_dot(v, r, &c, px, py, &p) : nbg_cell_dot(v, r, &c, px, py, &p);
        if (!ok) continue;
        if (window_masked(v, r, n, x, y)) continue;
        out[x] = p;
    }
}

/* ------------------------------------------------------------ sprites */

static void render_sprite_line(const saturn_t *s, const uint16_t *r, int y, int width, px_t *out)
{
    const vdp2_t *v = &s->vdp2;
    const vdp1_t *v1 = &s->vdp1;
    const uint8_t *fb = v1->fb[v1->draw_fb ^ 1];
    uint16_t spctl = REG(r, 0xE0);
    int type = spctl & 0xF, clmd = (spctl >> 5) & 1;
    int caos = (REG(r, 0xE6) >> 4) & 7;
    int ccen = (REG(r, 0xEC) >> 6) & 1;
    int cccs = (spctl >> 12) & 3, ccn = (spctl >> 8) & 7;
    const int eight = (v1->tvmr & 1) != 0;
    if (y >= 256) return;
    for (int x = 0; x < width; x++) {
        uint16_t pix;
        if (eight) pix = fb[y * 1024 + x];
        else pix = (uint16_t)(fb[(y * 512 + x) * 2] << 8 | fb[(y * 512 + x) * 2 + 1]);
        if (!pix) continue;
        if (window_masked(v, r, L_SPR, x, y)) continue;
        px_t p;
        memset(&p, 0, sizeof p);
        int pr = 0, cc = 0;
        uint32_t dc;
        if (!eight && clmd && (pix & 0x8000)) {         /* RGB sprite pixel */
            p.rgb = rgb555(pix);
            p.msb = 1;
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
            p.rgb = cram_color(v, r, dc + ((uint32_t)caos << 8), &p.msb);
        }
        p.prio = (uint8_t)((REG(r, 0xF0 + (pr >> 1) * 2) >> ((pr & 1) * 8)) & 7);
        if (!p.prio) continue;
        p.ratio = (uint8_t)((REG(r, 0x100 + (cc >> 1) * 2) >> ((cc & 1) * 8)) & 0x1F);
        int cc_ok = 0;
        switch (cccs) {
        case 0: cc_ok = p.prio <= ccn; break;
        case 1: cc_ok = p.prio == ccn; break;
        case 2: cc_ok = p.prio >= ccn; break;
        default: cc_ok = p.msb; break;
        }
        p.cc = (uint8_t)(ccen && cc_ok);
        out[x] = p;
    }
}

/* -------------------------------------------------------------- RBG0 */

static void render_rbg0_line(const vdp2_t *v, const uint16_t *r, int y, int width, px_t *out)
{
    if (!(REG(r, 0x20) & 0x10)) return;
    int prio = REG(r, 0xFC) & 7;
    if (!prio) return;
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
        ka = (int64_t)(int32_t)vram32(v, rpta + 0x54);
        dkast = (int64_t)(int32_t)vram32(v, rpta + 0x58);
        dkax = (int64_t)(int32_t)vram32(v, rpta + 0x5C);
        ka += dkast * y;
    }
    for (int x = 0; x < width; x++) {
        int64_t cur_kx = kx, cur_ky = ky;
        if (k_enable) {
            const int32_t idx = (int32_t)(ka >> 16);
            ka += dkax;
            if (k_word1) {
                uint16_t cw = vram16(v, k_base + ((uint32_t)(idx * 2) & 0x7FFFE));
                if (cw & 0x8000) continue;
                int64_t kv = (int64_t)((int32_t)(int16_t)(cw << 1) >> 1) << 6;
                if (k_mode == 0) { cur_kx = cur_ky = kv; }
                else if (k_mode == 1) cur_kx = kv;
                else if (k_mode == 2) cur_ky = kv;
            } else {
                uint32_t cd = vram32(v, k_base + ((uint32_t)(idx * 4) & 0x7FFFC));
                if (cd & 0x80000000u) continue;
                int64_t kv = (int64_t)(int32_t)(cd << 8) >> 8;
                if (k_mode == 0) { cur_kx = cur_ky = kv; }
                else if (k_mode == 1) cur_kx = kv;
                else if (k_mode == 2) cur_ky = kv;
            }
        }
        int64_t X = ((cur_kx * (xsp + dxp * x)) >> 16) + xp;
        int64_t Y = ((cur_ky * (ysp + dyp * x)) >> 16) + yp;
        uint32_t px = (uint32_t)(X >> 16), py = (uint32_t)(Y >> 16);
        px_t p;
        memset(&p, 0, sizeof p);
        int ok = c.bitmap ? nbg_bitmap_dot(v, r, &c, px, py, &p) : nbg_cell_dot(v, r, &c, px, py, &p);
        if (!ok || window_masked(v, r, L_RBG0, x, y)) continue;
        out[x] = p;
    }
}

/* ------------------------------------------------------------ compose */

static uint32_t color_offset(const uint16_t *r, int layer, uint32_t rgb)
{
    static const int bit[L_COUNT + 1] = {0, 1, 2, 3, 4, 6, 5};
    uint16_t en = REG(r, 0x110), sel = REG(r, 0x112);
    if (!((en >> bit[layer]) & 1)) return rgb;
    int b = (sel >> bit[layer]) & 1;
    int orr = (int16_t)(REG(r, b ? 0x11A : 0x114) << 7) >> 7;
    int og = (int16_t)(REG(r, b ? 0x11C : 0x116) << 7) >> 7;
    int ob = (int16_t)(REG(r, b ? 0x11E : 0x118) << 7) >> 7;
    int R = (int)((rgb >> 16) & 0xFF) + orr, G = (int)((rgb >> 8) & 0xFF) + og, B = (int)(rgb & 0xFF) + ob;
    R = R < 0 ? 0 : R > 255 ? 255 : R;
    G = G < 0 ? 0 : G > 255 ? 255 : G;
    B = B < 0 ? 0 : B > 255 ? 255 : B;
    return (uint32_t)(R << 16 | G << 8 | B);
}

static uint32_t blend(uint32_t top, uint32_t under, int ratio, int add)
{
    uint32_t out = 0;
    for (int sh = 0; sh <= 16; sh += 8) {
        int a = (int)((top >> sh) & 0xFF), b = (int)((under >> sh) & 0xFF), c;
        if (add) { c = a + b; if (c > 255) c = 255; }
        else c = (a * (32 - ratio) + b * ratio) / 32;
        out |= (uint32_t)c << sh;
    }
    return out;
}

static int layer_ratio(const uint16_t *r, int layer)
{
    switch (layer) {
    case L_NBG0: return REG(r, 0x108) & 0x1F;
    case L_NBG1: return (REG(r, 0x108) >> 8) & 0x1F;
    case L_NBG2: return REG(r, 0x10A) & 0x1F;
    case L_NBG3: return (REG(r, 0x10A) >> 8) & 0x1F;
    case L_RBG0: return REG(r, 0x10C) & 0x1F;
    default: return 0;
    }
}

void vdp2_render_frame(saturn_t *s)
{
    vdp2_t *v = &s->vdp2;
    const int width = v->disp_width;
    const int height = v->disp_lines;
    static px_t lay[L_COUNT][704];
    vlog_compose(s);
    v->frame_w = width;
    v->frame_h = height;
    for (int y = 0; y < height; y++) {
        const uint16_t *r = v->line_regs_valid[y] ? v->line_regs[y] : v->regs;
        uint32_t *dst = v->frame + (size_t)y * (size_t)width;
        if (!(REG(r, 0x00) & 0x8000)) {                 /* display off */
            memset(dst, 0, (size_t)width * 4);
            continue;
        }
        memset(lay, 0, sizeof lay);
        for (int n = 0; n < 4; n++) render_nbg_line(v, r, n, y, width, lay[n]);
        render_rbg0_line(v, r, y, width, lay[L_RBG0]);
        render_sprite_line(s, r, y, width, lay[L_SPR]);

        /* back screen */
        uint32_t bkta = (((uint32_t)REG(r, 0xAC) << 16 | REG(r, 0xAE)) & 0x7FFFF) * 2;
        uint32_t back = rgb555(vram16(v, (REG(r, 0xAC) & 0x8000) ? bkta + (uint32_t)y * 2 : bkta));
        const uint16_t ccctl = REG(r, 0xEC);
        static const int cc_bit[L_COUNT] = {0, 1, 2, 3, 4, 6};
        static const int order[L_COUNT] = {L_SPR, L_RBG0, L_NBG0, L_NBG1, L_NBG2, L_NBG3};
        for (int x = 0; x < width; x++) {
            int top = -1, second = -1, tp = 0, sp = 0;
            int shadow = 0;
            for (int k = 0; k < L_COUNT; k++) {
                int l = order[k];
                const px_t *p = &lay[l][x];
                if (!p->prio) continue;
                if (l == L_SPR && p->shadow) { shadow = 1; continue; }
                if (p->prio > tp) { second = top; sp = tp; top = l; tp = p->prio; }
                else if (p->prio > sp) { second = l; sp = p->prio; }
            }
            uint32_t col, under;
            if (top < 0) { dst[x] = color_offset(r, L_COUNT, back) ; continue; }
            col = lay[top][x].rgb;
            under = second >= 0 ? lay[second][x].rgb : back;
            int cc_layer_en = top == L_SPR ? lay[top][x].cc : ((ccctl >> cc_bit[top]) & 1) && lay[top][x].cc;
            if (cc_layer_en) {
                int ratio = top == L_SPR ? lay[top][x].ratio : layer_ratio(r, top);
                if (second >= 0) under = color_offset(r, second, under);
                col = blend(color_offset(r, top, col), under, ratio, (ccctl >> 8) & 1);
            } else {
                col = color_offset(r, top, col);
            }
            if (shadow && top != L_SPR) col = (col >> 1) & 0x7F7F7F;
            dst[x] = col;
        }
    }
    memset(v->line_regs_valid, 0, sizeof v->line_regs_valid);
}
