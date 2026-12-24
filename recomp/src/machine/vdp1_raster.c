/* FireHearth recomp: VDP1 jobs (see vdp1_raster.h). This file is the definition of how a
 * VDP1 pixel is produced; shaders/vdp1_raster.comp mirrors it for the GPU. */
#include "vdp1_raster.h"

#include <stdlib.h>
#include <string.h>

static inline uint16_t vr16(const uint8_t *vram, uint32_t a) { a &= 0x7FFFE; return (uint16_t)(vram[a] << 8 | vram[a + 1]); }

/* ------------------------------------------------------------ destination */

static inline uint16_t fb_get(const v1_target_t *d, int x, int y)
{
    const size_t i = (size_t)y * (size_t)(V1_FB_W * d->scale) + (size_t)x;
    if (d->ne) return d->ne[i];
    return (uint16_t)(d->be[i * 2] << 8 | d->be[i * 2 + 1]);
}

static inline void fb_put(const v1_target_t *d, int x, int y, uint16_t c)
{
    const size_t i = (size_t)y * (size_t)(V1_FB_W * d->scale) + (size_t)x;
    if (d->ne) { d->ne[i] = c; return; }
    d->be[i * 2] = (uint8_t)(c >> 8);
    d->be[i * 2 + 1] = (uint8_t)c;
}

static inline int target_h(const v1_target_t *d) { return d->fb_h > 0 ? d->fb_h : V1_FB_H; }

void v1_erase(const v1_target_t *dst, int x0, int y0, int x1, int y1, uint16_t value)
{
    const int n = dst->scale, fb_h = target_h(dst);
    if (x1 > V1_FB_W) x1 = V1_FB_W;
    if (y1 >= fb_h) y1 = fb_h - 1;
    if (x0 >= x1 || y0 > y1) return;
    if (value == 0 && !dst->ne) {
        const size_t stride = (size_t)(V1_FB_W * n) * 2u;
        const size_t row_bytes = (size_t)((x1 - x0) * n) * 2u;
        const size_t x_off = (size_t)(x0 * n) * 2u;
        for (int y = y0 * n; y < (y1 + 1) * n; y++)
            memset(dst->be + (size_t)y * stride + x_off, 0, row_bytes);
        return;
    }
    for (int y = y0 * n; y < (y1 + 1) * n; y++)
        for (int x = x0 * n; x < x1 * n; x++) fb_put(dst, x, y, value);
}

/* ---------------------------------------------------------------- pixels */

static inline int clip_ok(const v1_target_t *dst, const v1_cmd_t *c, int x, int y)
{
    const int n = dst->scale, fb_h = target_h(dst);
    if (x < 0 || y < 0 || x >= V1_FB_W * n || y >= fb_h * n) return 0;
    if (x > (c->sys_clip_x + 1) * n - 1 || y > (c->sys_clip_y + 1) * n - 1) return 0;
    if (c->cmd_mode & 0x400) {                          /* user clipping */
        int in = x >= c->uclip_x0 * n && x <= (c->uclip_x1 + 1) * n - 1 &&
                 y >= c->uclip_y0 * n && y <= (c->uclip_y1 + 1) * n - 1;
        if (c->cmd_mode & 0x200) { if (in) return 0; }  /* draw outside */
        else if (!in) return 0;
    }
    return 1;
}

static inline uint16_t gouraud_apply(uint16_t c, uint16_t g)
{
    int r = (c & 0x1F) + (g & 0x1F) - 0x10;
    int gg = ((c >> 5) & 0x1F) + ((g >> 5) & 0x1F) - 0x10;
    int b = ((c >> 10) & 0x1F) + ((g >> 10) & 0x1F) - 0x10;
    r = r < 0 ? 0 : r > 31 ? 31 : r;
    gg = gg < 0 ? 0 : gg > 31 ? 31 : gg;
    b = b < 0 ? 0 : b > 31 ? 31 : b;
    return (uint16_t)((c & 0x8000) | b << 10 | gg << 5 | r);
}

static void plot(const v1_target_t *dst, const v1_cmd_t *c, int x, int y, uint16_t col, uint16_t g)
{
    if (!clip_ok(dst, c, x, y)) return;
    const int n = dst->scale;
    if ((c->cmd_mode & 0x100) && (((x / n) ^ (y / n)) & 1)) return;   /* mesh, on the 1x grid */
    if (c->cmd_mode & 0x8000) {                         /* MSB on: only set the MSB of the pixel */
        fb_put(dst, x, y, fb_get(dst, x, y) | 0x8000);
        return;
    }
    if (c->gouraud && (col & 0x8000)) col = gouraud_apply(col, g);
    switch (c->ccalc & 3) {
    case 0: break;
    case 1: {                                           /* shadow: darken RGB destination */
        uint16_t d = fb_get(dst, x, y);
        if (!(d & 0x8000)) return;
        col = (uint16_t)(0x8000 | ((d >> 1) & 0x3DEF));
        break;
    }
    case 2:                                             /* half luminance */
        if (col & 0x8000) col = (uint16_t)(0x8000 | ((col >> 1) & 0x3DEF));
        break;
    case 3: {                                           /* half transparent over RGB destination */
        uint16_t d = fb_get(dst, x, y);
        if ((d & 0x8000) && (col & 0x8000))
            col = (uint16_t)(0x8000 | (((col & 0x7BDE) >> 1) + ((d & 0x7BDE) >> 1)));
        break;
    }
    }
    fb_put(dst, x, y, col);
}

/* Texel fetch: returns 1 and the colour, or 0 if transparent. *end counts end codes. */
static int texel(const uint8_t *vram, const v1_cmd_t *c, int u, int t, uint16_t *out, int *end)
{
    if (c->hflip) u = c->w - 1 - u;
    if (c->vflip) t = c->h - 1 - t;
    const int ecd = (c->cmd_mode & 0x80) != 0, spd = (c->cmd_mode & 0x40) != 0;
    const uint32_t base = c->srca;
    switch (c->color_mode) {
    case 0: case 1: {
        uint8_t b = vram[(base + (uint32_t)(t * c->w + u) / 2) & 0x7FFFF];
        int px = (u & 1) ? (b & 0xF) : (b >> 4);
        if (!ecd && px == 0xF) { (*end)++; return 0; }
        if (!spd && px == 0) return 0;
        if (c->color_mode == 0) *out = (uint16_t)((c->colr & 0xFFF0) | px);
        else *out = vr16(vram, c->lut + (uint32_t)px * 2);
        return 1;
    }
    case 2: case 3: case 4: {
        uint8_t px = vram[(base + (uint32_t)(t * c->w + u)) & 0x7FFFF];
        if (!ecd && px == 0xFF) { (*end)++; return 0; }
        if (!spd && px == 0) return 0;
        if (c->color_mode == 2) *out = (uint16_t)((c->colr & 0xFFC0) | (px & 0x3F));
        else if (c->color_mode == 3) *out = (uint16_t)((c->colr & 0xFF80) | (px & 0x7F));
        else *out = (uint16_t)((c->colr & 0xFF00) | px);
        return 1;
    }
    default: {
        uint16_t px = vr16(vram, base + (uint32_t)(t * c->w + u) * 2);
        if (!ecd && px == 0x7FFF) { (*end)++; return 0; }
        if (!spd && !(px & 0x8000)) return 0;
        *out = px;
        return 1;
    }
    }
}

static uint16_t lerp_rgb(uint16_t a, uint16_t b, int num, int den)
{
    if (den <= 0) return a;
    int r = (a & 0x1F) + ((b & 0x1F) - (a & 0x1F)) * num / den;
    int g = ((a >> 5) & 0x1F) + (((b >> 5) & 0x1F) - ((a >> 5) & 0x1F)) * num / den;
    int bl = ((a >> 10) & 0x1F) + (((b >> 10) & 0x1F) - ((a >> 10) & 0x1F)) * num / den;
    return (uint16_t)(bl << 10 | g << 5 | r);
}

/* start + trunc(d * k / n): the distorted-sprite / polygon walk, on edges and lines */
static inline int v1_dda(int d, int k, int n) { return n ? (int)((int64_t)d * k / n) : 0; }

static inline int job_u(const v1_job_t *j, int i, int n)
{
    const int den = n + j->uplus;
    return den ? (int)((int64_t)i * j->unum / den) : 0;
}

/* ------------------------------------------------------------------ jobs */

/* Distorted sprites and polygons (jobs with V1J_DDA): point k of the line sits at
 * start + trunc(d * k / n) on both axes; where both coordinates change, an extra pixel
 * fills the corner, at (new x, old y) when dx and dy have the same sign and at
 * (old x, new y) otherwise. The texture steps on every pixel drawn, extra ones included: u = q * w / P for
 * the q-th of P pixels. */
static inline uint16_t ccalc_apply_be(uint8_t *fb, size_t o, uint16_t col, int cc, int *skip)
{
    switch (cc) {
    case 0: return col;
    case 1: {
        uint16_t d = (uint16_t)(fb[o] << 8 | fb[o + 1]);
        if (!(d & 0x8000)) { *skip = 1; return 0; }
        return (uint16_t)(0x8000 | ((d >> 1) & 0x3DEF));
    }
    case 2:
        return (col & 0x8000) ? (uint16_t)(0x8000 | ((col >> 1) & 0x3DEF)) : col;
    default: {
        uint16_t d = (uint16_t)(fb[o] << 8 | fb[o + 1]);
        if ((d & 0x8000) && (col & 0x8000))
            return (uint16_t)(0x8000 | (((col & 0x7BDE) >> 1) + ((d & 0x7BDE) >> 1)));
        return col;
    }
    }
}

static void raster_dda(const v1_target_t *dst, const uint8_t *vram, const v1_cmd_t *c, const v1_job_t *j)
{
    const int dx = j->x1 - j->x0, dy = j->y1 - j->y0;
    const int adx = abs(dx), ady = abs(dy);
    const int n = adx > ady ? adx : ady;
    const int P = n + 1 + (adx < ady ? adx : ady);
    const int same = (dx < 0) == (dy < 0);             /* corner pixel: (new x, old y) if dx, dy share a sign */
    int px = j->x0, py = j->y0, ends = 0;
    if (n > 2048 * dst->scale) return;
    const int fb_h = target_h(dst);
    const int lim_x = V1_FB_W * dst->scale, lim_y = fb_h * dst->scale;
    if ((j->x0 < 0 && j->x1 < 0) || (j->x0 >= lim_x && j->x1 >= lim_x)) return;
    if ((j->y0 < 0 && j->y1 < 0) || (j->y0 >= lim_y && j->y1 >= lim_y)) return;

    /* Exact quotient-remainder stepping: bit-identical to v1_dda(d, k, n) and q * unum / P
     * for all positive, zero, and negative slopes with zero divisions in the pixel loop. */
    const int sx = dx < 0 ? -1 : 1, sy = dy < 0 ? -1 : 1;
    int x_cur = j->x0, y_cur = j->y0, x_rem = 0, y_rem = 0;
    const int u_inc = (c->textured && P > 0) ? (j->unum / P) : 0;
    const int u_rem_inc = (c->textured && P > 0) ? (j->unum % P) : 0;
    int u_cur = 0, u_rem = 0;

    /* Fast path for 1x distorted sprites & polygons (with or without user-clip-inside,
     * Gouraud shading, and ccalc 0..3). Only MSB-only (0x8000) and user-clip-outside (0x600)
     * fall back to the generic plot() loop. */
    if (dst->scale == 1 && dst->be && !dst->ne && !(c->cmd_mode & 0x8000) && ((c->cmd_mode & 0x600) != 0x600)) {
        int min_x = 0, min_y = 0;
        int max_x = c->sys_clip_x < (V1_FB_W - 1) ? c->sys_clip_x : (V1_FB_W - 1);
        int max_y = c->sys_clip_y < (fb_h - 1) ? c->sys_clip_y : (fb_h - 1);
        if (c->cmd_mode & 0x400) {
            if (c->uclip_x0 > min_x) min_x = c->uclip_x0;
            if (c->uclip_y0 > min_y) min_y = c->uclip_y0;
            if (c->uclip_x1 < max_x) max_x = c->uclip_x1;
            if (c->uclip_y1 < max_y) max_y = c->uclip_y1;
        }
        if (min_x > max_x || min_y > max_y) return;
        if ((j->x0 < min_x && j->x1 < min_x) || (j->x0 > max_x && j->x1 > max_x)) return;
        if ((j->y0 < min_y && j->y1 < min_y) || (j->y0 > max_y && j->y1 > max_y)) return;

        const unsigned span_x = (unsigned)(max_x - min_x);
        const unsigned span_y = (unsigned)(max_y - min_y);
        const int mesh = (c->cmd_mode & 0x100) != 0;
        const int cc = c->ccalc & 3;
        const int gouraud = c->gouraud;
        uint8_t *const fb = dst->be;

        /* Untextured solid/Gouraud polygon fast path (incl. HUD erase quad). */
        if (!c->textured) {
            const uint16_t colr = c->colr;
            if (!gouraud && cc == 0 && !mesh && dy == 0) {
                if (j->y0 < min_y || j->y0 > max_y) return;
                int x0 = j->x0 < j->x1 ? j->x0 : j->x1;
                int x1 = j->x0 < j->x1 ? j->x1 : j->x0;
                if (x0 < min_x) x0 = min_x;
                if (x1 > max_x) x1 = max_x;
                if (x0 > x1) return;
                uint8_t *row = fb + ((size_t)j->y0 * V1_FB_W + (size_t)x0) * 2u;
                size_t cnt = (size_t)(x1 - x0 + 1);
                if (colr == 0) {
                    memset(row, 0, cnt * 2u);
                } else {
                    uint8_t hi = (uint8_t)(colr >> 8), lo = (uint8_t)colr;
                    for (size_t i = 0; i < cnt; i++) { row[i * 2] = hi; row[i * 2 + 1] = lo; }
                }
                return;
            }
            const int g_vary = gouraud && (j->g0 != j->g1) && (n > 0);
            const uint16_t flat_col = (gouraud && !g_vary && (colr & 0x8000)) ? gouraud_apply(colr, j->g0) : colr;
            int rc = j->g0 & 0x1F, gc = (j->g0 >> 5) & 0x1F, bc = (j->g0 >> 10) & 0x1F;
            const int dr = (j->g1 & 0x1F) - rc, dg = ((j->g1 >> 5) & 0x1F) - gc, db = ((j->g1 >> 10) & 0x1F) - bc;
            const int sr = dr < 0 ? -1 : 1, sg = dg < 0 ? -1 : 1, sb = db < 0 ? -1 : 1;
            const int adr = abs(dr), adg = abs(dg), adb = abs(db);
            const int rinc = n > 0 ? adr / n : 0, rri = n > 0 ? adr % n : 0;
            const int ginc = n > 0 ? adg / n : 0, gri = n > 0 ? adg % n : 0;
            const int binc = n > 0 ? adb / n : 0, bri = n > 0 ? adb % n : 0;
            int rrem = 0, grem = 0, brem = 0;
            uint16_t prev_gv = j->g0;
            for (int k = 0; k <= n; k++) {
                const int x = x_cur, y = y_cur;
                const uint16_t cur_gv = g_vary ? (uint16_t)((bc << 10) | (gc << 5) | rc) : j->g0;
                for (int pass = (k > 0 && x != px && y != py) ? 0 : 1; pass < 2; pass++) {
                    const int ex = pass ? x : (same ? x : px), ey = pass ? y : (same ? py : y);
                    if ((unsigned)(ex - min_x) <= span_x && (unsigned)(ey - min_y) <= span_y &&
                        (!mesh || !((ex ^ ey) & 1))) {
                        size_t o = ((size_t)ey * V1_FB_W + (size_t)ex) * 2u;
                        uint16_t col = flat_col;
                        if (g_vary && (colr & 0x8000)) col = gouraud_apply(colr, pass ? cur_gv : prev_gv);
                        if (cc) {
                            int skip = 0;
                            col = ccalc_apply_be(fb, o, col, cc, &skip);
                            if (skip) continue;
                        }
                        fb[o] = (uint8_t)(col >> 8);
                        fb[o + 1] = (uint8_t)col;
                    }
                }
                px = x; py = y;
                if (n > 0) {
                    x_rem += adx; if (x_rem >= n) { x_rem -= n; x_cur += sx; }
                    y_rem += ady; if (y_rem >= n) { y_rem -= n; y_cur += sy; }
                    if (g_vary) {
                        prev_gv = cur_gv;
                        rc += sr * rinc; rrem += rri; if (rrem >= n) { rrem -= n; rc += sr; }
                        gc += sg * ginc; grem += gri; if (grem >= n) { grem -= n; gc += sg; }
                        bc += sb * binc; brem += bri; if (brem >= n) { brem -= n; bc += sb; }
                    }
                }
            }
            return;
        }

        const int hflip = c->hflip, cw = c->w;
        const int t = c->vflip ? (c->h - 1 - j->t) : j->t;
        const uint32_t row_off = (uint32_t)(t * cw);
        const uint32_t base = c->srca;
        const int ecd = (c->cmd_mode & 0x80) != 0, spd = (c->cmd_mode & 0x40) != 0;
        const int cm = c->color_mode;
        const uint16_t colr = c->colr;

        /* Hottest Thunder Force V path: 16-color LUT (cm == 1), preloaded on stack.
         * Flat Gouraud (j->g0 == j->g1) and half-luminance (cc == 2) are baked directly into
         * the 16-entry LUT once per scanline for zero per-pixel shading overhead. */
        if (cm == 1) {
            uint16_t lut[16];
            const uint32_t la = c->lut;
            for (int i = 0; i < 16; i++) lut[i] = vr16(vram, la + (uint32_t)i * 2u);
            const int g_vary = gouraud && (j->g0 != j->g1) && (n > 0);
            if (gouraud && !g_vary) {
                const uint16_t g0 = j->g0;
                for (int i = 0; i < 16; i++) if (lut[i] & 0x8000) lut[i] = gouraud_apply(lut[i], g0);
            }
            const int bake_half = (!g_vary && cc == 2);
            if (bake_half) {
                for (int i = 0; i < 16; i++) if (lut[i] & 0x8000) lut[i] = (uint16_t)(0x8000 | ((lut[i] >> 1) & 0x3DEF));
            }
            if (!g_vary && (cc == 0 || bake_half)) {
                for (int k = 0; k <= n; k++) {
                    const int x = x_cur, y = y_cur;
                    for (int pass = (k > 0 && x != px && y != py) ? 0 : 1; pass < 2; pass++) {
                        const int ex = pass ? x : (same ? x : px), ey = pass ? y : (same ? py : y);
                        const int u0 = u_cur;
                        u_cur += u_inc; u_rem += u_rem_inc; if (u_rem >= P) { u_rem -= P; u_cur++; }
                        const int draw_px = ((unsigned)(ex - min_x) <= span_x && (unsigned)(ey - min_y) <= span_y) &&
                                            (!mesh || !((ex ^ ey) & 1));
                        if (!draw_px && ecd) continue;
                        const int u = hflip ? (cw - 1 - u0) : u0;
                        const uint8_t b = vram[(base + ((row_off + (uint32_t)u) >> 1)) & 0x7FFFFu];
                        const int pv = (u & 1) ? (b & 0xF) : (b >> 4);
                        if (!ecd && pv == 0xF) { if (++ends >= 2) return; continue; }
                        if (draw_px && (spd || pv)) {
                            const uint16_t col = lut[pv];
                            const size_t o = ((size_t)ey * V1_FB_W + (size_t)ex) * 2u;
                            fb[o] = (uint8_t)(col >> 8);
                            fb[o + 1] = (uint8_t)col;
                        }
                    }
                    px = x; py = y;
                    if (n > 0) {
                        x_rem += adx; if (x_rem >= n) { x_rem -= n; x_cur += sx; }
                        y_rem += ady; if (y_rem >= n) { y_rem -= n; y_cur += sy; }
                    }
                }
                return;
            }
            int rc = j->g0 & 0x1F, gc = (j->g0 >> 5) & 0x1F, bc = (j->g0 >> 10) & 0x1F;
            const int dr = (j->g1 & 0x1F) - rc, dg = ((j->g1 >> 5) & 0x1F) - gc, db = ((j->g1 >> 10) & 0x1F) - bc;
            const int sr = dr < 0 ? -1 : 1, sg = dg < 0 ? -1 : 1, sb = db < 0 ? -1 : 1;
            const int adr = abs(dr), adg = abs(dg), adb = abs(db);
            const int rinc = n > 0 ? adr / n : 0, rri = n > 0 ? adr % n : 0;
            const int ginc = n > 0 ? adg / n : 0, gri = n > 0 ? adg % n : 0;
            const int binc = n > 0 ? adb / n : 0, bri = n > 0 ? adb % n : 0;
            int rrem = 0, grem = 0, brem = 0;
            uint16_t prev_gv = j->g0;
            for (int k = 0; k <= n; k++) {
                const int x = x_cur, y = y_cur;
                const uint16_t cur_gv = g_vary ? (uint16_t)((bc << 10) | (gc << 5) | rc) : j->g0;
                for (int pass = (k > 0 && x != px && y != py) ? 0 : 1; pass < 2; pass++) {
                    const int ex = pass ? x : (same ? x : px), ey = pass ? y : (same ? py : y);
                    const int u0 = u_cur;
                    u_cur += u_inc; u_rem += u_rem_inc; if (u_rem >= P) { u_rem -= P; u_cur++; }
                    const int draw_px = ((unsigned)(ex - min_x) <= span_x && (unsigned)(ey - min_y) <= span_y) &&
                                        (!mesh || !((ex ^ ey) & 1));
                    if (!draw_px && ecd) continue;
                    const int u = hflip ? (cw - 1 - u0) : u0;
                    const uint8_t b = vram[(base + ((row_off + (uint32_t)u) >> 1)) & 0x7FFFFu];
                    const int pv = (u & 1) ? (b & 0xF) : (b >> 4);
                    if (!ecd && pv == 0xF) { if (++ends >= 2) return; continue; }
                    if (draw_px && (spd || pv)) {
                        uint16_t col = lut[pv];
                        if (g_vary && (col & 0x8000)) col = gouraud_apply(col, pass ? cur_gv : prev_gv);
                        const size_t o = ((size_t)ey * V1_FB_W + (size_t)ex) * 2u;
                        if (cc) {
                            int skip = 0;
                            col = ccalc_apply_be(fb, o, col, cc, &skip);
                            if (skip) continue;
                        }
                        fb[o] = (uint8_t)(col >> 8);
                        fb[o + 1] = (uint8_t)col;
                    }
                }
                px = x; py = y;
                if (n > 0) {
                    x_rem += adx; if (x_rem >= n) { x_rem -= n; x_cur += sx; }
                    y_rem += ady; if (y_rem >= n) { y_rem -= n; y_cur += sy; }
                    if (g_vary) {
                        prev_gv = cur_gv;
                        rc += sr * rinc; rrem += rri; if (rrem >= n) { rrem -= n; rc += sr; }
                        gc += sg * ginc; grem += gri; if (grem >= n) { grem -= n; gc += sg; }
                        bc += sb * binc; brem += bri; if (brem >= n) { brem -= n; bc += sb; }
                    }
                }
            }
            return;
        }

        /* Textured color modes 0, 2, 3, 4, 5 at 1x */
        const int g_vary = gouraud && (j->g0 != j->g1) && (n > 0);
        int rc = j->g0 & 0x1F, gc = (j->g0 >> 5) & 0x1F, bc = (j->g0 >> 10) & 0x1F;
        const int dr = (j->g1 & 0x1F) - rc, dg = ((j->g1 >> 5) & 0x1F) - gc, db = ((j->g1 >> 10) & 0x1F) - bc;
        const int sr = dr < 0 ? -1 : 1, sg = dg < 0 ? -1 : 1, sb = db < 0 ? -1 : 1;
        const int adr = abs(dr), adg = abs(dg), adb = abs(db);
        const int rinc = n > 0 ? adr / n : 0, rri = n > 0 ? adr % n : 0;
        const int ginc = n > 0 ? adg / n : 0, gri = n > 0 ? adg % n : 0;
        const int binc = n > 0 ? adb / n : 0, bri = n > 0 ? adb % n : 0;
        int rrem = 0, grem = 0, brem = 0;
        uint16_t prev_gv = j->g0;
        for (int k = 0; k <= n; k++) {
            const int x = x_cur, y = y_cur;
            const uint16_t cur_gv = g_vary ? (uint16_t)((bc << 10) | (gc << 5) | rc) : j->g0;
            for (int pass = (k > 0 && x != px && y != py) ? 0 : 1; pass < 2; pass++) {
                const int ex = pass ? x : (same ? x : px), ey = pass ? y : (same ? py : y);
                const int u0 = u_cur;
                u_cur += u_inc; u_rem += u_rem_inc; if (u_rem >= P) { u_rem -= P; u_cur++; }
                const int draw_px = ((unsigned)(ex - min_x) <= span_x && (unsigned)(ey - min_y) <= span_y) &&
                                    (!mesh || !((ex ^ ey) & 1));
                if (!draw_px && ecd) continue;
                const int u = hflip ? (cw - 1 - u0) : u0;
                uint16_t col = 0;
                int vis = 0;
                if (cm == 0) {
                    const uint8_t b = vram[(base + ((row_off + (uint32_t)u) >> 1)) & 0x7FFFFu];
                    const int pv = (u & 1) ? (b & 0xF) : (b >> 4);
                    if (!ecd && pv == 0xF) { if (++ends >= 2) return; continue; }
                    if (draw_px && (spd || pv)) { col = (uint16_t)((colr & 0xFFF0) | pv); vis = 1; }
                } else if (cm <= 4) {
                    const uint8_t pv = vram[(base + row_off + (uint32_t)u) & 0x7FFFFu];
                    if (!ecd && pv == 0xFF) { if (++ends >= 2) return; continue; }
                    if (draw_px && (spd || pv)) {
                        if (cm == 2) col = (uint16_t)((colr & 0xFFC0) | (pv & 0x3F));
                        else if (cm == 3) col = (uint16_t)((colr & 0xFF80) | (pv & 0x7F));
                        else col = (uint16_t)((colr & 0xFF00) | pv);
                        vis = 1;
                    }
                } else {
                    const uint16_t pv = vr16(vram, base + (row_off + (uint32_t)u) * 2u);
                    if (!ecd && pv == 0x7FFF) { if (++ends >= 2) return; continue; }
                    if (draw_px && (spd || (pv & 0x8000))) { col = pv; vis = 1; }
                }
                if (vis) {
                    if (gouraud && (col & 0x8000)) col = gouraud_apply(col, pass ? cur_gv : prev_gv);
                    const size_t o = ((size_t)ey * V1_FB_W + (size_t)ex) * 2u;
                    if (cc) {
                        int skip = 0;
                        col = ccalc_apply_be(fb, o, col, cc, &skip);
                        if (skip) continue;
                    }
                    fb[o] = (uint8_t)(col >> 8);
                    fb[o + 1] = (uint8_t)col;
                }
            }
            px = x; py = y;
            if (n > 0) {
                x_rem += adx; if (x_rem >= n) { x_rem -= n; x_cur += sx; }
                y_rem += ady; if (y_rem >= n) { y_rem -= n; y_cur += sy; }
                if (g_vary) {
                    prev_gv = cur_gv;
                    rc += sr * rinc; rrem += rri; if (rrem >= n) { rrem -= n; rc += sr; }
                    gc += sg * ginc; grem += gri; if (grem >= n) { grem -= n; gc += sg; }
                    bc += sb * binc; brem += bri; if (brem >= n) { brem -= n; bc += sb; }
                }
            }
        }
        return;
    }

    /* Generic fallback (scaled N > 1, MSB-only, or user-clip-outside): bit-exact. */
    for (int k = 0; k <= n; k++) {
        const int x = x_cur, y = y_cur;
        for (int pass = (k > 0 && x != px && y != py) ? 0 : 1; pass < 2; pass++) {
            const int ex = pass ? x : (same ? x : px), ey = pass ? y : (same ? py : y);
            const int kk = pass ? k : k - 1;
            uint16_t col = c->colr;
            int vis = 1;
            if (c->textured) {
                vis = texel(vram, c, u_cur, j->t, &col, &ends);
                u_cur += u_inc; u_rem += u_rem_inc; if (u_rem >= P) { u_rem -= P; u_cur++; }
                if (ends >= 2) return;
            }
            if (vis) plot(dst, c, ex, ey, col, c->gouraud ? lerp_rgb(j->g0, j->g1, kk, n) : 0);
        }
        px = x; py = y;
        if (n > 0) {
            x_rem += adx; if (x_rem >= n) { x_rem -= n; x_cur += sx; }
            y_rem += ady; if (y_rem >= n) { y_rem -= n; y_cur += sy; }
        }
    }
}

void v1_raster_job(const v1_target_t *dst, const uint8_t *vram, const v1_cmd_t *c, const v1_job_t *j)
{
    if (j->uplus & V1J_DDA) { raster_dda(dst, vram, c, j); return; }
    const int dx = j->x1 - j->x0, dy = j->y1 - j->y0;
    const int adx = abs(dx), ady = abs(dy);
    const int n = adx > ady ? adx : ady;
    const int sx = dx < 0 ? -1 : 1, sy = dy < 0 ? -1 : 1;
    int x = j->x0, y = j->y0, err = 0, ends = 0;
    if (n > 2048 * dst->scale) return;                  /* degenerate / off-screen garbage */
    const int u_denom = n + (j->uplus & 1);
    const int u_inc = (c->textured && u_denom > 0) ? (j->unum / u_denom) : 0;
    const int u_rem_inc = (c->textured && u_denom > 0) ? (j->unum % u_denom) : 0;
    int u_cur = 0, u_rem = 0;

    /* Fast path: horizontal 1x textured sprite scanline (supports user-clip-inside, Gouraud, ccalc 0..3). */
    if (dy == 0 && dst->scale == 1 && !(c->cmd_mode & 0x8000) && ((c->cmd_mode & 0x600) != 0x600) && c->textured && dst->be && !dst->ne) {
        const int fb_h = target_h(dst);
        int min_x = 0, min_y = 0;
        int max_x = c->sys_clip_x < (V1_FB_W - 1) ? c->sys_clip_x : (V1_FB_W - 1);
        int max_y = c->sys_clip_y < (fb_h - 1) ? c->sys_clip_y : (fb_h - 1);
        if (c->cmd_mode & 0x400) {
            if (c->uclip_x0 > min_x) min_x = c->uclip_x0;
            if (c->uclip_y0 > min_y) min_y = c->uclip_y0;
            if (c->uclip_x1 < max_x) max_x = c->uclip_x1;
            if (c->uclip_y1 < max_y) max_y = c->uclip_y1;
        }
        if (min_x > max_x || y < min_y || y > max_y) return;
        if ((j->x0 < min_x && j->x1 < min_x) || (j->x0 > max_x && j->x1 > max_x)) return;
        const unsigned span_x = (unsigned)(max_x - min_x);
        const int t = c->vflip ? (c->h - 1 - j->t) : j->t;
        const int hflip = c->hflip, cw = c->w;
        const int ecd = (c->cmd_mode & 0x80) != 0, spd = (c->cmd_mode & 0x40) != 0;
        const int mesh = (c->cmd_mode & 0x100) != 0;
        const int cc = c->ccalc & 3;
        const int gouraud = c->gouraud;
        const uint32_t row_off = (uint32_t)(t * cw);
        const uint32_t base = c->srca;
        uint8_t *const fb_row = dst->be + (size_t)y * (V1_FB_W * 2);
        const int cm = c->color_mode;
        const uint16_t colr = c->colr;
        if (cm == 1 && !gouraud && cc == 0) {
            uint16_t lut[16];
            for (int i = 0; i < 16; i++) lut[i] = vr16(vram, c->lut + (uint32_t)i * 2u);
            for (int i = 0; i <= n; i++, x += sx) {
                const int u0 = u_cur;
                u_cur += u_inc; u_rem += u_rem_inc; if (u_rem >= u_denom) { u_rem -= u_denom; u_cur++; }
                const int draw_px = ((unsigned)(x - min_x) <= span_x) && (!mesh || !((x ^ y) & 1));
                if (!draw_px && ecd) continue;
                const int u = hflip ? (cw - 1 - u0) : u0;
                const uint8_t b = vram[(base + ((row_off + (uint32_t)u) >> 1)) & 0x7FFFFu];
                const int pv = (u & 1) ? (b & 0xF) : (b >> 4);
                if (!ecd && pv == 0xF) { if (++ends >= 2) return; continue; }
                if (draw_px && (spd || pv)) {
                    const uint16_t col = lut[pv];
                    fb_row[x * 2] = (uint8_t)(col >> 8);
                    fb_row[x * 2 + 1] = (uint8_t)col;
                }
            }
            return;
        }
        uint16_t lut[16];
        if (cm == 1) for (int i = 0; i < 16; i++) lut[i] = vr16(vram, c->lut + (uint32_t)i * 2u);
        for (int i = 0; i <= n; i++, x += sx) {
            const int u0 = u_cur;
            u_cur += u_inc; u_rem += u_rem_inc; if (u_rem >= u_denom) { u_rem -= u_denom; u_cur++; }
            const int draw_px = ((unsigned)(x - min_x) <= span_x) && (!mesh || !((x ^ y) & 1));
            if (!draw_px && ecd) continue;
            const int u = hflip ? (cw - 1 - u0) : u0;
            uint16_t col = 0;
            int vis = 0;
            if (cm <= 1) {
                const uint8_t b = vram[(base + ((row_off + (uint32_t)u) >> 1)) & 0x7FFFFu];
                const int pv = (u & 1) ? (b & 0xF) : (b >> 4);
                if (!ecd && pv == 0xF) { if (++ends >= 2) return; continue; }
                if (draw_px && (spd || pv)) {
                    col = (cm == 0) ? (uint16_t)((colr & 0xFFF0) | pv) : lut[pv];
                    vis = 1;
                }
            } else if (cm <= 4) {
                const uint8_t pv = vram[(base + row_off + (uint32_t)u) & 0x7FFFFu];
                if (!ecd && pv == 0xFF) { if (++ends >= 2) return; continue; }
                if (draw_px && (spd || pv)) {
                    if (cm == 2) col = (uint16_t)((colr & 0xFFC0) | (pv & 0x3F));
                    else if (cm == 3) col = (uint16_t)((colr & 0xFF80) | (pv & 0x7F));
                    else col = (uint16_t)((colr & 0xFF00) | pv);
                    vis = 1;
                }
            } else {
                const uint16_t pv = vr16(vram, base + (row_off + (uint32_t)u) * 2u);
                if (!ecd && pv == 0x7FFF) { if (++ends >= 2) return; continue; }
                if (draw_px && (spd || (pv & 0x8000))) { col = pv; vis = 1; }
            }
            if (vis) {
                if (gouraud && (col & 0x8000)) col = gouraud_apply(col, lerp_rgb(j->g0, j->g1, i, n));
                if (cc) {
                    int skip = 0;
                    col = ccalc_apply_be(fb_row, (size_t)x * 2u, col, cc, &skip);
                    if (skip) continue;
                }
                fb_row[x * 2] = (uint8_t)(col >> 8);
                fb_row[x * 2 + 1] = (uint8_t)col;
            }
        }
        return;
    }
    for (int i = 0; i <= n; i++) {
        uint16_t col = c->colr;
        int vis = 1;
        if (c->textured) {
            vis = texel(vram, c, u_cur, j->t, &col, &ends);
            u_cur += u_inc; u_rem += u_rem_inc; if (u_rem >= u_denom) { u_rem -= u_denom; u_cur++; }
            if (ends >= 2) break;
        }
        const uint16_t g = c->gouraud ? lerp_rgb(j->g0, j->g1, i, n) : 0;
        if (vis) plot(dst, c, x, y, col, g);
        if (i == n) break;
        /* step with an extra pixel on diagonal moves (hardware anti-aliasing) */
        if (adx >= ady) {
            x += sx; err += ady * 2;
            if (err > adx) { err -= adx * 2; if (vis) plot(dst, c, x, y, col, g); y += sy; }
        } else {
            y += sy; err += adx * 2;
            if (err > ady) { err -= ady * 2; if (vis) plot(dst, c, x, y, col, g); x += sx; }
        }
    }
}

int v1_job_stop(const uint8_t *vram, const v1_cmd_t *c, const v1_job_t *j)
{
    const int adx = abs(j->x1 - j->x0), ady = abs(j->y1 - j->y0);
    const int n = adx > ady ? adx : ady;
    if (j->uplus & V1J_DDA) {                          /* in drawn-pixel order: P pixels */
        const int P = n + 1 + (adx < ady ? adx : ady);
        if (!c->textured || (c->cmd_mode & 0x80)) return P;
        int ends = 0;
        for (int q = 0; q < P; q++) {
            uint16_t col;
            texel(vram, c, (int)((int64_t)q * j->unum / P), j->t, &col, &ends);
            if (ends >= 2) return q;
        }
        return P;
    }
    if (!c->textured || (c->cmd_mode & 0x80)) return n + 1;
    int ends = 0;
    for (int i = 0; i <= n; i++) {
        uint16_t col;
        texel(vram, c, job_u(j, i, n), j->t, &col, &ends);
        if (ends >= 2) return i;
    }
    return n + 1;
}

static int add(v1_job_t *out, int cap, int *k, const v1_job_t *j)
{
    if (*k >= cap) return 0;
    out[(*k)++] = *j;
    return 1;
}

static inline int vmax(int a, int b) { return a > b ? a : b; }

int v1_cmd_jobs(const v1_cmd_t *c, uint16_t cmd_index, int scale, v1_job_t *out, int cap)
{
    const int N = scale, h = N / 2;
    int k = 0;
    v1_job_t j = {0};
    j.cmd = cmd_index;
    switch (c->kind) {
    case V1K_RECT: {
        const int dw = c->x[1], dh = c->y[1];
        if (dw <= 0 || dh <= 0 || dw > 2048 || dh > 2048) return 0;
        const int dwn = dw * N, dhn = dh * N, x0 = c->x[0] * N, y0 = c->y[0] * N;
        j.unum = (int16_t)c->w;
        j.uplus = 1;
        for (int r = 0; r < dhn; r++) {
            j.x0 = x0; j.x1 = x0 + dwn - 1; j.y0 = j.y1 = y0 + r;
            j.t = (uint16_t)((int64_t)r * c->h / dhn);
            j.tfx = (int32_t)((int64_t)(2 * r + 1) * c->h * 128 / dhn) - 128;
            j.g0 = c->gouraud ? lerp_rgb(c->grd[0], c->grd[3], r, dhn - 1) : 0;
            j.g1 = c->gouraud ? lerp_rgb(c->grd[1], c->grd[2], r, dhn - 1) : 0;
            if (!add(out, cap, &k, &j)) return -1;
        }
        return k;
    }
    case V1K_QUAD: {
        int xs[4], ys[4];
        const int axis_std = (c->y[0] == c->y[1] && c->y[2] == c->y[3] && c->x[0] == c->x[3] && c->x[1] == c->x[2]);
        const int axis_rot = (c->x[0] == c->x[1] && c->x[2] == c->x[3] && c->y[0] == c->y[3] && c->y[1] == c->y[2]);
        int x_min = c->x[0], x_max = c->x[0], y_min = c->y[0], y_max = c->y[0];
        if (N > 1 && (axis_std || axis_rot)) {
            for (int i = 1; i < 4; i++) {
                if (c->x[i] < x_min) x_min = c->x[i];
                if (c->x[i] > x_max) x_max = c->x[i];
                if (c->y[i] < y_min) y_min = c->y[i];
                if (c->y[i] > y_max) y_max = c->y[i];
            }
        }
        if (N > 1 && (axis_std || axis_rot) && x_min < x_max && y_min < y_max) {
            /* Axis-aligned quad (e.g. HUD clear polygon, UI boxes): span the full [min*N .. (max+1)*N-1]
             * subpixel box so it meets V1K_RECT and VE_ERASE seamlessly with no 1-subpixel border gap. */
            for (int i = 0; i < 4; i++) {
                xs[i] = (c->x[i] == x_min) ? (c->x[i] * N) : ((c->x[i] + 1) * N - 1);
                ys[i] = (c->y[i] == y_min) ? (c->y[i] * N) : ((c->y[i] + 1) * N - 1);
            }
        } else {
            for (int i = 0; i < 4; i++) { xs[i] = c->x[i] * N + h; ys[i] = c->y[i] * N + h; }
        }
        /* edges: left A->D (0->3), right B->C (1->2), n + 1 lines */
        const int l = vmax(abs(xs[3] - xs[0]), abs(ys[3] - ys[0]));
        const int r = vmax(abs(xs[2] - xs[1]), abs(ys[2] - ys[1]));
        const int n = vmax(l, r);
        if (n > 2048 * N) return 0;
        j.unum = (int16_t)c->w;
        j.uplus = V1J_DDA;
        for (int i = 0; i <= n; i++) {
            /* each edge is walked as a line of its own length e: line i takes the edge's
             * point k = i * (e + 1) / (n + 1), at start + trunc(d * k / e); texture row
             * i * h / (n + 1) */
            const int kl = (int)((int64_t)i * (l + 1) / (n + 1)), kr = (int)((int64_t)i * (r + 1) / (n + 1));
            j.x0 = xs[0] + v1_dda(xs[3] - xs[0], kl, l); j.y0 = ys[0] + v1_dda(ys[3] - ys[0], kl, l);
            j.x1 = xs[1] + v1_dda(xs[2] - xs[1], kr, r); j.y1 = ys[1] + v1_dda(ys[2] - ys[1], kr, r);
            j.t = (uint16_t)(c->textured ? (int)((int64_t)i * c->h / (n + 1)) : 0);
            j.tfx = (int32_t)((int64_t)(2 * i + 1) * c->h * 128 / (n + 1)) - 128;
            j.g0 = c->gouraud ? lerp_rgb(c->grd[0], c->grd[3], i, n) : 0;
            j.g1 = c->gouraud ? lerp_rgb(c->grd[1], c->grd[2], i, n) : 0;
            if (!add(out, cap, &k, &j)) return -1;
        }
        return k;
    }
    default: {                                          /* line (1 segment) or polyline (4) */
        const int segs = c->segs ? c->segs : 1;
        for (int s = 0; s < segs; s++) {
            const int a = s, b = (s + 1) & 3;
            const int xa = c->x[a] * N + h, ya = c->y[a] * N + h, xb = c->x[b] * N + h, yb = c->y[b] * N + h;
            const int xmajor = abs(xb - xa) >= abs(yb - ya);
            j.g0 = c->grd[a]; j.g1 = c->grd[b];
            for (int o = 0; o < N; o++) {               /* keep the 1x thickness at N */
                const int off = o - h;
                j.x0 = xa + (xmajor ? 0 : off); j.x1 = xb + (xmajor ? 0 : off);
                j.y0 = ya + (xmajor ? off : 0); j.y1 = yb + (xmajor ? off : 0);
                if (!add(out, cap, &k, &j)) return -1;
            }
        }
        return k;
    }
    }
}

/* ------------------------------------------------- fast 1x band rasterizer */

/* Draws one 1x DDA line (from a V1K_QUAD) directly into fb_be clipped to [min_x..max_x] x [min_y..max_y],
 * using an already-loaded (and optionally pre-shaded) 16-entry LUT when color_mode == 1. */
static inline void raster_dda_line_1x(uint8_t *fb, const uint8_t *vram, const v1_cmd_t *c,
                                      int x0, int y0, int x1, int y1, int t_row,
                                      uint16_t g0, uint16_t g1,
                                      int min_x, int max_x, int min_y, int max_y,
                                      const uint16_t *lut16, int lut_preshaded)
{
    if ((x0 < min_x && x1 < min_x) || (x0 > max_x && x1 > max_x)) return;
    if ((y0 < min_y && y1 < min_y) || (y0 > max_y && y1 > max_y)) return;
    const int dx = x1 - x0, dy = y1 - y0;
    const int adx = abs(dx), ady = abs(dy);
    const int n = adx > ady ? adx : ady;
    if (n > 2048) return;
    const int P = n + 1 + (adx < ady ? adx : ady);
    const int same = (dx < 0) == (dy < 0);
    const int sx = dx < 0 ? -1 : 1, sy = dy < 0 ? -1 : 1;
    const unsigned span_x = (unsigned)(max_x - min_x);
    const unsigned span_y = (unsigned)(max_y - min_y);
    const int mesh = (c->cmd_mode & 0x100) != 0;
    const int cc = c->ccalc & 3;
    const int gouraud = c->gouraud;
    int px = x0, py = y0, ends = 0;
    int x_cur = x0, y_cur = y0, x_rem = 0, y_rem = 0;

    if (!c->textured) {
        const uint16_t colr = c->colr;
        if (!gouraud && cc == 0 && !mesh && dy == 0) {
            int lx = x0 < x1 ? x0 : x1, rx = x0 < x1 ? x1 : x0;
            if (lx < min_x) lx = min_x;
            if (rx > max_x) rx = max_x;
            if (lx > rx) return;
            uint8_t *row = fb + ((size_t)y0 * V1_FB_W + (size_t)lx) * 2u;
            size_t cnt = (size_t)(rx - lx + 1);
            if (colr == 0) {
                memset(row, 0, cnt * 2u);
            } else {
                uint8_t hi = (uint8_t)(colr >> 8), lo = (uint8_t)colr;
                for (size_t i = 0; i < cnt; i++) { row[i * 2] = hi; row[i * 2 + 1] = lo; }
            }
            return;
        }
        const int g_vary = gouraud && (g0 != g1) && (n > 0);
        const uint16_t flat_col = (gouraud && !g_vary && (colr & 0x8000)) ? gouraud_apply(colr, g0) : colr;
        int rc = g0 & 0x1F, gc = (g0 >> 5) & 0x1F, bc = (g0 >> 10) & 0x1F;
        const int dr = (g1 & 0x1F) - rc, dg = ((g1 >> 5) & 0x1F) - gc, db = ((g1 >> 10) & 0x1F) - bc;
        const int sr = dr < 0 ? -1 : 1, sg = dg < 0 ? -1 : 1, sb = db < 0 ? -1 : 1;
        const int adr = abs(dr), adg = abs(dg), adb = abs(db);
        const int rinc = n > 0 ? adr / n : 0, rri = n > 0 ? adr % n : 0;
        const int ginc = n > 0 ? adg / n : 0, gri = n > 0 ? adg % n : 0;
        const int binc = n > 0 ? adb / n : 0, bri = n > 0 ? adb % n : 0;
        int rrem = 0, grem = 0, brem = 0;
        uint16_t prev_gv = g0;
        for (int k = 0; k <= n; k++) {
            const int x = x_cur, y = y_cur;
            const uint16_t cur_gv = g_vary ? (uint16_t)((bc << 10) | (gc << 5) | rc) : g0;
            for (int pass = (k > 0 && x != px && y != py) ? 0 : 1; pass < 2; pass++) {
                const int ex = pass ? x : (same ? x : px), ey = pass ? y : (same ? py : y);
                if ((unsigned)(ex - min_x) <= span_x && (unsigned)(ey - min_y) <= span_y &&
                    (!mesh || !((ex ^ ey) & 1))) {
                    const size_t o = ((size_t)ey * V1_FB_W + (size_t)ex) * 2u;
                    uint16_t col = flat_col;
                    if (g_vary && (colr & 0x8000)) col = gouraud_apply(colr, pass ? cur_gv : prev_gv);
                    if (cc) {
                        int skip = 0;
                        col = ccalc_apply_be(fb, o, col, cc, &skip);
                        if (skip) continue;
                    }
                    fb[o] = (uint8_t)(col >> 8);
                    fb[o + 1] = (uint8_t)col;
                }
            }
            px = x; py = y;
            if (n > 0) {
                x_rem += adx; if (x_rem >= n) { x_rem -= n; x_cur += sx; }
                y_rem += ady; if (y_rem >= n) { y_rem -= n; y_cur += sy; }
                if (g_vary) {
                    prev_gv = cur_gv;
                    rc += sr * rinc; rrem += rri; if (rrem >= n) { rrem -= n; rc += sr; }
                    gc += sg * ginc; grem += gri; if (grem >= n) { grem -= n; gc += sg; }
                    bc += sb * binc; brem += bri; if (brem >= n) { brem -= n; bc += sb; }
                }
            }
        }
        return;
    }

    const int cw = c->w;
    const int u_inc = cw / P, u_rem_inc = cw % P;
    int u_cur = 0, u_rem = 0;
    const int hflip = c->hflip;
    const int t = c->vflip ? (c->h - 1 - t_row) : t_row;
    const uint32_t row_off = (uint32_t)(t * cw);
    const uint32_t base = c->srca;
    const int ecd = (c->cmd_mode & 0x80) != 0, spd = (c->cmd_mode & 0x40) != 0;
    const int cm = c->color_mode;

    if (cm == 1) {
        const uint16_t *lut = lut16;
        uint16_t local_lut[16];
        const int g_vary = gouraud && !lut_preshaded && (g0 != g1) && (n > 0);
        int bake_half = lut_preshaded ? (cc == 2) : 0;
        if (!lut_preshaded && ((gouraud && !g_vary) || (!g_vary && cc == 2))) {
            for (int i = 0; i < 16; i++) {
                uint16_t v = lut16[i];
                if (gouraud && (v & 0x8000)) v = gouraud_apply(v, g0);
                if (cc == 2 && (v & 0x8000)) v = (uint16_t)(0x8000 | ((v >> 1) & 0x3DEF));
                local_lut[i] = v;
            }
            lut = local_lut;
            bake_half = (cc == 2);
        }
        if (!g_vary && (cc == 0 || bake_half)) {
            if (!mesh && ecd && !spd) {
                for (int k = 0; k <= n; k++) {
                    const int x = x_cur, y = y_cur;
                    for (int pass = (k > 0 && x != px && y != py) ? 0 : 1; pass < 2; pass++) {
                        const int ex = pass ? x : (same ? x : px), ey = pass ? y : (same ? py : y);
                        const int u0 = u_cur;
                        u_cur += u_inc; u_rem += u_rem_inc; if (u_rem >= P) { u_rem -= P; u_cur++; }
                        if ((unsigned)(ex - min_x) > span_x || (unsigned)(ey - min_y) > span_y) continue;
                        const int u = hflip ? (cw - 1 - u0) : u0;
                        const uint8_t b = vram[(base + ((row_off + (uint32_t)u) >> 1)) & 0x7FFFFu];
                        const int pv = (u & 1) ? (b & 0xF) : (b >> 4);
                        if (pv) {
                            const uint16_t col = lut[pv];
                            const size_t o = ((size_t)ey * V1_FB_W + (size_t)ex) * 2u;
                            fb[o] = (uint8_t)(col >> 8);
                            fb[o + 1] = (uint8_t)col;
                        }
                    }
                    px = x; py = y;
                    if (n > 0) {
                        x_rem += adx; if (x_rem >= n) { x_rem -= n; x_cur += sx; }
                        y_rem += ady; if (y_rem >= n) { y_rem -= n; y_cur += sy; }
                    }
                }
                return;
            }
            for (int k = 0; k <= n; k++) {
                const int x = x_cur, y = y_cur;
                for (int pass = (k > 0 && x != px && y != py) ? 0 : 1; pass < 2; pass++) {
                    const int ex = pass ? x : (same ? x : px), ey = pass ? y : (same ? py : y);
                    const int u0 = u_cur;
                    u_cur += u_inc; u_rem += u_rem_inc; if (u_rem >= P) { u_rem -= P; u_cur++; }
                    const int draw_px = ((unsigned)(ex - min_x) <= span_x && (unsigned)(ey - min_y) <= span_y) &&
                                        (!mesh || !((ex ^ ey) & 1));
                    if (!draw_px && ecd) continue;
                    const int u = hflip ? (cw - 1 - u0) : u0;
                    const uint8_t b = vram[(base + ((row_off + (uint32_t)u) >> 1)) & 0x7FFFFu];
                    const int pv = (u & 1) ? (b & 0xF) : (b >> 4);
                    if (!ecd && pv == 0xF) { if (++ends >= 2) return; continue; }
                    if (draw_px && (spd || pv)) {
                        const uint16_t col = lut[pv];
                        const size_t o = ((size_t)ey * V1_FB_W + (size_t)ex) * 2u;
                        fb[o] = (uint8_t)(col >> 8);
                        fb[o + 1] = (uint8_t)col;
                    }
                }
                px = x; py = y;
                if (n > 0) {
                    x_rem += adx; if (x_rem >= n) { x_rem -= n; x_cur += sx; }
                    y_rem += ady; if (y_rem >= n) { y_rem -= n; y_cur += sy; }
                }
            }
            return;
        }
        int rc = g0 & 0x1F, gc = (g0 >> 5) & 0x1F, bc = (g0 >> 10) & 0x1F;
        const int dr = (g1 & 0x1F) - rc, dg = ((g1 >> 5) & 0x1F) - gc, db = ((g1 >> 10) & 0x1F) - bc;
        const int sr = dr < 0 ? -1 : 1, sg = dg < 0 ? -1 : 1, sb = db < 0 ? -1 : 1;
        const int adr = abs(dr), adg = abs(dg), adb = abs(db);
        const int rinc = n > 0 ? adr / n : 0, rri = n > 0 ? adr % n : 0;
        const int ginc = n > 0 ? adg / n : 0, gri = n > 0 ? adg % n : 0;
        const int binc = n > 0 ? adb / n : 0, bri = n > 0 ? adb % n : 0;
        int rrem = 0, grem = 0, brem = 0;
        uint16_t prev_gv = g0;
        for (int k = 0; k <= n; k++) {
            const int x = x_cur, y = y_cur;
            const uint16_t cur_gv = g_vary ? (uint16_t)((bc << 10) | (gc << 5) | rc) : g0;
            for (int pass = (k > 0 && x != px && y != py) ? 0 : 1; pass < 2; pass++) {
                const int ex = pass ? x : (same ? x : px), ey = pass ? y : (same ? py : y);
                const int u0 = u_cur;
                u_cur += u_inc; u_rem += u_rem_inc; if (u_rem >= P) { u_rem -= P; u_cur++; }
                const int draw_px = ((unsigned)(ex - min_x) <= span_x && (unsigned)(ey - min_y) <= span_y) &&
                                    (!mesh || !((ex ^ ey) & 1));
                if (!draw_px && ecd) continue;
                const int u = hflip ? (cw - 1 - u0) : u0;
                const uint8_t b = vram[(base + ((row_off + (uint32_t)u) >> 1)) & 0x7FFFFu];
                const int pv = (u & 1) ? (b & 0xF) : (b >> 4);
                if (!ecd && pv == 0xF) { if (++ends >= 2) return; continue; }
                if (draw_px && (spd || pv)) {
                    uint16_t col = lut[pv];
                    if (g_vary && (col & 0x8000)) col = gouraud_apply(col, pass ? cur_gv : prev_gv);
                    const size_t o = ((size_t)ey * V1_FB_W + (size_t)ex) * 2u;
                    if (cc) {
                        int skip = 0;
                        col = ccalc_apply_be(fb, o, col, cc, &skip);
                        if (skip) continue;
                    }
                    fb[o] = (uint8_t)(col >> 8);
                    fb[o + 1] = (uint8_t)col;
                }
            }
            px = x; py = y;
            if (n > 0) {
                x_rem += adx; if (x_rem >= n) { x_rem -= n; x_cur += sx; }
                y_rem += ady; if (y_rem >= n) { y_rem -= n; y_cur += sy; }
                if (g_vary) {
                    prev_gv = cur_gv;
                    rc += sr * rinc; rrem += rri; if (rrem >= n) { rrem -= n; rc += sr; }
                    gc += sg * ginc; grem += gri; if (grem >= n) { grem -= n; gc += sg; }
                    bc += sb * binc; brem += bri; if (brem >= n) { brem -= n; bc += sb; }
                }
            }
        }
        return;
    }

    const uint16_t colr = c->colr;
    const int g_vary = gouraud && (g0 != g1) && (n > 0);
    int rc = g0 & 0x1F, gc = (g0 >> 5) & 0x1F, bc = (g0 >> 10) & 0x1F;
    const int dr = (g1 & 0x1F) - rc, dg = ((g1 >> 5) & 0x1F) - gc, db = ((g1 >> 10) & 0x1F) - bc;
    const int sr = dr < 0 ? -1 : 1, sg = dg < 0 ? -1 : 1, sb = db < 0 ? -1 : 1;
    const int adr = abs(dr), adg = abs(dg), adb = abs(db);
    const int rinc = n > 0 ? adr / n : 0, rri = n > 0 ? adr % n : 0;
    const int ginc = n > 0 ? adg / n : 0, gri = n > 0 ? adg % n : 0;
    const int binc = n > 0 ? adb / n : 0, bri = n > 0 ? adb % n : 0;
    int rrem = 0, grem = 0, brem = 0;
    uint16_t prev_gv = g0;
    for (int k = 0; k <= n; k++) {
        const int x = x_cur, y = y_cur;
        const uint16_t cur_gv = g_vary ? (uint16_t)((bc << 10) | (gc << 5) | rc) : g0;
        for (int pass = (k > 0 && x != px && y != py) ? 0 : 1; pass < 2; pass++) {
            const int ex = pass ? x : (same ? x : px), ey = pass ? y : (same ? py : y);
            const int u0 = u_cur;
            u_cur += u_inc; u_rem += u_rem_inc; if (u_rem >= P) { u_rem -= P; u_cur++; }
            const int draw_px = ((unsigned)(ex - min_x) <= span_x && (unsigned)(ey - min_y) <= span_y) &&
                                (!mesh || !((ex ^ ey) & 1));
            if (!draw_px && ecd) continue;
            const int u = hflip ? (cw - 1 - u0) : u0;
            uint16_t col = 0;
            int vis = 0;
            if (cm == 0) {
                const uint8_t b = vram[(base + ((row_off + (uint32_t)u) >> 1)) & 0x7FFFFu];
                const int pv = (u & 1) ? (b & 0xF) : (b >> 4);
                if (!ecd && pv == 0xF) { if (++ends >= 2) return; continue; }
                if (draw_px && (spd || pv)) { col = (uint16_t)((colr & 0xFFF0) | pv); vis = 1; }
            } else if (cm <= 4) {
                const uint8_t pv = vram[(base + row_off + (uint32_t)u) & 0x7FFFFu];
                if (!ecd && pv == 0xFF) { if (++ends >= 2) return; continue; }
                if (draw_px && (spd || pv)) {
                    if (cm == 2) col = (uint16_t)((colr & 0xFFC0) | (pv & 0x3F));
                    else if (cm == 3) col = (uint16_t)((colr & 0xFF80) | (pv & 0x7F));
                    else col = (uint16_t)((colr & 0xFF00) | pv);
                    vis = 1;
                }
            } else {
                const uint16_t pv = vr16(vram, base + (row_off + (uint32_t)u) * 2u);
                if (!ecd && pv == 0x7FFF) { if (++ends >= 2) return; continue; }
                if (draw_px && (spd || (pv & 0x8000))) { col = pv; vis = 1; }
            }
            if (vis) {
                if (gouraud && (col & 0x8000)) col = gouraud_apply(col, pass ? cur_gv : prev_gv);
                const size_t o = ((size_t)ey * V1_FB_W + (size_t)ex) * 2u;
                if (cc) {
                    int skip = 0;
                    col = ccalc_apply_be(fb, o, col, cc, &skip);
                    if (skip) continue;
                }
                fb[o] = (uint8_t)(col >> 8);
                fb[o + 1] = (uint8_t)col;
            }
        }
        px = x; py = y;
        if (n > 0) {
            x_rem += adx; if (x_rem >= n) { x_rem -= n; x_cur += sx; }
            y_rem += ady; if (y_rem >= n) { y_rem -= n; y_cur += sy; }
            if (g_vary) {
                prev_gv = cur_gv;
                rc += sr * rinc; rrem += rri; if (rrem >= n) { rrem -= n; rc += sr; }
                gc += sg * ginc; grem += gri; if (grem >= n) { grem -= n; gc += sg; }
                bc += sb * binc; brem += bri; if (brem >= n) { brem -= n; bc += sb; }
            }
        }
    }
}

void v1_draw_cmd_1x(uint8_t *fb_be, const uint8_t *vram, const v1_cmd_t *c, int band_y0, int band_y1)
{
    if (band_y0 < 0) band_y0 = 0;
    if (band_y1 >= V1_FB_H_MAX) band_y1 = V1_FB_H_MAX - 1;
    if (band_y0 > band_y1) return;

    /* Fallback for rare modes (MSB-only, user-clip-outside, lines) using v1_cmd_jobs + band clip. */
    if (c->kind == V1K_LINE || (c->cmd_mode & 0x8000) || ((c->cmd_mode & 0x600) == 0x600)) {
        v1_cmd_t cc_tmp = *c;
        if (cc_tmp.sys_clip_y > band_y1) cc_tmp.sys_clip_y = (int16_t)band_y1;
        if (band_y0 > 0 && ((cc_tmp.cmd_mode & 0x600) != 0x600)) {
            if (cc_tmp.cmd_mode & 0x400) {
                if (cc_tmp.uclip_y0 < band_y0) cc_tmp.uclip_y0 = (int16_t)band_y0;
                if (cc_tmp.uclip_y1 > band_y1) cc_tmp.uclip_y1 = (int16_t)band_y1;
            } else {
                cc_tmp.cmd_mode |= 0x400;
                cc_tmp.uclip_x0 = 0; cc_tmp.uclip_x1 = V1_FB_W - 1;
                cc_tmp.uclip_y0 = (int16_t)band_y0; cc_tmp.uclip_y1 = (int16_t)band_y1;
            }
        }
        v1_job_t stack_jobs[256];
        v1_job_t *jobs = stack_jobs;
        int cap = 256, n;
        while ((n = v1_cmd_jobs(&cc_tmp, 0, 1, jobs, cap)) < 0) {
            cap *= 2;
            jobs = (jobs == stack_jobs) ? (v1_job_t *)malloc((size_t)cap * sizeof *jobs)
                                        : (v1_job_t *)realloc(jobs, (size_t)cap * sizeof *jobs);
        }
        const v1_target_t t = { fb_be, NULL, 1, band_y1 + 1 };
        for (int i = 0; i < n; i++) v1_raster_job(&t, vram, &cc_tmp, &jobs[i]);
        if (jobs != stack_jobs) free(jobs);
        return;
    }

    int min_x = 0, min_y = band_y0;
    int max_x = c->sys_clip_x < (V1_FB_W - 1) ? c->sys_clip_x : (V1_FB_W - 1);
    int max_y = c->sys_clip_y < band_y1 ? c->sys_clip_y : band_y1;
    if (c->cmd_mode & 0x400) {
        if (c->uclip_x0 > min_x) min_x = c->uclip_x0;
        if (c->uclip_y0 > min_y) min_y = c->uclip_y0;
        if (c->uclip_x1 < max_x) max_x = c->uclip_x1;
        if (c->uclip_y1 < max_y) max_y = c->uclip_y1;
    }
    if (min_x > max_x || min_y > max_y) return;

    if (c->kind == V1K_RECT) {
        const int dw = c->x[1], dh = c->y[1];
        if (dw <= 0 || dh <= 0 || dw > 2048 || dh > 2048) return;
        const int x0 = c->x[0], y0 = c->y[0];
        if (x0 > max_x || x0 + dw - 1 < min_x) return;
        int r0 = min_y - y0; if (r0 < 0) r0 = 0;
        int r1 = max_y - y0; if (r1 >= dh) r1 = dh - 1;
        if (r0 > r1) return;

        const unsigned span_x = (unsigned)(max_x - min_x);
        const int u_inc = c->w / dw, u_rem_inc = c->w % dw;
        const int hflip = c->hflip, vflip = c->vflip, cw = c->w, ch = c->h;
        const int ecd = (c->cmd_mode & 0x80) != 0, spd = (c->cmd_mode & 0x40) != 0;
        const int mesh = (c->cmd_mode & 0x100) != 0;
        const int cc = c->ccalc & 3;
        const int gouraud = c->gouraud;
        const int cm = c->color_mode;
        const uint32_t base = c->srca;
        const uint16_t colr = c->colr;

        uint16_t lut[16];
        int flat_lut = 0;
        if (cm == 1) {
            for (int i = 0; i < 16; i++) lut[i] = vr16(vram, c->lut + (uint32_t)i * 2u);
            if (!gouraud && (cc == 0 || cc == 2)) {
                if (cc == 2)
                    for (int i = 0; i < 16; i++) if (lut[i] & 0x8000) lut[i] = (uint16_t)(0x8000 | ((lut[i] >> 1) & 0x3DEF));
                flat_lut = 1;
            } else if (gouraud && c->grd[0] == c->grd[1] && c->grd[0] == c->grd[2] && c->grd[0] == c->grd[3] && (cc == 0 || cc == 2)) {
                for (int i = 0; i < 16; i++) {
                    if (lut[i] & 0x8000) {
                        lut[i] = gouraud_apply(lut[i], c->grd[0]);
                        if (cc == 2) lut[i] = (uint16_t)(0x8000 | ((lut[i] >> 1) & 0x3DEF));
                    }
                }
                flat_lut = 1;
            }
        }

        for (int r = r0; r <= r1; r++) {
            const int y = y0 + r;
            const int tr = (int)((int64_t)r * ch / dh);
            const int t = vflip ? (ch - 1 - tr) : tr;
            const uint32_t row_off = (uint32_t)(t * cw);
            uint8_t *const fb_row = fb_be + (size_t)y * (V1_FB_W * 2);
            int u_cur = 0, u_rem = 0, ends = 0;
            if (flat_lut) {
                for (int i = 0, x = x0; i < dw; i++, x++) {
                    const int u0 = u_cur;
                    u_cur += u_inc; u_rem += u_rem_inc; if (u_rem >= dw) { u_rem -= dw; u_cur++; }
                    const int draw_px = ((unsigned)(x - min_x) <= span_x) && (!mesh || !((x ^ y) & 1));
                    if (!draw_px && ecd) continue;
                    const int u = hflip ? (cw - 1 - u0) : u0;
                    const uint8_t b = vram[(base + ((row_off + (uint32_t)u) >> 1)) & 0x7FFFFu];
                    const int pv = (u & 1) ? (b & 0xF) : (b >> 4);
                    if (!ecd && pv == 0xF) { if (++ends >= 2) break; continue; }
                    if (draw_px && (spd || pv)) {
                        const uint16_t col = lut[pv];
                        fb_row[x * 2] = (uint8_t)(col >> 8);
                        fb_row[x * 2 + 1] = (uint8_t)col;
                    }
                }
                continue;
            }
            const uint16_t g0 = gouraud ? lerp_rgb(c->grd[0], c->grd[3], r, dh - 1) : 0;
            const uint16_t g1 = gouraud ? lerp_rgb(c->grd[1], c->grd[2], r, dh - 1) : 0;
            for (int i = 0, x = x0; i < dw; i++, x++) {
                const int u0 = u_cur;
                u_cur += u_inc; u_rem += u_rem_inc; if (u_rem >= dw) { u_rem -= dw; u_cur++; }
                const int draw_px = ((unsigned)(x - min_x) <= span_x) && (!mesh || !((x ^ y) & 1));
                if (!draw_px && ecd) continue;
                const int u = hflip ? (cw - 1 - u0) : u0;
                uint16_t col = 0;
                int vis = 0;
                if (cm <= 1) {
                    const uint8_t b = vram[(base + ((row_off + (uint32_t)u) >> 1)) & 0x7FFFFu];
                    const int pv = (u & 1) ? (b & 0xF) : (b >> 4);
                    if (!ecd && pv == 0xF) { if (++ends >= 2) break; continue; }
                    if (draw_px && (spd || pv)) {
                        col = (cm == 0) ? (uint16_t)((colr & 0xFFF0) | pv) : lut[pv];
                        vis = 1;
                    }
                } else if (cm <= 4) {
                    const uint8_t pv = vram[(base + row_off + (uint32_t)u) & 0x7FFFFu];
                    if (!ecd && pv == 0xFF) { if (++ends >= 2) break; continue; }
                    if (draw_px && (spd || pv)) {
                        if (cm == 2) col = (uint16_t)((colr & 0xFFC0) | (pv & 0x3F));
                        else if (cm == 3) col = (uint16_t)((colr & 0xFF80) | (pv & 0x7F));
                        else col = (uint16_t)((colr & 0xFF00) | pv);
                        vis = 1;
                    }
                } else {
                    const uint16_t pv = vr16(vram, base + (row_off + (uint32_t)u) * 2u);
                    if (!ecd && pv == 0x7FFF) { if (++ends >= 2) break; continue; }
                    if (draw_px && (spd || (pv & 0x8000))) { col = pv; vis = 1; }
                }
                if (vis) {
                    if (gouraud && (col & 0x8000)) col = gouraud_apply(col, lerp_rgb(g0, g1, i, dw - 1));
                    if (cc) {
                        int skip = 0;
                        col = ccalc_apply_be(fb_row, (size_t)x * 2u, col, cc, &skip);
                        if (skip) continue;
                    }
                    fb_row[x * 2] = (uint8_t)(col >> 8);
                    fb_row[x * 2 + 1] = (uint8_t)col;
                }
            }
        }
        return;
    }

    /* V1K_QUAD: distorted sprite or polygon */
    int qx0 = c->x[0], qx1 = c->x[0], qy0 = c->y[0], qy1 = c->y[0];
    for (int i = 1; i < 4; i++) {
        if (c->x[i] < qx0) qx0 = c->x[i]; else if (c->x[i] > qx1) qx1 = c->x[i];
        if (c->y[i] < qy0) qy0 = c->y[i]; else if (c->y[i] > qy1) qy1 = c->y[i];
    }
    if (qx1 < min_x || qx0 > max_x || qy1 < min_y || qy0 > max_y) return;

    const int dxl = c->x[3] - c->x[0], dyl = c->y[3] - c->y[0];
    const int dxr = c->x[2] - c->x[1], dyr = c->y[2] - c->y[1];
    const int adxl = abs(dxl), adyl = abs(dyl), adxr = abs(dxr), adyr = abs(dyr);
    const int l = vmax(adxl, adyl), r = vmax(adxr, adyr);
    const int n = vmax(l, r);
    if (n > 2048) return;

    /* Fast path for untextured axis-aligned flat rectangle (e.g. HUD clear polygon). */
    if (!c->textured && !c->gouraud && (c->ccalc & 3) == 0 && !(c->cmd_mode & 0x100) &&
        c->y[0] == c->y[1] && c->y[2] == c->y[3] && c->x[0] == c->x[3] && c->x[1] == c->x[2]) {
        int rx0 = c->x[0] < c->x[1] ? c->x[0] : c->x[1];
        int rx1 = c->x[0] < c->x[1] ? c->x[1] : c->x[0];
        int ry0 = c->y[0] < c->y[3] ? c->y[0] : c->y[3];
        int ry1 = c->y[0] < c->y[3] ? c->y[3] : c->y[0];
        if (rx0 < min_x) rx0 = min_x;
        if (rx1 > max_x) rx1 = max_x;
        if (ry0 < min_y) ry0 = min_y;
        if (ry1 > max_y) ry1 = max_y;
        if (rx0 > rx1 || ry0 > ry1) return;
        size_t cnt = (size_t)(rx1 - rx0 + 1);
        if (c->colr == 0) {
            for (int y = ry0; y <= ry1; y++)
                memset(fb_be + ((size_t)y * V1_FB_W + (size_t)rx0) * 2u, 0, cnt * 2u);
        } else {
            uint8_t hi = (uint8_t)(c->colr >> 8), lo = (uint8_t)c->colr;
            for (int y = ry0; y <= ry1; y++) {
                uint8_t *row = fb_be + ((size_t)y * V1_FB_W + (size_t)rx0) * 2u;
                for (size_t i = 0; i < cnt; i++) { row[i * 2] = hi; row[i * 2 + 1] = lo; }
            }
        }
        return;
    }

    uint16_t lut16[16];
    int lut_preshaded = 0;
    const int flat_g = c->gouraud && (c->grd[0] == c->grd[1] && c->grd[0] == c->grd[2] && c->grd[0] == c->grd[3]);
    if (c->textured && c->color_mode == 1) {
        const uint32_t la = c->lut;
        for (int i = 0; i < 16; i++) lut16[i] = vr16(vram, la + (uint32_t)i * 2u);
        if (flat_g || (!c->gouraud && (c->ccalc & 3) == 2)) {
            const int half = ((c->ccalc & 3) == 2);
            for (int i = 0; i < 16; i++) {
                if (lut16[i] & 0x8000) {
                    if (flat_g) lut16[i] = gouraud_apply(lut16[i], c->grd[0]);
                    if (half) lut16[i] = (uint16_t)(0x8000 | ((lut16[i] >> 1) & 0x3DEF));
                }
            }
            lut_preshaded = 1;
        }
    }

    const int n1 = n + 1, l1 = l + 1, r1 = r + 1;
    const int sxl = dxl < 0 ? -1 : 1, syl = dyl < 0 ? -1 : 1;
    const int sxr = dxr < 0 ? -1 : 1, syr = dyr < 0 ? -1 : 1;
    int x0 = c->x[0], y0 = c->y[0], x1 = c->x[1], y1 = c->y[1];
    int kl_rem = 0, kr_rem = 0;
    int xl_rem = 0, yl_rem = 0, xr_rem = 0, yr_rem = 0;
    const int t_inc = c->textured ? (c->h / n1) : 0;
    const int t_rem_inc = c->textured ? (c->h % n1) : 0;
    int t_cur = 0, t_rem = 0;

    for (int i = 0; i <= n; i++) {
        if (!((y0 < min_y && y1 < min_y) || (y0 > max_y && y1 > max_y) ||
              (x0 < min_x && x1 < min_x) || (x0 > max_x && x1 > max_x))) {
            uint16_t g0 = 0, g1 = 0;
            if (c->gouraud) {
                if (flat_g) { g0 = g1 = c->grd[0]; }
                else {
                    g0 = lerp_rgb(c->grd[0], c->grd[3], i, n);
                    g1 = lerp_rgb(c->grd[1], c->grd[2], i, n);
                }
            }
            raster_dda_line_1x(fb_be, vram, c, x0, y0, x1, y1, t_cur, g0, g1,
                               min_x, max_x, min_y, max_y, lut16, lut_preshaded);
        }
        kl_rem += l1;
        if (kl_rem >= n1) {
            kl_rem -= n1;
            if (l > 0) {
                xl_rem += adxl; if (xl_rem >= l) { xl_rem -= l; x0 += sxl; }
                yl_rem += adyl; if (yl_rem >= l) { yl_rem -= l; y0 += syl; }
            }
        }
        kr_rem += r1;
        if (kr_rem >= n1) {
            kr_rem -= n1;
            if (r > 0) {
                xr_rem += adxr; if (xr_rem >= r) { xr_rem -= r; x1 += sxr; }
                yr_rem += adyr; if (yr_rem >= r) { yr_rem -= r; y1 += syr; }
            }
        }
        if (c->textured) {
            t_cur += t_inc; t_rem += t_rem_inc;
            if (t_rem >= n1) { t_rem -= n1; t_cur++; }
        }
    }
}
