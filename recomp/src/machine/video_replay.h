/* FireHearth recomp: replays a video log's VDP1 work on the CPU at scale N.
 *
 * At N = 1 the replayed framebuffers equal the machine's own (a check of the log); at N > 1
 * they are the reference the GPU renderer's VDP1 framebuffers are compared with. */
#ifndef FH_VIDEO_REPLAY_H
#define FH_VIDEO_REPLAY_H
#include "video_log.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int scale;
    uint16_t *fb[2];                /* (V1_FB_W*scale) x (V1_FB_H*scale) words, host order */
} v1_replay_t;

int v1_replay_init(v1_replay_t *r, int scale);
void v1_replay_free(v1_replay_t *r);
/* Applies one VDP1 event (VE_COMPOSE is ignored). */
void v1_replay_event(v1_replay_t *r, const video_log_t *l, const vlog_event_t *e);

#ifdef __cplusplus
}
#endif
#endif
