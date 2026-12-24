/* FireHearth recomp: CPU replay of the VDP1 part of a video log (see video_replay.h). */
#include "video_replay.h"

#include <stdlib.h>

int v1_replay_init(v1_replay_t *r, int scale)
{
    const size_t n = (size_t)V1_FB_W * scale * V1_FB_H_MAX * scale;
    r->scale = scale;
    r->fb[0] = (uint16_t *)calloc(n, 2);
    r->fb[1] = (uint16_t *)calloc(n, 2);
    return r->fb[0] && r->fb[1] ? 0 : -1;
}

void v1_replay_free(v1_replay_t *r)
{
    free(r->fb[0]);
    free(r->fb[1]);
    r->fb[0] = r->fb[1] = NULL;
}

void v1_replay_event(v1_replay_t *r, const video_log_t *l, const vlog_event_t *e)
{
    const int n = r->scale, pitch = V1_FB_W * n;
    const v1_target_t t = { NULL, r->fb[e->fb & 1], n, e->die ? V1_FB_H_MAX : V1_FB_H };
    switch (e->type) {
    case VE_ERASE:
        v1_erase(&t, e->x0, e->y0, e->x1, e->y1, e->value);
        break;
    case VE_CPUFB:
        for (uint32_t k = 0; k < e->count; k++) {
            const uint32_t i = l->px[e->first + 2 * k], p = l->px[e->first + 2 * k + 1];
            const int x = (int)(i % V1_FB_W) * n, y = (int)(i / V1_FB_W) * n;
            for (int dy = 0; dy < n; dy++)
                for (int dx = 0; dx < n; dx++) t.ne[(size_t)(y + dy) * pitch + x + dx] = (uint16_t)p;
        }
        break;
    case VE_DRAW: {
        static v1_job_t *jobs;
        static int cap;
        const uint8_t *vram = l->vram[e->snap];
        for (uint32_t c = 0; c < e->count; c++) {
            const v1_cmd_t *cmd = &l->cmd[e->first + c];
            int k;
            while ((k = v1_cmd_jobs(cmd, (uint16_t)c, n, jobs, cap)) < 0) {
                cap = cap ? cap * 2 : 4096;
                jobs = (v1_job_t *)realloc(jobs, (size_t)cap * sizeof *jobs);
            }
            for (int i = 0; i < k; i++) v1_raster_job(&t, vram, cmd, &jobs[i]);
        }
        break;
    }
    default: break;
    }
}
