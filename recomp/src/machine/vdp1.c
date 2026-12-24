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
#if !defined(_WIN32)
#include <pthread.h>
#endif

static inline uint16_t vr16(const vdp1_t *v, uint32_t a) { a &= 0x7FFFE; return (uint16_t)(v->vram[a] << 8 | v->vram[a + 1]); }


/* Extended 512-line backing buffers for FBCR.DIE=1 double-density interlace (progressive
 * 480-line rendering without changing sizeof(saturn_t) or breaking existing save states). */
static uint8_t g_vdp1_fb512[2][0x80000];
static uint8_t g_vdp1_fb_die[2];

void vdp1_clear_ext(void)
{
    memset(g_vdp1_fb512, 0, sizeof g_vdp1_fb512);
    memset(g_vdp1_fb_die, 0, sizeof g_vdp1_fb_die);
}

const uint8_t *vdp1_fb_ptr(const saturn_t *s, int which, int *is_die)
{
    which &= 1;
    if (is_die) *is_die = g_vdp1_fb_die[which];
    return g_vdp1_fb_die[which] ? g_vdp1_fb512[which] : s->vdp1.fb[which];
}

void vdp1_reset(saturn_t *s)
{
    vdp1_t *v = &s->vdp1;
    memset(v->vram, 0, sizeof v->vram);
    memset(v->fb, 0, sizeof v->fb);
    vdp1_clear_ext();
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
    const int die = (v->fbcr & 8) != 0;
    const int x0 = ((v->ewlr >> 9) & 0x3F) * 8, y0 = v->ewlr & 0x1FF;
    const int x1 = ((v->ewrr >> 9) & 0x7F) * 8, y1 = v->ewrr & 0x1FF;
    if (die) {
        const int ey0 = y0 * 2;
        int ey1 = (y1 + 1) * 2 - 1;
        if (ey1 >= V1_FB_H_MAX) ey1 = V1_FB_H_MAX - 1;
        g_vdp1_fb_die[which & 1] = 1;
        vlog_erase(s, which, x0, ey0, x1, ey1, v->ewdr);
        const v1_target_t t512 = { g_vdp1_fb512[which & 1], NULL, 1, V1_FB_H_MAX };
        v1_erase(&t512, x0, ey0, x1, ey1, v->ewdr);
        const v1_target_t t256 = { v->fb[which & 1], NULL, 1, V1_FB_H };
        v1_erase(&t256, x0, ey0, x1, ey1 < V1_FB_H ? ey1 : V1_FB_H - 1, v->ewdr);
    } else {
        g_vdp1_fb_die[which & 1] = 0;
        vlog_erase(s, which, x0, y0, x1, y1, v->ewdr);
        const v1_target_t t = { v->fb[which & 1], NULL, 1, V1_FB_H };
        v1_erase(&t, x0, y0, x1, y1, v->ewdr);
    }
}

/* Decoded command batch for direct 1x rasterization and multi-band parallel rendering. */
typedef struct {
    v1_cmd_t cmd;
    int16_t y0, y1;
} v1_bcmd_t;

static v1_bcmd_t *g_v1_cmds;
static int g_v1_cap;

static void cmd_y_bounds(const v1_cmd_t *c, int16_t *y0_out, int16_t *y1_out, int *work_out, int fb_h)
{
    int y0 = 0, y1 = fb_h - 1, w = 16;
    if (c->kind == V1K_RECT) {
        y0 = c->y[0]; y1 = c->y[0] + c->y[1] - 1;
        w = c->y[1] > 0 ? c->y[1] : 0;
    } else if (c->kind == V1K_QUAD) {
        y0 = y1 = c->y[0];
        for (int i = 1; i < 4; i++) {
            if (c->y[i] < y0) y0 = c->y[i];
            if (c->y[i] > y1) y1 = c->y[i];
        }
        int dl = abs(c->x[3] - c->x[0]), dly = abs(c->y[3] - c->y[0]);
        int dr = abs(c->x[2] - c->x[1]), dry = abs(c->y[2] - c->y[1]);
        if (dly > dl) dl = dly;
        if (dry > dr) dr = dry;
        w = (dl > dr ? dl : dr) + 1;
    } else {
        y0 = y1 = c->y[0];
        int segs = c->segs ? c->segs : 1;
        for (int i = 1; i <= segs && i < 4; i++) {
            if (c->y[i] < y0) y0 = c->y[i];
            if (c->y[i] > y1) y1 = c->y[i];
        }
        w = 8;
    }
    if (y0 < 0) y0 = 0;
    if (y1 > c->sys_clip_y) y1 = c->sys_clip_y;
    if (y1 >= fb_h) y1 = fb_h - 1;
    if ((c->cmd_mode & 0x600) == 0x400) {
        if (y0 < c->uclip_y0) y0 = c->uclip_y0;
        if (y1 > c->uclip_y1) y1 = c->uclip_y1;
    }
    *y0_out = (int16_t)y0;
    *y1_out = (int16_t)y1;
    *work_out = (y0 <= y1) ? w : 0;
}

static void render_strip(uint8_t *fb_be, const uint8_t *vram, const v1_bcmd_t *cmds, int ncmds, int by0, int by1)
{
    for (int i = 0; i < ncmds; i++) {
        if (cmds[i].y1 < by0 || cmds[i].y0 > by1) continue;
        v1_draw_cmd_1x(fb_be, vram, &cmds[i].cmd, by0, by1);
    }
}

#if !defined(_WIN32)
#ifdef __SWITCH__
#define VDP1_WORKERS 2
#else
#define VDP1_WORKERS 3
#endif
#define VDP1_STRIPS  16
typedef struct {
    uint8_t *fb;
    const uint8_t *vram;
    const v1_bcmd_t *cmds;
    int ncmds;
    int max_y;
    int next_strip;
    int remaining;
    uint64_t gen;
    int started;
    pthread_mutex_t mu;
    pthread_cond_t cv_go;
    pthread_cond_t cv_done;
    pthread_t th[VDP1_WORKERS];
} vdp1_pool_t;

static vdp1_pool_t g_vdp1_pool;

static void vdp1_run_strips(void)
{
    const int total_h = g_vdp1_pool.max_y + 1;
    for (;;) {
        int s = __atomic_fetch_add(&g_vdp1_pool.next_strip, 1, __ATOMIC_RELAXED);
        if (s >= VDP1_STRIPS) break;
        int by0 = (s * total_h) / VDP1_STRIPS;
        int by1 = ((s + 1) * total_h) / VDP1_STRIPS - 1;
        if (by0 <= by1)
            render_strip(g_vdp1_pool.fb, g_vdp1_pool.vram, g_vdp1_pool.cmds, g_vdp1_pool.ncmds, by0, by1);
    }
}

static void *vdp1_worker_fn(void *arg)
{
    (void)arg;
    uint64_t seen = 0;
    for (;;) {
        pthread_mutex_lock(&g_vdp1_pool.mu);
        while (g_vdp1_pool.gen == seen)
            pthread_cond_wait(&g_vdp1_pool.cv_go, &g_vdp1_pool.mu);
        seen = g_vdp1_pool.gen;
        pthread_mutex_unlock(&g_vdp1_pool.mu);

        vdp1_run_strips();

        pthread_mutex_lock(&g_vdp1_pool.mu);
        if (--g_vdp1_pool.remaining == 0)
            pthread_cond_signal(&g_vdp1_pool.cv_done);
        pthread_mutex_unlock(&g_vdp1_pool.mu);
    }
    return NULL;
}

static void vdp1_pool_init(void)
{
    if (g_vdp1_pool.started) return;
    pthread_mutex_init(&g_vdp1_pool.mu, NULL);
    pthread_cond_init(&g_vdp1_pool.cv_go, NULL);
    pthread_cond_init(&g_vdp1_pool.cv_done, NULL);
    for (int i = 0; i < VDP1_WORKERS; i++)
        pthread_create(&g_vdp1_pool.th[i], NULL, vdp1_worker_fn, NULL);
    g_vdp1_pool.started = 1;
}
#endif

void vdp1_draw(saturn_t *s)
{
    vdp1_t *v = &s->vdp1;
    const int die = (v->fbcr & 8) != 0;
    const int fb_h = die ? V1_FB_H_MAX : V1_FB_H;
    uint32_t addr = 0, ret = 0;
    int has_ret = 0, count = 0;
    int ncmds = 0, total_work = 0, max_y = 0, has_uclip_out = 0;
    v->edsr = (uint16_t)((v->edsr & 2) ? 1 : 0);
    if (die) {
        if (!g_vdp1_fb_die[v->draw_fb]) {
            memcpy(g_vdp1_fb512[v->draw_fb], v->fb[v->draw_fb], sizeof v->fb[0]);
            memset(g_vdp1_fb512[v->draw_fb] + sizeof v->fb[0], 0, sizeof v->fb[0]);
            g_vdp1_fb_die[v->draw_fb] = 1;
        }
    } else {
        g_vdp1_fb_die[v->draw_fb] = 0;
    }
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
            if (draw) {
                vlog_draw_cmd(s, &d);
                if (s->skip_video != 1) {
                    int16_t cy0, cy1;
                    int work;
                    cmd_y_bounds(&d, &cy0, &cy1, &work, fb_h);
                    if (work > 0) {
                        if (ncmds >= g_v1_cap) {
                            g_v1_cap = g_v1_cap ? g_v1_cap * 2 : 512;
                            g_v1_cmds = (v1_bcmd_t *)realloc(g_v1_cmds, (size_t)g_v1_cap * sizeof *g_v1_cmds);
                        }
                        g_v1_cmds[ncmds].cmd = d;
                        g_v1_cmds[ncmds].y0 = cy0;
                        g_v1_cmds[ncmds].y1 = cy1;
                        ncmds++;
                        total_work += work;
                        if (cy1 > max_y) max_y = cy1;
                        if ((d.cmd_mode & 0x600) == 0x600) has_uclip_out = 1;
                    }
                }
            }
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
    if (ncmds > 0 && s->skip_video != 1) {
        uint8_t *fb = die ? g_vdp1_fb512[v->draw_fb] : v->fb[v->draw_fb];
#if !defined(_WIN32)
        if (total_work >= 400 && !has_uclip_out && max_y >= VDP1_STRIPS) {
            vdp1_pool_init();
            g_vdp1_pool.fb = fb;
            g_vdp1_pool.vram = v->vram;
            g_vdp1_pool.cmds = g_v1_cmds;
            g_vdp1_pool.ncmds = ncmds;
            g_vdp1_pool.max_y = max_y;
            __atomic_store_n(&g_vdp1_pool.next_strip, 0, __ATOMIC_RELEASE);

            pthread_mutex_lock(&g_vdp1_pool.mu);
            g_vdp1_pool.remaining = VDP1_WORKERS;
            g_vdp1_pool.gen++;
            pthread_cond_broadcast(&g_vdp1_pool.cv_go);
            pthread_mutex_unlock(&g_vdp1_pool.mu);

            vdp1_run_strips();

            pthread_mutex_lock(&g_vdp1_pool.mu);
            while (g_vdp1_pool.remaining > 0)
                pthread_cond_wait(&g_vdp1_pool.cv_done, &g_vdp1_pool.mu);
            pthread_mutex_unlock(&g_vdp1_pool.mu);
        } else
#endif
        {
            (void)has_uclip_out;
            render_strip(fb, v->vram, g_v1_cmds, ncmds, 0, max_y);
        }
        if (die) memcpy(v->fb[v->draw_fb], g_vdp1_fb512[v->draw_fb], sizeof v->fb[0]);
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
        /* VBE erases the newly switched draw buffer on change; never wipe an in-progress buffer. */
        if (changed && (v->tvmr & 8)) erase_fb(s, v->draw_fb);
    }
    (void)fct;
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
