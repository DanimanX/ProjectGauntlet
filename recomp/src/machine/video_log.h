/* FireHearth recomp: what the VDP1 and VDP2 did during a frame, for renderers that redraw
 * it at another scale (the GPU renderer, tools).
 *
 * The machine always renders at 1x itself (that picture and framebuffer are what the game
 * sees and what tests compare). With a log attached (saturn_t.vlog) it also records, in
 * order: every VDP1 erase and command-list draw (the decoded commands and the VRAM they
 * read), every change the CPU made to a VDP1 framebuffer behind the VDP1's back, and at
 * each picture the VDP2 state it was composed from. Events name framebuffers by index, so
 * buffer swaps need no event. The host replays and then clears the log once per frame. */
#ifndef FH_VIDEO_LOG_H
#define FH_VIDEO_LOG_H
#include <stdint.h>
#include "vdp1_raster.h"
#ifdef __cplusplus
extern "C" {
#endif

enum { VE_ERASE, VE_DRAW, VE_CPUFB, VE_COMPOSE };

typedef struct {
    int type;
    int fb;                         /* VDP1 framebuffer index (VE_ERASE, VE_DRAW, VE_CPUFB) */
    int x0, y0, x1, y1;             /* VE_ERASE: 1x rectangle, x1 exclusive, y1 inclusive */
    uint16_t value;
    uint32_t first, count;          /* VE_DRAW: commands; VE_CPUFB: px[first..] holds count pairs */
    int snap;                       /* VE_DRAW: VDP1 VRAM snapshot; VE_COMPOSE: VDP2 snapshot */
    int die;                        /* VE_ERASE / VE_DRAW: FBCR.DIE 512-line progressive mode */
} vlog_event_t;

typedef struct {
    uint8_t vram[0x80000];
    uint8_t cram[0x1000];
    uint16_t regs[256][0x90];       /* registers each line was drawn with */
    int width, height;              /* picture size (actual VDP2 output pixels: 320/352/640/704 x 224/240/448/480) */
    int disp_width;                 /* TVMD width (window coordinates are hi-res above 352) */
    int dd_interlace;               /* double-density interlace (TVMD bits 7:6 == 3) */
    int vdp1_die;                   /* display VDP1 framebuffer was drawn with FBCR.DIE (512 lines) */
    int reg_lines;                  /* number of valid rows in regs[] (<= 256) */
    int display_fb;                 /* VDP1 framebuffer shown */
    int eight;                      /* VDP1 8-bit framebuffer mode (TVMR bit 0) */
    const uint32_t *frame;          /* the 1x picture of this compose (valid until the next) */
} vlog_v2_t;

typedef struct video_log {
    vlog_event_t *ev;
    int nev, cap_ev;
    v1_cmd_t *cmd;
    uint32_t ncmd, cap_cmd;
    uint32_t *px;                   /* VE_CPUFB entries: pairs of word index (0..0x1FFFF), value */
    uint32_t npx, cap_px;
    uint8_t (*vram)[0x80000];       /* VDP1 VRAM snapshots */
    int nvram, cap_vram;
    vlog_v2_t *v2;
    int nv2, cap_v2;
    uint8_t shadow[2][0x40000];     /* the framebuffers as the VDP1 itself left them */
} video_log_t;

struct saturn;

video_log_t *vlog_create(void);
void vlog_destroy(video_log_t *l);
/* Forgets the events (keeps capacity); call after replaying a frame. */
void vlog_clear(video_log_t *l);
/* Attaches a log to the machine (NULL detaches). The current framebuffers become the
 * starting point: the first frame's log begins with a VE_CPUFB for each buffer. */
void vlog_attach(struct saturn *s, video_log_t *l);

/* Records CPU changes to the framebuffers up to now (the host calls it after each frame
 * so that the replay ends where the machine is). */
void vlog_sync(struct saturn *s);
/* After the machine's framebuffers were replaced (save state): the next sync sends every
 * word of both, whatever the replaying renderer holds now. */
void vlog_resync_all(struct saturn *s);

/* Machine hooks (no-ops without a log). */
void vlog_erase(struct saturn *s, int fb, int x0, int y0, int x1, int y1, uint16_t value);
void vlog_draw_begin(struct saturn *s, int fb);
void vlog_draw_cmd(struct saturn *s, const v1_cmd_t *c);
void vlog_draw_end(struct saturn *s, int fb);
void vlog_compose(struct saturn *s);

#ifdef __cplusplus
}
#endif
#endif
