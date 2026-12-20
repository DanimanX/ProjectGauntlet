/* fhrun: run the Saturn machine headless (debugging and CI).
 *   fhrun disc.cue [--frames N] [--snap-every K] [--snap F] [--dump-video F] [--out DIR] [--press FROM-TO:BTN]
 *                  [--trace-from F] [--verbose N] [--dump-hwram F]
 *                  [--native | --verify] [--profile FILE] [--interp-map FILE] [--bios saturn_bios.bin] [--wav out.wav]
 * --native runs the recompiled blocks; --verify also checks each one against the interpreter.
 * --profile writes the block entries of the boot program seen while interpreting, and
 * "FILE ADDRESS" for entries inside a loaded overlay (seeds for tools/sh2recomp.py).
 * --interp-map FILE writes every address the interpreter ran on either SH-2 with its count
 * ("m|s address count" lines): what the native code does not cover yet.
 * --inputs FILE reads presses from a file (one FROM-TO:BUTTON per line), shifted by a preceding
 * --input-offset N (the original-BIOS boot reaches the game about 700 frames later).
 * --poke-file F: after --load-state, write bytes listed as "hexaddr hexbyte" lines (RAM search).
 * --save-state-at N FILE writes a save state after frame N; --load-state FILE starts from one
 * (frame numbers then continue from the state's frame).
 * Buttons: up down left right start a b c x y z l r (frames are 0-based). */
#include "saturn.h"
#include "disc.h"
#include "m68k.h"
#include "native.h"
#include "video_log.h"
#include "video_replay.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Video state dump (--dump-video F): "FHVD" 1, then VDP1 VRAM, both framebuffers, the
 * draw-buffer index and TVMR/FBCR/PTMR/EWDR/EWLR/EWRR, then VDP2 VRAM, CRAM, registers
 * and the per-line register copies (16-bit values in host order). */
static void video_dump(const saturn_t *s, FILE *fp)
{
    const vdp1_t *v1 = &s->vdp1;
    const vdp2_t *v2 = &s->vdp2;
    uint32_t hdr[2] = { 0x44564846u, 1 }, dfb = (uint32_t)v1->draw_fb;
    uint16_t r1[6] = { v1->tvmr, v1->fbcr, v1->ptmr, v1->ewdr, v1->ewlr, v1->ewrr };
    fwrite(hdr, 4, 2, fp);
    fwrite(v1->vram, 1, sizeof v1->vram, fp);
    fwrite(v1->fb, 1, sizeof v1->fb, fp);
    fwrite(&dfb, 4, 1, fp);
    fwrite(r1, 2, 6, fp);
    fwrite(v2->vram, 1, sizeof v2->vram, fp);
    fwrite(v2->cram, 1, sizeof v2->cram, fp);
    fwrite(v2->regs, 1, sizeof v2->regs, fp);
    fwrite(v2->line_regs, 1, sizeof v2->line_regs, fp);
}

static void write_ppm(const char *path, const uint32_t *px, int w, int h)
{
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int i = 0; i < w * h; i++) {
        uint8_t rgb[3] = { (uint8_t)(px[i] >> 16), (uint8_t)(px[i] >> 8), (uint8_t)px[i] };
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

static uint16_t btn_bit(const char *n)
{
    /* standard pad word: byte1 R L D U St A C B, byte2 R X Y Z L 1 1 1 */
    static const struct { const char *n; uint16_t bit; } t[] = {
        {"right", 0x8000}, {"left", 0x4000}, {"down", 0x2000}, {"up", 0x1000}, {"start", 0x0800},
        {"a", 0x0400}, {"c", 0x0200}, {"b", 0x0100}, {"r", 0x0080}, {"x", 0x0040}, {"y", 0x0020},
        {"z", 0x0010}, {"l", 0x0008}};
    for (size_t i = 0; i < sizeof t / sizeof t[0]; i++) if (!strcmp(n, t[i].n)) return t[i].bit;
    return 0;
}

/* --interp-map: open-addressing table of interpreted PCs, one per CPU */
typedef struct { uint32_t *pc; uint64_t *n; uint32_t cap, used; } pcmap_t;
static void pcmap_add(void *ctx, uint32_t pc)
{
    pcmap_t *m = (pcmap_t *)ctx;
    uint32_t h = (pc * 2654435761u) & (m->cap - 1);
    while (m->pc[h] != pc + 1 && m->pc[h]) h = (h + 1) & (m->cap - 1);
    if (!m->pc[h]) {
        if (m->used * 2 >= m->cap) return;              /* full: drop (reported as such) */
        m->pc[h] = pc + 1;
        m->used++;
    }
    m->n[h]++;
}
static void pcmap_init(pcmap_t *m) { m->cap = 1u << 22; m->used = 0; m->pc = calloc(m->cap, 4); m->n = calloc(m->cap, 8); }
static void pcmap_write(FILE *f, const pcmap_t *m, char tag)
{
    for (uint32_t i = 0; i < m->cap; i++)
        if (m->pc[i]) fprintf(f, "%c %08x %llu\n", tag, m->pc[i] - 1, (unsigned long long)m->n[i]);
}

/* --profile inside overlays: entries (arrivals other than by falling through) by file */
typedef struct { saturn_t *s; uint32_t prev; FILE *out; } ovprof_t;
static uint32_t ovp_seen[1 << 16];
static FILE *ovp_file;
static void ovprof_probe(void *ctx, uint32_t pc)
{
    ovprof_t *p = (ovprof_t *)ctx;
    const uint32_t prev = p->prev;
    p->prev = pc;
    if (pc == prev + 2 || !p->out) return;
    const char *f = native_overlay_file(p->s, pc);
    if (!f) return;
    uint32_t h = (pc * 2654435761u ^ (uint32_t)(uintptr_t)f) & 0xFFFF;   /* skip repeats cheaply */
    if (ovp_seen[h] == pc) return;
    ovp_seen[h] = pc;
    fprintf(p->out, "%s %08x\n", f, pc);
}

static void put_le(FILE *f, uint32_t v, int n) { for (int i = 0; i < n; i++) fputc((int)(v >> (8 * i)) & 0xFF, f); }

/* 16-bit stereo 44.1 kHz WAV (the SCSP output) */
static void write_wav(const char *path, const int16_t *pcm, size_t frames)
{
    FILE *f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "cannot write %s\n", path); return; }
    uint32_t bytes = (uint32_t)(frames * 4);
    fwrite("RIFF", 1, 4, f); put_le(f, 36 + bytes, 4); fwrite("WAVEfmt ", 1, 8, f);
    put_le(f, 16, 4); put_le(f, 1, 2); put_le(f, 2, 2); put_le(f, 44100, 4); put_le(f, 44100 * 4, 4);
    put_le(f, 4, 2); put_le(f, 16, 2); fwrite("data", 1, 4, f); put_le(f, bytes, 4);
    for (size_t i = 0; i < frames * 2; i++) put_le(f, (uint16_t)pcm[i], 2);
    fclose(f);
}

int main(int argc, char **argv)
{
    const char *disc_path = NULL, *out = ".";
    int save_at = -1;
    const char *save_path = NULL, *load_path = NULL, *poke_path = NULL;
    int frames = 600, snap_every = 0, trace_from = -1, verbose = 0, native = NATIVE_OFF;
    const char *interp_map = NULL;
    const char *profile = NULL, *bios = NULL, *wav = NULL;
    int slots_at = -1;
    int16_t *pcm = NULL;
    size_t pcm_frames = 0, pcm_cap = 0;
    int snaps[64], nsnaps = 0, dumps[64], ndumps = 0, vdumps[64], nvdumps = 0, replay_scale = 0;
    struct { int from, to; uint16_t bit; } press[1024];
    int input_offset = 0;
    int npress = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--frames") && i + 1 < argc) frames = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--snap-every") && i + 1 < argc) snap_every = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--snap") && i + 1 < argc && nsnaps < 64) snaps[nsnaps++] = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--dump-hwram") && i + 1 < argc && ndumps < 64) dumps[ndumps++] = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--dump-video") && i + 1 < argc && nvdumps < 64) vdumps[nvdumps++] = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--replay-check") && i + 1 < argc) replay_scale = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--out") && i + 1 < argc) out = argv[++i];
        else if (!strcmp(argv[i], "--trace-from") && i + 1 < argc) trace_from = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--verbose") && i + 1 < argc) verbose = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--native")) native = NATIVE_ON;
        else if (!strcmp(argv[i], "--verify")) native = NATIVE_VERIFY;
        else if (!strcmp(argv[i], "--profile") && i + 1 < argc) profile = argv[++i];
        else if (!strcmp(argv[i], "--interp-map") && i + 1 < argc) interp_map = argv[++i];
        else if (!strcmp(argv[i], "--bios") && i + 1 < argc) bios = argv[++i];
        else if (!strcmp(argv[i], "--wav") && i + 1 < argc) wav = argv[++i];
        else if (!strcmp(argv[i], "--slots") && i + 1 < argc) slots_at = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--save-state-at") && i + 2 < argc) { save_at = atoi(argv[++i]); save_path = argv[++i]; }
        else if (!strcmp(argv[i], "--load-state") && i + 1 < argc) load_path = argv[++i];
        else if (!strcmp(argv[i], "--poke-file") && i + 1 < argc) poke_path = argv[++i];
        else if (!strcmp(argv[i], "--press") && i + 1 < argc && npress < 1024) {
            char btn[16];
            if (sscanf(argv[++i], "%d-%d:%15s", &press[npress].from, &press[npress].to, btn) == 3) {
                press[npress].bit = btn_bit(btn);
                npress++;
            }
        } else if (!strcmp(argv[i], "--input-offset") && i + 1 < argc) input_offset = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--inputs") && i + 1 < argc) {
            /* one "FROM-TO:BUTTON" per line, # comments; --input-offset (given before) shifts them */
            FILE *inf = fopen(argv[++i], "r");
            char line[128], btn[16];
            if (!inf) { fprintf(stderr, "cannot open %s\n", argv[i]); return 2; }
            while (fgets(line, sizeof line, inf) && npress < 1024) {
                if (line[0] == '#') continue;
                if (sscanf(line, "%d-%d:%15s", &press[npress].from, &press[npress].to, btn) == 3) {
                    press[npress].from += input_offset;
                    press[npress].to += input_offset;
                    press[npress].bit = btn_bit(btn);
                    npress++;
                }
            }
            fclose(inf);
        } else if (argv[i][0] != '-') disc_path = argv[i];
    }
    if (!disc_path) { fprintf(stderr, "usage: fhrun disc.cue [options]\n"); return 2; }
    static disc_t disc;
    char err[256];
    if (disc_open(&disc, disc_path, err, sizeof err)) { fprintf(stderr, "%s\n", err); return 1; }
    saturn_t *s = saturn_create_ex(&disc, NULL, bios, err, sizeof err);
    if (!s) { fprintf(stderr, "%s\n", err); return 1; }
    s->verbose = verbose;
    if (native != NATIVE_OFF && native_attach(s, native, err, sizeof err)) { fprintf(stderr, "%s\n", err); return 1; }
    if (profile) {
        s->msh2.entry_base = s->boot_addr;
        s->msh2.entry_len = s->boot_size;
        s->msh2.entry_map = calloc(s->boot_size / 2 + 1, 1);
        s->ssh2.entry_base = s->boot_addr;                 /* the slave's entries go to the same map */
        s->ssh2.entry_len = s->boot_size;
        s->ssh2.entry_map = s->msh2.entry_map;
        static ovprof_t ovp[2];
        FILE *of = ovp_file = fopen(profile, "a");
        for (int k = 0; k < 2; k++) {
            sh2_t *c = k ? &s->ssh2 : &s->msh2;
            ovp[k].s = s;
            ovp[k].out = of;
            if (!c->interp_probe) { c->interp_probe = ovprof_probe; c->interp_probe_ctx = &ovp[k]; }
        }
    }
    static pcmap_t pmap[2];
    if (interp_map) {
        for (int k = 0; k < 2; k++) pcmap_init(&pmap[k]);
        s->msh2.interp_probe = pcmap_add; s->msh2.interp_probe_ctx = &pmap[0];
        s->ssh2.interp_probe = pcmap_add; s->ssh2.interp_probe_ctx = &pmap[1];
    }
    video_log_t *vlog = NULL;
    v1_replay_t rep;
    long long rep_bad = 0, rep_frames = 0;
    if (replay_scale > 0) {
        vlog = vlog_create();
        vlog_attach(s, vlog);
        if (v1_replay_init(&rep, replay_scale)) { fprintf(stderr, "out of memory\n"); return 1; }
    }
    int first = 0;
    if (load_path) {
        char serr[200];
        if (saturn_load_state(s, load_path, serr, sizeof serr)) { fprintf(stderr, "load state: %s\n", serr); return 1; }
        first = (int)s->frame_count;
        if (vlog) { vlog_attach(s, vlog); vlog_resync_all(s); }
        fprintf(stderr, "state loaded: frame %d\n", first);
    }
    if (poke_path) {
        FILE *pf = fopen(poke_path, "r");
        unsigned pa, pv;
        int np = 0;
        if (!pf) { fprintf(stderr, "cannot open %s\n", poke_path); return 1; }
        while (fscanf(pf, "%x %x", &pa, &pv) == 2) { sat_wr8(s, pa, (uint8_t)pv); np++; }
        fclose(pf);
        fprintf(stderr, "poked %d bytes\n", np);
    }
    for (int f = first; f < frames && !s->quit; f++) {
        uint16_t pad = 0xFFFF;
        for (int k = 0; k < npress; k++) if (f >= press[k].from && f <= press[k].to) pad &= (uint16_t)~press[k].bit;
        saturn_set_pad(s, 0, pad);
        if (f == trace_from) s->msh2.trace = verbose > 3 ? 2 : 1;
        saturn_run_frame(s);
        if (vlog) {                                           /* replay the frame's VDP1 work and compare */
            vlog_sync(s);
            for (int k = 0; k < vlog->nev; k++) v1_replay_event(&rep, vlog, &vlog->ev[k]);
            if (replay_scale == 1) {
                int bad = 0;
                for (int b = 0; b < 2; b++)
                    for (int i = 0; i < 0x20000; i++)
                        bad += rep.fb[b][i] != (uint16_t)(s->vdp1.fb[b][i * 2] << 8 | s->vdp1.fb[b][i * 2 + 1]);
                if (bad && rep_bad < 10) fprintf(stderr, "replay: frame %d: %d words differ\n", f, bad);
                rep_bad += bad != 0;
            }
            rep_frames++;
            for (int d = 0; d < nvdumps; d++) {                /* the frame's draw lists, for experiments */
                if (vdumps[d] != f) continue;
                for (int k = 0; k < vlog->nev; k++) {
                    const vlog_event_t *e = &vlog->ev[k];
                    if (e->type != VE_DRAW) continue;
                    char path[1100];
                    snprintf(path, sizeof path, "%s/draw%05d_%d.bin", out, f, k);
                    FILE *fp = fopen(path, "wb");
                    if (!fp) continue;
                    fwrite(&e->fb, 4, 1, fp);
                    fwrite(&e->count, 4, 1, fp);
                    fwrite(&vlog->cmd[e->first], sizeof(v1_cmd_t), e->count, fp);
                    fwrite(vlog->vram[e->snap], 1, 0x80000, fp);
                    fwrite(rep.fb[e->fb], 2, 0x20000, fp);     /* the framebuffer after the frame */
                    fclose(fp);
                }
            }
            vlog_clear(vlog);
        }
        if (f == save_at) {
            char serr[200];
            if (saturn_save_state(s, save_path, serr, sizeof serr)) fprintf(stderr, "save state: %s\n", serr);
            else fprintf(stderr, "state saved after frame %d\n", f);
        }
        if (f == slots_at) {                                  /* SCSP slot registers, for audio debugging */
            for (int n = 0; n < 32; n++) {
                fprintf(stderr, "slot %2d %s", n, s->scsp.slot[n].playing ? "on " : "off");
                for (int r = 0; r < 12; r++) fprintf(stderr, " %04x", s->scsp.regs[n * 0x10 + r]);
                fprintf(stderr, "\n");
            }
            fprintf(stderr, "dsp prog:");
            for (int st = 0; st < 128; st++) {
                const uint16_t *w = &s->scsp.regs[0x400 + st * 4];
                if (w[0] | w[1] | w[2] | w[3]) fprintf(stderr, " [%d]%04x%04x%04x%04x", st, w[0], w[1], w[2], w[3]);
            }
            fprintf(stderr, "\ncoef:");
            for (int k = 0; k < 64; k++) fprintf(stderr, " %04x", s->scsp.regs[0x380 + k]);
            fprintf(stderr, "\nmadrs:");
            for (int k = 0; k < 32; k++) fprintf(stderr, " %04x", s->scsp.regs[0x3C0 + k]);
            fprintf(stderr, "\nefreg:");
            for (int k = 0; k < 16; k++) fprintf(stderr, " %d", s->scsp.dsp.efreg[k]);
            fprintf(stderr, "\n");
            fprintf(stderr, "common:");
            for (int r = 0; r < 0x18; r++) fprintf(stderr, " %04x", s->scsp.regs[0x200 + r]);
            fprintf(stderr, "\n");
        }
        {
            int16_t buf[8192 * 2];
            int n = scsp_take_samples(s, buf, 8192);
            if (wav && n > 0) {
                if (pcm_frames + (size_t)n > pcm_cap) {
                    pcm_cap = (pcm_frames + (size_t)n) * 2;
                    pcm = (int16_t *)realloc(pcm, pcm_cap * 4);
                }
                memcpy(pcm + pcm_frames * 2, buf, (size_t)n * 4);
                pcm_frames += (size_t)n;
            }
        }
        int snap = snap_every && (f % snap_every) == 0;
        for (int k = 0; k < nsnaps; k++) if (snaps[k] == f) snap = 1;
        if (snap) {
            char p[1200];
            snprintf(p, sizeof p, "%s/f%05d.ppm", out, f);
            write_ppm(p, s->vdp2.frame, s->vdp2.frame_w, s->vdp2.frame_h);
        }
        for (int k = 0; k < nvdumps; k++) if (vdumps[k] == f) {
            char p[1200];
            snprintf(p, sizeof p, "%s/video%05d.bin", out, f);
            FILE *fp = fopen(p, "wb");
            if (fp) { video_dump(s, fp); fclose(fp); }
        }
        for (int k = 0; k < ndumps; k++) if (dumps[k] == f) {
            char p[1200];
            snprintf(p, sizeof p, "%s/hwram%05d.bin", out, f);
            FILE *fp = fopen(p, "wb");
            if (fp) { fwrite(s->wram_hi, 1, 0x100000, fp); fclose(fp); }
        }
        if (verbose && (f % 60) == 0)
            fprintf(stderr, "frame %d pc=%08x sr=%03x tvmd=%04x bgon=%04x ims=%04x cd=%02x/%u unm=%llu/%llu 68k=%d/%06x\n",
                    f, s->msh2.pc, s->msh2.sr, s->vdp2.regs[0], s->vdp2.regs[0x10], s->scu.ims,
                    s->cdb.status, s->cdb.fad, (unsigned long long)s->unmapped_reads, (unsigned long long)s->unmapped_writes, s->scsp.m68k_on, m68k_get_reg(NULL, M68K_REG_PC));
    }
    if (vlog) fprintf(stderr, "replay x%d: %lld frames, %lld with differences\n", replay_scale, rep_frames, rep_bad);
    fprintf(stderr, "done: %lld frames, pc=%08x pr=%08x r15=%08x\n", (long long)s->frame_count, s->msh2.pc, s->msh2.pr, s->msh2.r[15]);
    if (verbose) {
        fprintf(stderr, "regs:");
        for (int i = 0; i < 16; i++) fprintf(stderr, " r%d=%08x", i, s->msh2.r[i]);
        fprintf(stderr, "\nstack code pointers:");
        for (uint32_t a = s->msh2.r[15]; a < s->msh2.r[15] + 0x200; a += 4) {
            uint32_t w = sat_rd32(s, a);
            if (w >= 0x06004000u && w < 0x060C0000u && !(w & 1)) fprintf(stderr, " [%x]=%08x", a - s->msh2.r[15], w);
        }
        fprintf(stderr, "\n");
    }
    if (native != NATIVE_OFF) {
        const native_stats_t *st = native_stats();
        const uint64_t mi = st->insns - st->slave_insns;
        fprintf(stderr, "native: %llu blocks (%llu instructions; master %.2f%%, slave %.2f%% of its instructions), %llu stale",
                (unsigned long long)st->blocks, (unsigned long long)st->insns,
                100.0 * (double)mi / (double)(mi + s->msh2.interp_insns + 1),
                100.0 * (double)st->slave_insns / (double)(st->slave_insns + s->ssh2.interp_insns + 1),
                (unsigned long long)st->stale);
        fprintf(stderr, "; %llu in overlays", (unsigned long long)st->overlay_insns);
        if (native == NATIVE_VERIFY)
            fprintf(stderr, "; verified %llu, unverifiable (MMIO) %llu, divergent %llu", (unsigned long long)st->verified,
                    (unsigned long long)st->unverified_io, (unsigned long long)st->divergent);
        fprintf(stderr, "\n");
    }
    if (interp_map) {
        FILE *f = fopen(interp_map, "w");
        if (f) { pcmap_write(f, &pmap[0], 'm'); pcmap_write(f, &pmap[1], 's'); fclose(f); }
        fprintf(stderr, "interp-map: %u master and %u slave addresses written to %s%s\n", pmap[0].used, pmap[1].used, interp_map,
                pmap[0].used * 2 >= pmap[0].cap || pmap[1].used * 2 >= pmap[1].cap ? " (table full, some dropped)" : "");
    }
    if (profile) {
        if (ovp_file) { fclose(ovp_file); ovp_file = NULL; s->msh2.interp_probe = s->ssh2.interp_probe = NULL; }
        FILE *f = fopen(profile, "a");
        int n = 0;
        if (f) {
            for (uint32_t k = 0; k < s->boot_size / 2; k++)
                if (s->msh2.entry_map[k]) { fprintf(f, "%08x\n", s->boot_addr + k * 2); n++; }
            fclose(f);
        }
        fprintf(stderr, "profile: %d block entries appended to %s\n", n, profile);
        free(s->msh2.entry_map);
    }
    int rc = (native == NATIVE_VERIFY && native_stats()->divergent) ? 3 : 0;
    saturn_destroy(s);
    disc_close(&disc);
    if (wav) write_wav(wav, pcm, pcm_frames);
    free(pcm);
    return rc;
}
