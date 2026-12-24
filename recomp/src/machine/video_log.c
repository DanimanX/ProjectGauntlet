/* FireHearth recomp: video log (see video_log.h). */
#include "video_log.h"
#include "saturn.h"

#include <stdlib.h>
#include <string.h>

#define GROW(ptr, n, cap, need)                                                        \
    do {                                                                               \
        if ((need) > (cap)) {                                                          \
            size_t nc_ = (size_t)(cap) ? (size_t)(cap) * 2 : 16;                       \
            while (nc_ < (size_t)(need)) nc_ *= 2;                                     \
            void *np_ = realloc((ptr), nc_ * sizeof *(ptr));                           \
            if (!np_) abort();                                                         \
            (ptr) = np_;                                                               \
            (cap) = nc_;                                                               \
        }                                                                              \
    } while (0)

video_log_t *vlog_create(void)
{
    return (video_log_t *)calloc(1, sizeof(video_log_t));
}

void vlog_destroy(video_log_t *l)
{
    if (!l) return;
    free(l->ev); free(l->cmd); free(l->px); free(l->vram); free(l->v2);
    free(l);
}

void vlog_clear(video_log_t *l)
{
    l->nev = 0; l->ncmd = 0; l->npx = 0; l->nvram = 0; l->nv2 = 0;
}

void vlog_attach(saturn_t *s, video_log_t *l)
{
    s->vlog = l;
    if (l) { vlog_clear(l); memset(l->shadow, 0, sizeof l->shadow); }
}

void vlog_resync_all(saturn_t *s)
{
    video_log_t *l = s->vlog;
    if (!l) return;
    for (int b = 0; b < 2; b++)
        for (int i = 0; i < 0x40000; i++) l->shadow[b][i] = (uint8_t)~s->vdp1.fb[b][i];
}

static vlog_event_t *add_event(video_log_t *l, int type)
{
    GROW(l->ev, l->nev + 1, l->cap_ev, l->nev + 1);
    vlog_event_t *e = &l->ev[l->nev++];
    memset(e, 0, sizeof *e);
    e->type = type;
    return e;
}

/* Records the words the CPU (or DMA) changed in either framebuffer since the VDP1 last
 * touched it. */
static void sync_cpu(saturn_t *s, video_log_t *l)
{
    for (int b = 0; b < 2; b++) {
        const uint8_t *fb = s->vdp1.fb[b];
        uint8_t *sh = l->shadow[b];
        if (!memcmp(fb, sh, sizeof l->shadow[b])) continue;
        const uint32_t first = l->npx;
        for (uint32_t i = 0; i < 0x20000; i++) {
            if (fb[i * 2] == sh[i * 2] && fb[i * 2 + 1] == sh[i * 2 + 1]) continue;
            GROW(l->px, l->npx + 2, l->cap_px, l->npx + 2);
            l->px[l->npx++] = i;
            l->px[l->npx++] = (uint32_t)(fb[i * 2] << 8 | fb[i * 2 + 1]);
        }
        memcpy(sh, fb, sizeof l->shadow[b]);
        vlog_event_t *e = add_event(l, VE_CPUFB);
        e->fb = b;
        e->first = first;
        e->count = (l->npx - first) / 2;
    }
}

void vlog_sync(saturn_t *s)
{
    if (s->vlog) sync_cpu(s, s->vlog);
}

void vlog_erase(saturn_t *s, int fb, int x0, int y0, int x1, int y1, uint16_t value)
{
    video_log_t *l = s->vlog;
    if (!l) return;
    sync_cpu(s, l);
    vlog_event_t *e = add_event(l, VE_ERASE);
    e->fb = fb; e->x0 = x0; e->y0 = y0; e->x1 = x1; e->y1 = y1; e->value = value;
    e->die = (s->vdp1.fbcr & 8) != 0;
    const v1_target_t t = { l->shadow[fb], NULL, 1, V1_FB_H };
    v1_erase(&t, x0, y0, x1, y1 < V1_FB_H ? y1 : V1_FB_H - 1, value);
}

void vlog_draw_begin(saturn_t *s, int fb)
{
    video_log_t *l = s->vlog;
    if (!l) return;
    (void)fb;
    sync_cpu(s, l);
    GROW(l->vram, l->nvram + 1, l->cap_vram, l->nvram + 1);
    memcpy(l->vram[l->nvram++], s->vdp1.vram, sizeof s->vdp1.vram);
    vlog_event_t *e = add_event(l, VE_DRAW);
    e->fb = fb;
    e->first = l->ncmd;
    e->snap = l->nvram - 1;
    e->die = (s->vdp1.fbcr & 8) != 0;
}

void vlog_draw_cmd(saturn_t *s, const v1_cmd_t *c)
{
    video_log_t *l = s->vlog;
    if (!l) return;
    GROW(l->cmd, l->ncmd + 1, l->cap_cmd, l->ncmd + 1);
    l->cmd[l->ncmd++] = *c;
}

void vlog_draw_end(saturn_t *s, int fb)
{
    video_log_t *l = s->vlog;
    if (!l || !l->nev) return;
    vlog_event_t *e = &l->ev[l->nev - 1];
    if (e->type == VE_DRAW) e->count = l->ncmd - e->first;
    memcpy(l->shadow[fb], s->vdp1.fb[fb], sizeof l->shadow[fb]);
}

void vlog_compose(saturn_t *s)
{
    video_log_t *l = s->vlog;
    if (!l) return;
    sync_cpu(s, l);
    const vdp2_t *v = &s->vdp2;
    GROW(l->v2, l->nv2 + 1, l->cap_v2, l->nv2 + 1);
    vlog_v2_t *p = &l->v2[l->nv2++];
    memcpy(p->vram, v->vram, sizeof p->vram);
    memcpy(p->cram, v->cram, sizeof p->cram);
    const int dd_interlace = ((v->regs[0] >> 6) & 3) == 3;
    int spr_die = 0;
    vdp1_fb_ptr(s, s->vdp1.draw_fb ^ 1, &spr_die);
    p->width = v->disp_width;
    p->height = dd_interlace ? (v->disp_lines * 2) : v->disp_lines;
    p->disp_width = v->disp_width;
    p->dd_interlace = dd_interlace;
    p->vdp1_die = spr_die;
    p->reg_lines = v->disp_lines < 256 ? v->disp_lines : 256;
    for (int y = 0; y < p->reg_lines; y++)
        memcpy(p->regs[y], v->line_regs_valid[y] ? v->line_regs[y] : v->regs, sizeof p->regs[y]);
    p->display_fb = s->vdp1.draw_fb ^ 1;
    p->eight = (s->vdp1.tvmr & 1) != 0;
    p->frame = v->frame;
    vlog_event_t *e = add_event(l, VE_COMPOSE);
    e->snap = l->nv2 - 1;
}
