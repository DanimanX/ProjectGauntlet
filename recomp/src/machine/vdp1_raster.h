/* FireHearth recomp: VDP1 rasterisation as "jobs", shared by every renderer.
 *
 * vdp1_draw() decodes the command table into v1_cmd_t (Saturn coordinates, local offset
 * applied, clipping as it was when the command ran). A command becomes jobs at a chosen
 * scale N: a distorted sprite or polygon is the hardware's run of lines between its left
 * (A-D) and right (B-C) edges, a normal or scaled sprite is one horizontal line per row, a
 * line command is one line (N parallel lines at N, so it keeps its 1x thickness).
 *
 * A job is drawn the way the VDP1 draws a line: Bresenham steps from (x0,y0) to (x1,y1),
 * n = max(|dx|,|dy|), with an extra pixel on every diagonal step so that neighbouring
 * lines leave no holes; pixel i takes texel u = i * unum / (n + uplus) of texture row t,
 * and Gouraud colour lerp(g0, g1, i, n). Two end codes stop the line.
 *
 * Distorted sprites and polygons (uplus flag V1J_DDA) walk differently: n + 1 lines,
 * line i joining point i * (e + 1) / (n + 1) of each edge (e its length), line and edge
 * points at start + trunc(d * k / length), the corner pixel of a diagonal step sits at
 * (new x, old y) when dx and dy have the same sign and (old x, new y) otherwise, texture row
 * i * h / (n + 1) and u = q * w / P for the q-th of the line's P drawn pixels. Fitted to
 * Yabause on the BIOS's shard animation (see docs/PLAN.md).
 *
 * The machine draws jobs at N = 1 into its framebuffer (the reference); the GPU renderer
 * draws the same jobs at N in a compute shader (shaders/vdp1_raster.comp) that must give
 * the same pixels: v1_raster_job() is the definition. */
#ifndef FH_VDP1_RASTER_H
#define FH_VDP1_RASTER_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#define V1_FB_W 512                 /* framebuffer words per line at 1x */
#define V1_FB_H 256
#define V1_FB_H_MAX 512             /* double-density interlace (FBCR.DIE) progressive height */

enum { V1K_RECT = 0, V1K_QUAD = 1, V1K_LINE = 2 };
enum { V1J_DDA = 2 };              /* v1_job_t.uplus flag: distorted-sprite / polygon line walk */

typedef struct {
    uint8_t kind;                   /* V1K_* */
    uint8_t textured;
    uint8_t color_mode;             /* CMDPMOD bits 5-3 */
    uint8_t ccalc;                  /* CMDPMOD bits 2-0 */
    uint8_t gouraud, hflip, vflip;
    uint8_t segs;                   /* LINE: 1 = line A-B, 4 = polyline A-B-C-D-A */
    uint16_t cmd_mode, colr;        /* CMDPMOD, CMDCOLR */
    uint32_t srca, lut;             /* texture and colour-table byte addresses in VDP1 VRAM */
    uint16_t w, h;                  /* texture size */
    uint16_t grd[4];                /* Gouraud colours A, B, C, D (RGB555) */
    int16_t x[4], y[4];             /* QUAD/LINE: vertices; RECT: x0, y0 in [0], width, height in [1] */
    int16_t sys_clip_x, sys_clip_y; /* inclusive, 1x */
    int16_t uclip_x0, uclip_y0, uclip_x1, uclip_y1;
} v1_cmd_t;

typedef struct {
    int32_t x0, y0, x1, y1;         /* at the job's scale */
    uint16_t cmd;                   /* index into the command list */
    uint16_t t;                     /* texture row */
    int16_t unum;                   /* u = i * unum / (n + uplus); V1J_DDA: q * unum / P */
    uint16_t uplus;
    uint16_t g0, g1;                /* Gouraud colours at both ends */
    int32_t tfx;                    /* texture row in 1/256 texel, centre convention (filtered sampling) */
} v1_job_t;

/* Destination: 16-bit words, either big-endian bytes (the machine's framebuffer, as the
 * CPU sees it) or host-order words (the scaled software framebuffer). */
typedef struct {
    uint8_t *be;
    uint16_t *ne;
    int scale;                      /* N: the buffer is (V1_FB_W*N) x (fb_h*N) words */
    int fb_h;                       /* 0 => V1_FB_H (256); V1_FB_H_MAX (512) for FBCR.DIE */
} v1_target_t;

/* Appends the jobs of one command at scale N (1..8). Returns the number added, or -1 if
 * *cap jobs would not fit (grow and call again). Commands whose geometry is garbage (more
 * than 2048 lines or steps at 1x) give no jobs, as the reference renderer draws nothing. */
int v1_cmd_jobs(const v1_cmd_t *c, uint16_t cmd_index, int scale, v1_job_t *out, int cap);

/* Draws one job: vram is the VDP1 VRAM (512 KB) the command saw. */
void v1_raster_job(const v1_target_t *dst, const uint8_t *vram, const v1_cmd_t *c, const v1_job_t *j);

/* Fast 1x command rasterizer into big-endian VDP1 framebuffer, clipped to [band_y0, band_y1]
 * (inclusive). Bit-identical to v1_cmd_jobs(..., scale=1) + v1_raster_job(). */
void v1_draw_cmd_1x(uint8_t *fb_be, const uint8_t *vram, const v1_cmd_t *c, int band_y0, int band_y1);

/* Fills an erase rectangle given in 1x framebuffer units (x1 exclusive, y1 inclusive). */
void v1_erase(const v1_target_t *dst, int x0, int y0, int x1, int y1, uint16_t value);

/* Index of the first pixel of the job that is not drawn because two end codes were met
 * (n + 1 when the whole line is drawn). The GPU computes this in a pre-pass. */
int v1_job_stop(const uint8_t *vram, const v1_cmd_t *c, const v1_job_t *j);

#ifdef __cplusplus
}
#endif
#endif
