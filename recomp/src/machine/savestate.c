/* FireHearth recomp: save states. See saturn.h.
 *
 * The machine struct is plain data apart from a few host pointers; it is written whole and,
 * on load, those pointers (and the CPUs' host plumbing) are put back from the live machine.
 * Work RAM lives outside the struct and the 68000 inside Musashi, so both follow it. */
#include "saturn.h"
#include "disc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

unsigned int fh_m68k_state_size(void);
void fh_m68k_state_get(void *dst);
void fh_m68k_state_set(const void *src);

#define SS_MAGIC "FHSTATE\0"
#define SS_VERSION 1u

typedef struct {
    char magic[8];
    uint32_t version;
    uint32_t machine_size;      /* sizeof(saturn_t) of the build that wrote it */
    uint32_t m68k_size;
    uint32_t boot_crc;          /* the disc's boot program: same game */
    uint32_t real_bios;
    uint32_t reserved[3];
} ss_header_t;

static void set_err(char *err, int errlen, const char *msg)
{
    if (err && errlen > 0) snprintf(err, (size_t)errlen, "%s", msg);
}

static uint32_t boot_crc(const saturn_t *s)
{
    return s->boot_image ? disc_crc32(s->boot_image, s->boot_size) : 0;
}

int saturn_save_state(saturn_t *s, const char *path, char *err, int errlen)
{
    ss_header_t h;
    memset(&h, 0, sizeof h);
    memcpy(h.magic, SS_MAGIC, 8);
    h.version = SS_VERSION;
    h.machine_size = (uint32_t)sizeof *s;
    h.m68k_size = fh_m68k_state_size();
    h.boot_crc = boot_crc(s);
    h.real_bios = (uint32_t)s->real_bios;

    void *m68k = malloc(h.m68k_size);
    if (!m68k) { set_err(err, errlen, "out of memory"); return -1; }
    fh_m68k_state_get(m68k);

    char tmp[1100];
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    if (!f) { free(m68k); set_err(err, errlen, "cannot create the state file"); return -1; }
    int ok = fwrite(&h, sizeof h, 1, f) == 1
          && fwrite(s, sizeof *s, 1, f) == 1
          && fwrite(s->wram_lo, 0x100000, 1, f) == 1
          && fwrite(s->wram_hi, 0x100000, 1, f) == 1
          && fwrite(m68k, h.m68k_size, 1, f) == 1;
    free(m68k);
    if (fclose(f) != 0) ok = 0;
    if (!ok || rename(tmp, path) != 0) { remove(tmp); set_err(err, errlen, "cannot write the state file"); return -1; }
    return 0;
}

/* Host plumbing of a CPU that must survive a load. */
static void keep_cpu_host(sh2_t *dst, const sh2_t *live)
{
    dst->name = live->name;
    dst->bus = live->bus;
    dst->native_hook = live->native_hook;
    dst->entry_map = live->entry_map;
    dst->entry_base = live->entry_base;
    dst->entry_len = live->entry_len;
    dst->interp_insns = live->interp_insns;
    dst->interp_probe = live->interp_probe;
    dst->interp_probe_ctx = live->interp_probe_ctx;
    dst->trace = live->trace;
    dst->wram_hi = live->wram_hi;
    dst->wram_lo = live->wram_lo;
    dst->wram_hi_gen = live->wram_hi_gen;
    dst->native_run = live->native_run;
}

int saturn_load_state(saturn_t *s, const char *path, char *err, int errlen)
{
    FILE *f = fopen(path, "rb");
    if (!f) { set_err(err, errlen, "no state in this slot"); return -1; }
    ss_header_t h;
    if (fread(&h, sizeof h, 1, f) != 1 || memcmp(h.magic, SS_MAGIC, 8) != 0) {
        fclose(f); set_err(err, errlen, "not a FireHearth state"); return -1;
    }
    if (h.version != SS_VERSION || h.machine_size != sizeof *s || h.m68k_size != fh_m68k_state_size()) {
        fclose(f); set_err(err, errlen, "state from another build"); return -1;
    }
    if (h.boot_crc != boot_crc(s)) { fclose(f); set_err(err, errlen, "state from another disc"); return -1; }
    if (h.real_bios != (uint32_t)s->real_bios) {
        fclose(f); set_err(err, errlen, s->real_bios ? "state saved in HLE mode" : "state saved under the BIOS"); return -1;
    }

    saturn_t *n = (saturn_t *)malloc(sizeof *n);
    uint8_t *lo = (uint8_t *)malloc(0x100000), *hi = (uint8_t *)malloc(0x100000);
    void *m68k = malloc(h.m68k_size);
    int ok = n && lo && hi && m68k
          && fread(n, sizeof *n, 1, f) == 1
          && fread(lo, 0x100000, 1, f) == 1
          && fread(hi, 0x100000, 1, f) == 1
          && fread(m68k, h.m68k_size, 1, f) == 1;
    fclose(f);
    if (!ok) {
        free(n); free(lo); free(hi); free(m68k);
        set_err(err, errlen, "state file is truncated");
        return -1;
    }

    /* host side of the live machine */
    n->wram_lo = s->wram_lo;
    n->wram_hi = s->wram_hi;
    n->disc = s->disc;
    n->boot_image = s->boot_image;
    n->boot_addr = s->boot_addr;
    n->boot_size = s->boot_size;
    n->vlog = s->vlog;
    n->cdda_read = s->cdda_read;
    n->cdda_ctx = s->cdda_ctx;
    n->audio_disc = s->audio_disc;
    n->audio_overlay_on = s->audio_overlay_on;
    n->vdp2.frame = s->vdp2.frame;
    memcpy(n->bram.path, s->bram.path, sizeof n->bram.path);
    n->verbose = s->verbose;
    n->quit = s->quit;
    n->unmapped_reads = s->unmapped_reads;
    n->unmapped_writes = s->unmapped_writes;
    keep_cpu_host(&n->msh2, &s->msh2);
    keep_cpu_host(&n->ssh2, &s->ssh2);

    memcpy(s, n, sizeof *s);
    memcpy(s->wram_lo, lo, 0x100000);
    memcpy(s->wram_hi, hi, 0x100000);
    for (int i = 0; i < 256; i++) s->wram_hi_gen[i]++;
    s->vdp2.vram_dirty = ~0ULL;
    s->vdp2.cram_dirty = 1;
    vdp1_clear_ext();
    fh_m68k_state_set(m68k);
    free(n); free(lo); free(hi); free(m68k);
    /* the backup RAM is the one on disk now: the loaded copy is the one to keep */
    s->bram.dirty = 1;
    return 0;
}
