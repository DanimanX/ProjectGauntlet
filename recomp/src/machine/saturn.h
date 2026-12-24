/* FireHearth recomp: the Saturn machine the recompiled game runs on.
 *
 * Master SH-2 (native code + interpreter), SCU (interrupts, DMA, timers), SMPC, CD block (HLE
 * over the user's disc image), VDP1, VDP2, SCSP + 68000, BIOS services (HLE, no BIOS image).
 * Time advances one scanline at a time (263 lines per NTSC frame). */
#ifndef FH_SATURN_H
#define FH_SATURN_H

#include <stdint.h>
#include "sh2.h"
#include "disc.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct saturn saturn_t;

/* ------------------------------------------------------------------ SCU */
enum {
    SCU_VBI = 0, SCU_VBO, SCU_HBI, SCU_TIM0, SCU_TIM1, SCU_DSP, SCU_SOUND, SCU_SMPC, SCU_PAD,
    SCU_DMA2, SCU_DMA1, SCU_DMA0, SCU_DMAILL, SCU_SPRITE, SCU_ABUS = 16
};

typedef struct {
    uint32_t dr[3], dw[3], dc[3], dad[3], den[3], dmd[3];
    uint32_t ims, ist, aiack, asr0, asr1, aref, rsel;
    uint32_t t0c, t1s, t1md;
    uint32_t delivered;         /* IST bits already handed to the CPU */
    int timer0_count;           /* HBlank-IN count since VBlank-OUT */
    int dma_busy[3];
    struct {                    /* SCU DSP */
        uint32_t prog[256];
        uint32_t data[4][64];
        uint8_t pc, ct[4], top;
        uint16_t lop;
        uint32_t rx, ry, ra0, wa0;
        int64_t p, a;           /* 48-bit product and accumulator */
        int ex, end_flag, s_f, z_f, c_f, v_f;
        uint8_t pda;
    } dsp;
} scu_t;

/* ----------------------------------------------------------------- SMPC */
typedef struct {
    uint8_t ireg[7], oreg[32], comreg, sr, sf;
    uint8_t pdr[2], ddr[2], iosel, exle;
    int busy_lines;             /* command completes after this many lines */
    int intback_pending_periph; /* INTBACK: peripheral data still to send */
    int intback_phase;
    int resd;                   /* reset button disabled */
    uint16_t pad[2];            /* active-low standard pad words, set by the host */
    uint8_t pad_connected[2];   /* port 1 always; port 2 once the host sets it */
    uint8_t smem[4];
    int clock352;
} smpc_t;

/* ------------------------------------------------------------- CD block */
#define CDB_BUFFERS 200
#define CDB_PARTS 24
#define CDB_FILTERS 24

typedef struct {
    uint8_t data[2352];
    uint32_t fad;
    uint16_t size;              /* bytes of user data (2048 for mode 1) */
    uint8_t fn, cn, sm, ci;     /* subheader (zeros for mode 1) */
} cdb_sector_t;

typedef struct {
    int count;
    int16_t sec[CDB_BUFFERS];   /* indices into the sector pool, in order */
} cdb_part_t;

typedef struct {
    uint32_t fad, range;
    uint8_t mode, fn, cn, smmask, smval, cimask, cival;
    uint8_t true_conn, false_conn;
} cdb_filter_t;

typedef struct {
    uint16_t hirq, hirq_mask;
    uint16_t cr[4];             /* command registers as written by the CPU */
    uint16_t rr[4];             /* result registers the CPU reads */
    int cmd_pending;            /* CR4 written: command executes after a short delay */
    int cmd_delay;
    uint8_t status;             /* drive status (PAUSE, PLAY, ...) */
    uint32_t fad;               /* current pickup position */
    uint32_t play_start, play_end;
    int play_repeat, play_max_repeat;
    int play_type;              /* 0 = none, 1 = data/cdda play */
    uint8_t cd_conn;            /* CD device connection: filter number or 0xFF */
    uint8_t last_dest;
    cdb_sector_t pool[CDB_BUFFERS];
    uint8_t pool_used[CDB_BUFFERS];
    cdb_part_t part[CDB_PARTS];
    cdb_filter_t filter[CDB_FILTERS];
    int free_count;
    int sector_len_get, sector_len_put;   /* 2048/2336/2340/2352 */
    /* data transfer */
    int xfer_type;              /* 0 none, 1 sectors, 2 TOC, 3 file info, 4 subcode/other words */
    uint8_t xfer_buf[2352 * 4];
    uint32_t xfer_pos, xfer_len;    /* in bytes within the current sector / buffer */
    int xfer_part, xfer_sec_left, xfer_delete;
    int xfer_cur_sec;           /* pool index of the sector being transferred */
    uint32_t xfer_total_words;
    uint32_t actual_size;       /* calculated actual size (words) */
    /* file system */
    uint32_t dir_lba, dir_size;  /* current directory */
    int fs_first;               /* file id of the first entry of the read directory */
    int fs_count;
    struct { uint32_t lba, size; uint8_t flags, fn; char name[32]; } fs_entry[256];
    int fs_valid;
    char dir_path[64];          /* current ISO9660 directory path (empty = root) */
    char playing_file[64];      /* ISO9660 path of the file currently being played/streamed */
    uint32_t playing_start_fad; /* start FAD of playing_file */
    uint32_t overlay_lba;       /* matching LBA on audio_disc when active, or 0 */
    uint32_t overlay_sectors;   /* sector count of matching file on audio_disc */
    /* periodic status */
    int64_t next_sector_cycles;
    int periodic_lines;
    uint8_t auth;               /* 4 = Saturn disc authenticated */
    int speed;                  /* 1 or 2 (x150 sectors/s) */
    int fast;                   /* serve reads without seek delay */
    int seek_lines;
    uint32_t cdda_fad;          /* last CD-DA sector played */
    int16_t cdda_ring[8192 * 2];/* CD-DA stereo frames waiting for the SCSP mixer */
    uint32_t cdda_rd, cdda_wr;
    int result_unread;          /* last command's result registers not read yet */
} cdb_t;

/* ----------------------------------------------------------------- VDP1 */
typedef struct {
    uint8_t vram[0x80000];
    uint8_t fb[2][0x40000];
    int draw_fb;                /* framebuffer being drawn into; display = draw_fb ^ 1 */
    uint16_t tvmr, fbcr, ptmr, ewdr, ewlr, ewrr, endr;
    uint16_t edsr, lopr, copr, modr;
    int fb_change_pending;      /* manual change requested (FCM=1, FCT=1) */
    int erase_pending;          /* manual erase requested (FCM=1, FCT=0) */
    int erase_armed;            /* manual erase runs during the field being displayed */
    int draw_pending;           /* PTMR=1 written */
    /* drawing state */
    int16_t sys_clip_x, sys_clip_y, user_clip_x0, user_clip_y0, user_clip_x1, user_clip_y1;
    int16_t local_x, local_y;
    int64_t draw_cycles;        /* cost of the last command list (for the end interrupt) */
    int frame_drawn;
} vdp1_t;

/* ----------------------------------------------------------------- VDP2 */
typedef struct {
    uint8_t vram[0x80000];
    uint8_t cram[0x1000];
    uint16_t regs[0x90];        /* 0x25F80000..0x25F8011F as 16-bit registers */
    int line;                   /* current scanline */
    int vblank, hblank, odd;
    int disp_lines;             /* 224 / 240 / 256 */
    int disp_width;             /* 320 / 352 / 640 / 704 */
    uint16_t hcnt_latch, vcnt_latch;
    uint32_t *frame;            /* host picture 0xAARRGGBB, disp_width x disp_lines (lo-res) */
    int frame_w, frame_h;
    /* per-line copies of the registers some effects change mid-frame */
    uint16_t line_regs[256][0x90];
    uint8_t line_regs_valid[256];
    uint64_t vram_dirty;        /* 64 x 8 KB dirty chunks for async snapshot */
    int line_regs_used;         /* nonzero if VDP2 regs changed mid-frame */
    int cram_dirty;             /* nonzero if CRAM changed since last LUT build */
} vdp2_t;

/* ----------------------------------------------------------------- SCSP */
typedef struct {
    uint8_t ram[0x80000];
    uint16_t regs[0x800];       /* 0x25B00000..0x25B00FFF */
    int m68k_on;
    uint16_t scieb, scipd, mcieb, mcipd, scilv[3];
    int timer_count[3];
    int timer_sub[3];
    int64_t m68k_cycles;
    struct {
        int playing;
        uint32_t pos;           /* sample offset from SA, 16.16 fixed point */
        int dir;                /* -1 while a reverse / alternating loop runs backwards */
        int eg_state;           /* 0 attack, 1 decay 1, 2 decay 2, 3 release */
        int att;                /* envelope attenuation 0 (loudest) .. 0x3FF */
        uint32_t eg_frac;       /* envelope rate accumulator */
        uint32_t lfo_phase;
        int16_t out;            /* last output (for the sound stack) */
        uint8_t keyed;          /* latched KYONB state from last KYONEX (fits in struct tail pad) */
    } slot[32];
    int16_t stack[64];          /* sound stack: the last 64 slot outputs, read by FM modulation */
    uint32_t stack_pos;
    uint32_t noise;
    uint32_t sample_frac;       /* samples owed to the current line, in master-clock units */
    struct {                    /* effect DSP state (program and coefficients live in regs) */
        int32_t temp[128];      /* 24-bit work RAM, ring-addressed by the sample counter */
        int32_t mems[32];       /* 24-bit memory data registers */
        int32_t mixs[16];       /* 20-bit inputs summed from the slots (ISEL/IMXL) */
        int16_t efreg[16];      /* 16-bit outputs, sent through slot n's EFSDL/EFPAN */
        int32_t exts[2];        /* external input (CD-DA) */
        uint32_t dec;           /* sample counter, decremented every sample */
    } dsp;
    int16_t out[8192 * 2];      /* generated stereo samples for the host / --wav */
    uint32_t out_count;
} scsp_t;

/* ------------------------------------------------------------ backup RAM */
typedef struct {
    uint8_t ram[0x8000];        /* internal backup RAM, 32 KB */
    char path[1024];
    int dirty;
} bram_t;

/* --------------------------------------------------------------- machine */
struct saturn {
    sh2_t msh2;
    uint8_t *wram_lo;           /* 1 MB at 0x00200000 */
    uint8_t *wram_hi;           /* 1 MB at 0x06000000 */
    uint32_t wram_hi_gen[256];  /* per-4KB-page write generation for native block cache */
    uint8_t bios[0x80000];      /* synthesised BIOS area: vectors and HLE traps only */
    scu_t scu;
    smpc_t smpc;
    cdb_t cdb;
    vdp1_t vdp1;
    vdp2_t vdp2;
    scsp_t scsp;
    bram_t bram;
    disc_t *disc;

    int64_t cycles_per_line;
    int64_t frame_count;
    int line;
    uint32_t hle_uint[0x80];    /* SETUINT handlers by vector */
    uint32_t scu_mask_var;      /* mirrors 0x06000348 */
    int reset_requested;
    int real_bios;              /* booted through an original BIOS ROM, no HLE services */
    sh2_t ssh2;                 /* slave SH-2 (real BIOS mode only) */
    int slave_on;
    int quit;

    /* the boot program as loaded from the disc: the reference the native blocks are checked
     * against before they run (overlays may later replace parts of it) */
    uint8_t *boot_image;
    uint32_t boot_addr, boot_size;
    int verbose;
    int skip_video;             /* skip VDP2 software compose on catch-up frames */
    uint64_t unmapped_reads, unmapped_writes;
    struct video_log *vlog;     /* optional record of the frame's video work (video_log.h) */
    /* Host-side CD-DA replacement callback (returns 1 if 588 stereo frames were filled) */
    int (*cdda_read)(void *ctx, int track, uint32_t sector_off, int16_t *out);
    void *cdda_ctx;
    /* Optional secondary disc for live JP/EN voice & FMV audio overlay */
    disc_t *audio_disc;
    int audio_overlay_on;
};

/* Allocate and power on the machine with the given disc (must stay open). Returns NULL on error. */
saturn_t *saturn_create(disc_t *disc, const char *bram_path, char *err, int errlen);
/* Same, booting through an original BIOS ROM image (512 KB) instead of the HLE BIOS. The
 * backup RAM file then holds the raw 32 KB the BIOS formats and manages itself. */
saturn_t *saturn_create_ex(disc_t *disc, const char *bram_path, const char *bios_path, char *err, int errlen);
void saturn_destroy(saturn_t *s);
/* Run one video frame (263 lines). */
void saturn_run_frame(saturn_t *s);
/* Set pad state: active-low Saturn standard pad bits (see smpc.c). */
void saturn_set_pad(saturn_t *s, int port, uint16_t bits);

/* Host pointer for plain memory (RAM, VRAM, CRAM), or NULL for MMIO and read-only areas. */
uint8_t *sat_mem_ptr(saturn_t *s, uint32_t a, int write);

/* Bus (big-endian) used by the SH-2 and by DMA. */
uint8_t sat_rd8(saturn_t *s, uint32_t a);
uint16_t sat_rd16(saturn_t *s, uint32_t a);
uint32_t sat_rd32(saturn_t *s, uint32_t a);
void sat_wr8(saturn_t *s, uint32_t a, uint8_t v);
void sat_wr16(saturn_t *s, uint32_t a, uint16_t v);
void sat_wr32(saturn_t *s, uint32_t a, uint32_t v);

/* Modules */
void scu_reset(saturn_t *s);
void scu_raise(saturn_t *s, int bit);
uint32_t scu_read(saturn_t *s, uint32_t off);
void scu_write(saturn_t *s, uint32_t off, uint32_t v);
int scu_irq_ack(saturn_t *s, int level);
void scu_update_irl(saturn_t *s);
void scu_dma_trigger(saturn_t *s, int factor);  /* 0 VBI, 1 VBO, 2 HBI, 3 T0, 4 T1, 5 sound, 6 sprite */
void scu_hblank_in(saturn_t *s);
void scu_vblank_out(saturn_t *s);

void smpc_reset(saturn_t *s);
uint8_t smpc_read(saturn_t *s, uint32_t off);
void smpc_write(saturn_t *s, uint32_t off, uint8_t v);
void smpc_line(saturn_t *s);

void cdb_reset(saturn_t *s);
uint32_t cdb_read(saturn_t *s, uint32_t a, int size);
void cdb_write(saturn_t *s, uint32_t a, uint32_t v, int size);
void cdb_line(saturn_t *s);

void vdp1_reset(saturn_t *s);
uint16_t vdp1_reg_read(saturn_t *s, uint32_t off);
void vdp1_reg_write(saturn_t *s, uint32_t off, uint16_t v);
void vdp1_vblank_in(saturn_t *s);
void vdp1_vblank_out(saturn_t *s);
void vdp1_draw(saturn_t *s);
const uint8_t *vdp1_fb_ptr(const saturn_t *s, int which, int *is_die);
void vdp1_clear_ext(void);

void vdp2_reset(saturn_t *s);
uint16_t vdp2_reg_read(saturn_t *s, uint32_t off);
void vdp2_reg_write(saturn_t *s, uint32_t off, uint16_t v);
void vdp2_render_frame(saturn_t *s);    /* composes the picture into vdp2.frame */
void vdp2_sync(saturn_t *s);            /* waits for any async VDP2 render to finish */
void vdp2_latch_line(saturn_t *s, int line);

void scu_dsp_write(saturn_t *s, uint32_t off, uint32_t v);
uint32_t scu_dsp_read(saturn_t *s, uint32_t off);
void scsp_reset(saturn_t *s);
uint16_t scsp_reg_read(saturn_t *s, uint32_t off);
void scsp_reg_write(saturn_t *s, uint32_t off, uint16_t v, uint16_t mask);
void scsp_run_line(saturn_t *s);
void scsp_set_68k(saturn_t *s, int on);
/* Moves up to max generated stereo frames (interleaved int16) to dst; returns how many. */
int scsp_take_samples(saturn_t *s, int16_t *dst, int max);

/* Save states: the whole machine (CPUs, RAM, VRAM, chips, CD block, 68000) to a file. The
 * file only loads back into a machine made from the same disc and boot mode. Return 0 on
 * success; on error write a message to err. */
int saturn_save_state(saturn_t *s, const char *path, char *err, int errlen);
int saturn_load_state(saturn_t *s, const char *path, char *err, int errlen);

void bram_load(saturn_t *s);
void bram_save(saturn_t *s);
int bios_hle(saturn_t *s, sh2_t *cpu, int n);
void bios_install(saturn_t *s);

#ifdef __cplusplus
}
#endif
#endif
