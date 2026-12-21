/* FireHearth recomp: VDP1 (sprite / polygon processor), software reference renderer.
 *
 * Walks the command table in VRAM and draws into the back framebuffer (512x256, 16 bpp; 8 bpp
 * mode is stored the same way with byte pixels). Quads are rasterised the way the hardware
 * does it: lines stepped between the left (A-D) and right (B-C) edges, each line drawn with
 * an extra pixel on diagonal steps so that no holes appear. */
#include "saturn.h"
#include "vdp1_raster.h"
#include "video_log.h"

#include <stdlib.h>
#include <string.h>

static inline uint16_t vr16(const vdp1_t *v, uint32_t a) { a &= 0x7FFFE; return (uint16_t)(v->vram[a] << 8 | v->vram[a + 1]); }


void vdp1_reset(saturn_t *s)
{
    vdp1_t *v = &s->vdp1;
    memset(v->vram, 0, sizeof v->vram);
    memset(v->fb, 0, sizeof v->fb);
    v->draw_fb = 0;
    v->tvmr = v->fbcr = v->ptmr = 0;
    v->ewdr = 0; v->ewlr = 0; v->ewrr = (uint16_t)((320 / 8) << 9 | 223);
    v->edsr = 0;
    v->sys_clip_x = 319; v->sys_clip_y = 223;
}

static int sext13(uint16_t v) { return (int)(int16_t)(uint16_t)(v << 3) >> 3; }

static void erase_fb(saturn_t *s, int which)
{
    vdp1_t *v = &s->vdp1;
    const v1_target_t t = { v->fb[which], NULL, 1 };
    const int x0 = ((v->ewlr >> 9) & 0x3F) * 8, y0 = v->ewlr & 0x1FF;
    const int x1 = ((v->ewrr >> 9) & 0x7F) * 8, y1 = v->ewrr & 0x1FF;
    vlog_erase(s, which, x0, y0, x1, y1, v->ewdr);
    v1_erase(&t, x0, y0, x1, y1, v->ewdr);
}

/* Draws one decoded command at 1x into the draw framebuffer. */
static void draw_cmd(saturn_t *s, const v1_cmd_t *c)
{
    vdp1_t *v = &s->vdp1;
    vlog_draw_cmd(s, c);
    static v1_job_t *jobs;
    static int cap;
    int n;
    while ((n = v1_cmd_jobs(c, 0, 1, jobs, cap)) < 0) {
        cap = cap ? cap * 2 : 4096;
        jobs = (v1_job_t *)realloc(jobs, (size_t)cap * sizeof *jobs);
    }
    const v1_target_t t = { v->fb[v->draw_fb], NULL, 1 };
    for (int i = 0; i < n; i++) v1_raster_job(&t, v->vram, c, &jobs[i]);
}

void vdp1_draw(saturn_t *s)
{
    vdp1_t *v = &s->vdp1;
    uint32_t addr = 0, ret = 0;
    int has_ret = 0, count = 0;
    v->edsr = (uint16_t)((v->edsr & 2) ? 1 : 0);
    vlog_draw_begin(s, v->draw_fb);
    for (; count < 20000; count++) {
        uint32_t a = addr & 0x7FFFF;
        uint16_t ctrl = vr16(v, a);
        v->copr = (uint16_t)(a >> 3);
        if (ctrl & 0x8000) break;                       /* end */
        int jp = (ctrl >> 12) & 7;
        if (!(jp & 4)) {                                /* not skipped */
            v1_cmd_t d;
            memset(&d, 0, sizeof d);
            d.cmd_mode = vr16(v, a + 4);
            d.colr = vr16(v, a + 6);
            d.srca = (uint32_t)vr16(v, a + 8) * 8;
            uint16_t size = vr16(v, a + 10);
            d.w = (uint16_t)(((size >> 8) & 0x3F) * 8);
            d.h = size & 0xFF;
            d.color_mode = (uint8_t)((d.cmd_mode >> 3) & 7);
            d.ccalc = (uint8_t)(d.cmd_mode & 7);
            d.gouraud = (d.ccalc & 4) != 0;
            d.hflip = (ctrl >> 4) & 1;
            d.vflip = (ctrl >> 5) & 1;
            d.lut = (uint32_t)d.colr * 8;
            d.sys_clip_x = v->sys_clip_x; d.sys_clip_y = v->sys_clip_y;
            d.uclip_x0 = v->user_clip_x0; d.uclip_y0 = v->user_clip_y0;
            d.uclip_x1 = v->user_clip_x1; d.uclip_y1 = v->user_clip_y1;
            if (d.gouraud) {
                uint32_t g = (uint32_t)vr16(v, a + 0x1C) * 8;
                for (int i = 0; i < 4; i++) d.grd[i] = vr16(v, g + (uint32_t)i * 2);
            }
            int xa = sext13(vr16(v, a + 0x0C)), ya = sext13(vr16(v, a + 0x0E));
            int xb = sext13(vr16(v, a + 0x10)), yb = sext13(vr16(v, a + 0x12));
            int xc = sext13(vr16(v, a + 0x14)), yc = sext13(vr16(v, a + 0x16));
            int xd = sext13(vr16(v, a + 0x18)), yd = sext13(vr16(v, a + 0x1A));
            const int lx = v->local_x, ly = v->local_y;
            const int xs[4] = { xa + lx, xb + lx, xc + lx, xd + lx }, ys[4] = { ya + ly, yb + ly, yc + ly, yd + ly };
            int draw = 1;
            switch (ctrl & 0xF) {
            case 0x0:                                   /* normal sprite */
                d.kind = V1K_RECT; d.textured = 1;
                d.x[0] = (int16_t)xs[0]; d.y[0] = (int16_t)ys[0]; d.x[1] = (int16_t)d.w; d.y[1] = (int16_t)d.h;
                break;
            case 0x1: {                                 /* scaled sprite */
                int zp = (ctrl >> 8) & 0xF;
                int x0, y0, dw, dh;
                if (zp == 0) {
                    x0 = xa; y0 = ya; dw = xc - xa + 1; dh = yc - ya + 1;
                    if (dw <= 0) { x0 = xc; dw = xa - xc + 1; d.hflip ^= 1; }
                    if (dh <= 0) { y0 = yc; dh = ya - yc + 1; d.vflip ^= 1; }
                } else {
                    dw = xb; dh = yb;
                    int hx = zp & 3, vy = (zp >> 2) & 3;
                    x0 = hx == 1 ? xa : hx == 2 ? xa - dw / 2 : xa - dw;
                    y0 = vy == 1 ? ya : vy == 2 ? ya - dh / 2 : ya - dh;
                    if (dw < 0) { dw = -dw; x0 -= dw; d.hflip ^= 1; }
                    if (dh < 0) { dh = -dh; y0 -= dh; d.vflip ^= 1; }
                }
                d.kind = V1K_RECT; d.textured = 1;
                d.x[0] = (int16_t)(x0 + lx); d.y[0] = (int16_t)(y0 + ly); d.x[1] = (int16_t)dw; d.y[1] = (int16_t)dh;
                break;
            }
            case 0x2: case 0x3: case 0x4:               /* distorted sprite, polygon */
                d.kind = V1K_QUAD; d.textured = (ctrl & 0xF) != 0x4;
                for (int i = 0; i < 4; i++) { d.x[i] = (int16_t)xs[i]; d.y[i] = (int16_t)ys[i]; }
                break;
            case 0x5: case 0x7: case 0x6:               /* polyline, line */
                d.kind = V1K_LINE; d.segs = (ctrl & 0xF) == 0x6 ? 1 : 4;
                for (int i = 0; i < 4; i++) { d.x[i] = (int16_t)xs[i]; d.y[i] = (int16_t)ys[i]; }
                break;
            case 0x8: case 0xB:                         /* user clipping */
                v->user_clip_x0 = (int16_t)(vr16(v, a + 0x0C) & 0x3FF); v->user_clip_y0 = (int16_t)(vr16(v, a + 0x0E) & 0x1FF);
                v->user_clip_x1 = (int16_t)(vr16(v, a + 0x14) & 0x3FF); v->user_clip_y1 = (int16_t)(vr16(v, a + 0x16) & 0x1FF);
                draw = 0;
                break;
            case 0x9:                                   /* system clipping */
                v->sys_clip_x = (int16_t)(vr16(v, a + 0x14) & 0x3FF); v->sys_clip_y = (int16_t)(vr16(v, a + 0x16) & 0x1FF);
                draw = 0;
                break;
            case 0xA:                                   /* local coordinates */
                v->local_x = (int16_t)xa; v->local_y = (int16_t)ya;
                draw = 0;
                break;
            default: draw = 0; break;
            }
            if (draw && !s->skip_video) draw_cmd(s, &d);
        }
        v->lopr = (uint16_t)(a >> 3);
        switch (jp & 3) {
        case 0: addr = a + 32; break;
        case 1: addr = (uint32_t)vr16(v, a + 2) * 8; break;
        case 2:
            if (!has_ret) { ret = a + 32; has_ret = 1; }
            addr = (uint32_t)vr16(v, a + 2) * 8;
            break;
        case 3:
            if (has_ret) { addr = ret; has_ret = 0; } else addr = a + 32;
            break;
        }
    }
    vlog_draw_end(s, v->draw_fb);
    v->edsr |= 2;
    v->frame_drawn = 1;
    scu_raise(s, SCU_SPRITE);
    scu_dma_trigger(s, 6);
}

/* ------------------------------------------------------- frame handling */

static void swap(saturn_t *s)
{
    vdp1_t *v = &s->vdp1;
    v->draw_fb ^= 1;
    v->edsr = (uint16_t)((v->edsr & 2) ? 1 : 0);      /* previous end -> BEF */
}

void vdp1_vblank_in(saturn_t *s)
{
    vdp1_t *v = &s->vdp1;
    const int fcm = (v->fbcr >> 1) & 1, fct = v->fbcr & 1;
    int changed = 0;
    /* A manual erase (FCM=1, FCT=0) clears the display buffer while the field after the
     * request is scanned out: that field still shows the old picture, so the erase is
     * applied here, at the end of it, before any change. */
    if (v->erase_armed) { erase_fb(s, v->draw_fb ^ 1); v->erase_armed = 0; }
    if (!fcm) { swap(s); erase_fb(s, v->draw_fb); changed = 1; }   /* 1-cycle mode: change + erase */
    else {
        if (v->erase_pending) { v->erase_armed = 1; v->erase_pending = 0; }
        if (v->fb_change_pending) { swap(s); changed = 1; v->fb_change_pending = 0; }
    }
    (void)fct;
    if (v->tvmr & 8) erase_fb(s, v->draw_fb);         /* VBE */
    v->draw_pending = changed && v->ptmr == 2;
}

void vdp1_vblank_out(saturn_t *s)
{
    vdp1_t *v = &s->vdp1;
    if (v->draw_pending) { v->draw_pending = 0; vdp1_draw(s); }
}

uint16_t vdp1_reg_read(saturn_t *s, uint32_t off)
{
    vdp1_t *v = &s->vdp1;
    switch (off & 0x1E) {
    case 0x10: return v->edsr;
    case 0x12: return v->lopr;
    case 0x14: return v->copr;
    case 0x16: return (uint16_t)(0x1000 | (v->ptmr & 2 ? 0x100 : 0) | (v->fbcr & 0x1F) << 3 | (v->tvmr & 0xF));
    default: return 0;
    }
}

void vdp1_reg_write(saturn_t *s, uint32_t off, uint16_t val)
{
    vdp1_t *v = &s->vdp1;
    switch (off & 0x1E) {
    case 0x00:
        if ((val & 8) && !(v->tvmr & 8) && s->vdp2.vblank) erase_fb(s, v->draw_fb);
        v->tvmr = val;
        break;
    case 0x02:
        v->fbcr = val;
        if ((val & 3) == 3) v->fb_change_pending = 1;
        else if ((val & 3) == 2) v->erase_pending = 1;
        break;
    case 0x04:
        v->ptmr = val & 3;
        if (v->ptmr == 1) vdp1_draw(s);
        break;
    case 0x06: v->ewdr = val; break;
    case 0x08: v->ewlr = val; break;
    case 0x0A: v->ewrr = val; break;
    case 0x0C: break;                                  /* ENDR: drawing is instantaneous */
    default: break;
    }
}
