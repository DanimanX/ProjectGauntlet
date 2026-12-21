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

void v1_erase(const v1_target_t *dst, int x0, int y0, int x1, int y1, uint16_t value)
{
    const int n = dst->scale;
    if (x1 > V1_FB_W) x1 = V1_FB_W;
    if (y1 >= V1_FB_H) y1 = V1_FB_H - 1;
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
    const int n = dst->scale;
    if (x < 0 || y < 0 || x >= V1_FB_W * n || y >= V1_FB_H * n) return 0;
    if (x > (c->sys_clip_x + 1) * n - 1 || y > (c->sys_clip_y + 1) * n - 1) return 0;
    if (c->cmd_mode & 0x400) {                          /* user clipping */
        int in = x >= c->uclip_x0 * n && x <= (c->uclip_x1 + 1) * n - 1 &&
                 y >= c->uclip_y0 * n && y <= (c->uclip_y1 + 1) * n - 1;
        if (c->cmd_mode & 0x200) { if (in) return 0; }  /* draw outside */
        else if (!in) return 0;
    }
    return 1;
}

static uint16_t gouraud_apply(uint16_t c, uint16_t g)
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
static void raster_dda(const v1_target_t *dst, const uint8_t *vram, const v1_cmd_t *c, const v1_job_t *j)
{
    const int dx = j->x1 - j->x0, dy = j->y1 - j->y0;
    const int adx = abs(dx), ady = abs(dy);
    const int n = adx > ady ? adx : ady;
    const int P = n + 1 + (adx < ady ? adx : ady);
    const int same = (dx < 0) == (dy < 0);             /* corner pixel: (new x, old y) if dx, dy share a sign */
    int px = j->x0, py = j->y0, q = 0, ends = 0;
    if (n > 2048 * dst->scale) return;
    const int lim_x = V1_FB_W * dst->scale, lim_y = V1_FB_H * dst->scale;
    if ((j->x0 < 0 && j->x1 < 0) || (j->x0 >= lim_x && j->x1 >= lim_x)) return;
    if ((j->y0 < 0 && j->y1 < 0) || (j->y0 >= lim_y && j->y1 >= lim_y)) return;
    const int64_t u_step = (c->textured && P > 0) ? (((int64_t)j->unum << 20) / P) : 0;
    int64_t u_acc = 0;
    const int64_t x_step = (n > 0) ? (((int64_t)dx << 20) / n) : 0;
    const int64_t y_step = (n > 0) ? (((int64_t)dy << 20) / n) : 0;
    int64_t x_acc = (int64_t)j->x0 << 20;
    int64_t y_acc = (int64_t)j->y0 << 20;

    /* Fast path for 1x distorted sprites & polygons (mesh water splashes, 3D quads):
     * hoists clip/mode/row_off out of the per-pixel loop and skips VRAM fetch on
     * mesh-discarded pixels when end-code is disabled (ecd). */
    if (dst->scale == 1 && dst->be && !dst->ne && !c->gouraud && (c->ccalc & 3) == 0 && !(c->cmd_mode & 0x8400)) {
        const int max_x = c->sys_clip_x < (V1_FB_W - 1) ? c->sys_clip_x : (V1_FB_W - 1);
        const int max_y = c->sys_clip_y < (V1_FB_H - 1) ? c->sys_clip_y : (V1_FB_H - 1);
        const int mesh = (c->cmd_mode & 0x100) != 0;
        const int textured = c->textured;
        const int hflip = c->hflip, cw = c->w;
        const int t = textured ? (c->vflip ? (c->h - 1 - j->t) : j->t) : 0;
        const uint32_t row_off = (uint32_t)(t * cw);
        const uint32_t base = c->srca, lut = c->lut;
        const int ecd = (c->cmd_mode & 0x80) != 0, spd = (c->cmd_mode & 0x40) != 0;
        const int cm = c->color_mode;
        const uint16_t colr = c->colr;
        uint8_t *const fb = dst->be;
        for (int k = 0; k <= n; k++) {
            const int x = (k == n) ? j->x1 : (int)(x_acc >> 20);
            const int y = (k == n) ? j->y1 : (int)(y_acc >> 20);
            x_acc += x_step;
            y_acc += y_step;
            for (int pass = (k > 0 && x != px && y != py) ? 0 : 1; pass < 2; pass++) {
                const int ex = pass ? x : (same ? x : px), ey = pass ? y : (same ? py : y);
                const int u_cur = (int)(u_acc >> 20);
                u_acc += u_step;
                const int in_bounds = ((unsigned)ex <= (unsigned)max_x && (unsigned)ey <= (unsigned)max_y);
                const int draw_px = in_bounds && (!mesh || !((ex ^ ey) & 1));
                if (!textured) {
                    if (draw_px) {
                        size_t o = ((size_t)ey * V1_FB_W + (size_t)ex) * 2u;
                        fb[o] = (uint8_t)(colr >> 8);
                        fb[o + 1] = (uint8_t)colr;
                    }
                    continue;
                }
                if (!draw_px && ecd) continue;
                int u = hflip ? (cw - 1 - u_cur) : u_cur;
                uint16_t col = 0;
                int vis = 0;
                if (cm <= 1) {
                    uint8_t b = vram[(base + ((row_off + (uint32_t)u) >> 1)) & 0x7FFFFu];
                    int pv = (u & 1) ? (b & 0xF) : (b >> 4);
                    if (!ecd && pv == 0xF) { if (++ends >= 2) return; continue; }
                    if (draw_px && (spd || pv)) {
                        col = (cm == 0) ? (uint16_t)((colr & 0xFFF0) | pv) : vr16(vram, lut + (uint32_t)pv * 2u);
                        vis = 1;
                    }
                } else if (cm <= 4) {
                    uint8_t pv = vram[(base + row_off + (uint32_t)u) & 0x7FFFFu];
                    if (!ecd && pv == 0xFF) { if (++ends >= 2) return; continue; }
                    if (draw_px && (spd || pv)) {
                        if (cm == 2) col = (uint16_t)((colr & 0xFFC0) | (pv & 0x3F));
                        else if (cm == 3) col = (uint16_t)((colr & 0xFF80) | (pv & 0x7F));
                        else col = (uint16_t)((colr & 0xFF00) | pv);
                        vis = 1;
                    }
                } else {
                    uint16_t pv = vr16(vram, base + (row_off + (uint32_t)u) * 2u);
                    if (!ecd && pv == 0x7FFF) { if (++ends >= 2) return; continue; }
                    if (draw_px && (spd || (pv & 0x8000))) { col = pv; vis = 1; }
                }
                if (vis) {
                    size_t o = ((size_t)ey * V1_FB_W + (size_t)ex) * 2u;
                    fb[o] = (uint8_t)(col >> 8);
                    fb[o + 1] = (uint8_t)col;
                }
            }
            px = x;
            py = y;
        }
        return;
    }
    int32_t gr0 = (j->g0 & 0x1F) << 16, gg0 = ((j->g0 >> 5) & 0x1F) << 16, gb0 = ((j->g0 >> 10) & 0x1F) << 16;
    int32_t gr_s = (c->gouraud && n > 0) ? ((((j->g1 & 0x1F) - (j->g0 & 0x1F)) << 16) / n) : 0;
    int32_t gg_s = (c->gouraud && n > 0) ? (((((j->g1 >> 5) & 0x1F) - ((j->g0 >> 5) & 0x1F)) << 16) / n) : 0;
    int32_t gb_s = (c->gouraud && n > 0) ? (((((j->g1 >> 10) & 0x1F) - ((j->g0 >> 10) & 0x1F)) << 16) / n) : 0;
    for (int k = 0; k <= n; k++) {
        const int x = (k == n) ? j->x1 : (int)(x_acc >> 20);
        const int y = (k == n) ? j->y1 : (int)(y_acc >> 20);
        x_acc += x_step;
        y_acc += y_step;
        for (int pass = (k > 0 && x != px && y != py) ? 0 : 1; pass < 2; pass++) {
            const int ex = pass ? x : (same ? x : px), ey = pass ? y : (same ? py : y);
            const int kk = pass ? k : k - 1;
            uint16_t col = c->colr;
            int vis = 1;
            if (c->textured) {
                vis = texel(vram, c, (int)(u_acc >> 20), j->t, &col, &ends);
                if (ends >= 2) return;
            }
            u_acc += u_step;
            q++;
            if (vis) {
                uint16_t gv = 0;
                if (c->gouraud) {
                    int r = (gr0 + gr_s * kk) >> 16;
                    int g = (gg0 + gg_s * kk) >> 16;
                    int b = (gb0 + gb_s * kk) >> 16;
                    gv = (uint16_t)((b << 10) | (g << 5) | r);
                }
                plot(dst, c, ex, ey, col, gv);
            }
        }
        px = x;
        py = y;
    }
    (void)q;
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
    /* Fast path: horizontal 1x textured sprite scanline (no user clip, no MSB-only, no gouraud, ccalc==0). */
    if (dy == 0 && dst->scale == 1 && !c->gouraud && (c->ccalc & 3) == 0 && !(c->cmd_mode & 0x8400) && c->textured && dst->be && !dst->ne) {
        const int max_y = c->sys_clip_y < (V1_FB_H - 1) ? c->sys_clip_y : (V1_FB_H - 1);
        if (y < 0 || y > max_y) return;
        const int max_x = c->sys_clip_x < (V1_FB_W - 1) ? c->sys_clip_x : (V1_FB_W - 1);
        if ((j->x0 < 0 && j->x1 < 0) || (j->x0 > max_x && j->x1 > max_x)) return;
        const int64_t u_denom = (int64_t)n + (int64_t)(j->uplus & 1);
        const int64_t u_step = (u_denom > 0) ? (((int64_t)j->unum << 20) / u_denom) : 0;
        int64_t u_acc = 0;
        const int t = c->vflip ? (c->h - 1 - j->t) : j->t;
        const int hflip = c->hflip, cw = c->w;
        const int ecd = (c->cmd_mode & 0x80) != 0, spd = (c->cmd_mode & 0x40) != 0;
        const int mesh = (c->cmd_mode & 0x100) != 0;
        const uint32_t row_off = (uint32_t)(t * cw);
        const uint32_t base = c->srca;
        uint8_t *const fb_row = dst->be + (size_t)y * (V1_FB_W * 2);
        const int cm = c->color_mode;
        const uint16_t colr = c->colr;
        const uint32_t lut = c->lut;
        for (int i = 0; i <= n; i++, x += sx) {
            int u = (int)(u_acc >> 20);
            u_acc += u_step;
            if (hflip) u = cw - 1 - u;
            uint16_t col = 0;
            int vis = 0;
            if (cm <= 1) {
                uint8_t b = vram[(base + ((row_off + (uint32_t)u) >> 1)) & 0x7FFFFu];
                int px = (u & 1) ? (b & 0xF) : (b >> 4);
                if (!ecd && px == 0xF) { if (++ends >= 2) return; continue; }
                if (spd || px) {
                    col = (cm == 0) ? (uint16_t)((colr & 0xFFF0) | px) : vr16(vram, lut + (uint32_t)px * 2);
                    vis = 1;
                }
            } else if (cm <= 4) {
                uint8_t px = vram[(base + row_off + (uint32_t)u) & 0x7FFFFu];
                if (!ecd && px == 0xFF) { if (++ends >= 2) return; continue; }
                if (spd || px) {
                    if (cm == 2) col = (uint16_t)((colr & 0xFFC0) | (px & 0x3F));
                    else if (cm == 3) col = (uint16_t)((colr & 0xFF80) | (px & 0x7F));
                    else col = (uint16_t)((colr & 0xFF00) | px);
                    vis = 1;
                }
            } else {
                uint16_t px = vr16(vram, base + (row_off + (uint32_t)u) * 2u);
                if (!ecd && px == 0x7FFF) { if (++ends >= 2) return; continue; }
                if (spd || (px & 0x8000)) { col = px; vis = 1; }
            }
            if (vis && (unsigned)x <= (unsigned)max_x && (!mesh || !((x ^ y) & 1))) {
                fb_row[x * 2] = (uint8_t)(col >> 8);
                fb_row[x * 2 + 1] = (uint8_t)col;
            }
        }
        return;
    }
    const int64_t u_denom = (int64_t)n + (int64_t)(j->uplus & 1);
    const int64_t u_step = (c->textured && u_denom > 0) ? (((int64_t)j->unum << 20) / u_denom) : 0;
    int64_t u_acc = 0;
    for (int i = 0; i <= n; i++) {
        uint16_t col = c->colr;
        int vis = 1;
        if (c->textured) {
            vis = texel(vram, c, (int)(u_acc >> 20), j->t, &col, &ends);
            u_acc += u_step;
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
        for (int i = 0; i < 4; i++) { xs[i] = c->x[i] * N + h; ys[i] = c->y[i] * N + h; }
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
