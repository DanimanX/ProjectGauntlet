/* FireHearth recomp: Saturn bus, scheduler and boot. */
#include "saturn.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------- bus */

static inline uint16_t be16(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }
static inline uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static inline void wbe16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static inline void wbe32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}

/* Plain memory regions: host pointer and mask, or NULL for MMIO. */
static uint8_t *mem_ptr(saturn_t *s, uint32_t a, int write)
{
    a &= 0x07FFFFFFu;
    switch (a >> 20) {
    case 0x00: return write ? NULL : &s->bios[a & 0x7FFFF];
    case 0x02: case 0x03: return &s->wram_lo[a & 0xFFFFF];
    case 0x5A: return &s->scsp.ram[a & 0x7FFFF];
    case 0x5C:
        if (a < 0x05C80000u) return &s->vdp1.vram[a & 0x7FFFF];
        return &s->vdp1.fb[s->vdp1.draw_fb][a & 0x3FFFF];
    case 0x5E: if (write) s->vdp2.vram_dirty |= 1ULL << ((a >> 13) & 63u); return &s->vdp2.vram[a & 0x7FFFF];
    case 0x5F: if (a < 0x05F80000u) { if (write) s->vdp2.cram_dirty = 1; return &s->vdp2.cram[a & 0xFFF]; } return NULL;
    default:
        if (a >= 0x06000000u) return &s->wram_hi[a & 0xFFFFF];
        return NULL;
    }
}

uint8_t *sat_mem_ptr(saturn_t *s, uint32_t a, int write) { return mem_ptr(s, a, write); }

static uint32_t mmio_read(saturn_t *s, uint32_t a, int size)
{
    a &= 0x07FFFFFFu;
    switch (a >> 20) {
    case 0x01:
        if (a < 0x00180000u) {
            if (size == 1) return smpc_read(s, a & 0x7F);
            if (size == 2) return 0xFF00u | smpc_read(s, (a & 0x7F) | 1);
            return 0xFF00FF00u | (uint32_t)smpc_read(s, (a & 0x7F) | 1) << 16 | smpc_read(s, ((a + 2) & 0x7F) | 1);
        }
        {   /* backup RAM on odd bytes */
            uint32_t i = (a & 0xFFFF) >> 1;
            if (size == 1) return (a & 1) ? s->bram.ram[i & 0x7FFF] : 0xFF;
            if (size == 2) return 0xFF00u | s->bram.ram[i & 0x7FFF];
            return 0xFF00FF00u | (uint32_t)s->bram.ram[i & 0x7FFF] << 16 | s->bram.ram[(i + 1) & 0x7FFF];
        }
    case 0x58: return cdb_read(s, a, size);
    case 0x5B: {
        uint32_t off = a & 0xFFF;
        if (size == 4) return (uint32_t)scsp_reg_read(s, off) << 16 | scsp_reg_read(s, off + 2);
        if (size == 2) return scsp_reg_read(s, off & ~1u);
        { uint16_t w = scsp_reg_read(s, off & ~1u); return (off & 1) ? (w & 0xFF) : (w >> 8); }
    }
    case 0x5D: {
        uint32_t off = a & 0x1F;
        if (size == 4) return (uint32_t)vdp1_reg_read(s, off) << 16 | vdp1_reg_read(s, off + 2);
        if (size == 2) return vdp1_reg_read(s, off & ~1u);
        { uint16_t w = vdp1_reg_read(s, off & ~1u); return (off & 1) ? (w & 0xFF) : (w >> 8); }
    }
    case 0x5F:
        if (a < 0x05FE0000u) {
            uint32_t off = a & 0x1FF;
            if (size == 4) return (uint32_t)vdp2_reg_read(s, off) << 16 | vdp2_reg_read(s, off + 2);
            if (size == 2) return vdp2_reg_read(s, off & ~1u);
            { uint16_t w = vdp2_reg_read(s, off & ~1u); return (off & 1) ? (w & 0xFF) : (w >> 8); }
        } else {
            uint32_t off = a & 0xFF, w = scu_read(s, off & ~3u);
            if (size == 4) return w;
            if (size == 2) return (off & 2) ? (w & 0xFFFF) : (w >> 16);
            return (w >> (8 * (3 - (off & 3)))) & 0xFF;
        }
    default: break;
    }
    if (a >= 0x02000000u && a < 0x05800000u)    /* A-bus: no cartridge */
        return size == 4 ? 0xFFFFFFFFu : size == 2 ? 0xFFFFu : 0xFFu;
    s->unmapped_reads++;
    if (s->verbose > 1) fprintf(stderr, "unmapped read%d %08x pc=%08x\n", size * 8, a, s->msh2.last_pc);
    return 0;
}

static void mmio_write(saturn_t *s, uint32_t a, uint32_t v, int size)
{
    a &= 0x07FFFFFFu;
    switch (a >> 20) {
    case 0x00: return;                                       /* BIOS ROM */
    case 0x01:
        if (a < 0x00180000u) {
            if (size == 1) smpc_write(s, a & 0x7F, (uint8_t)v);
            else if (size == 2) smpc_write(s, (a & 0x7F) | 1, (uint8_t)v);
            else { smpc_write(s, (a & 0x7F) | 1, (uint8_t)(v >> 16)); smpc_write(s, ((a + 2) & 0x7F) | 1, (uint8_t)v); }
            return;
        }
        {
            uint32_t i = (a & 0xFFFF) >> 1;
            if (size == 1) { if (a & 1) s->bram.ram[i & 0x7FFF] = (uint8_t)v; }
            else if (size == 2) s->bram.ram[i & 0x7FFF] = (uint8_t)v;
            else { s->bram.ram[i & 0x7FFF] = (uint8_t)(v >> 16); s->bram.ram[(i + 1) & 0x7FFF] = (uint8_t)v; }
            s->bram.dirty = 1;
            return;
        }
    case 0x10: if (s->slave_on) sh2_frt_input_capture(&s->ssh2); return;   /* SINIT (0x21000000) */
    case 0x18: sh2_frt_input_capture(&s->msh2); return;                    /* MINIT (0x21800000) */
    case 0x58: cdb_write(s, a, v, size); return;
    case 0x5B: {
        uint32_t off = a & 0xFFF;
        if (size == 4) { scsp_reg_write(s, off, (uint16_t)(v >> 16), 0xFFFF); scsp_reg_write(s, off + 2, (uint16_t)v, 0xFFFF); }
        else if (size == 2) scsp_reg_write(s, off & ~1u, (uint16_t)v, 0xFFFF);
        else scsp_reg_write(s, off & ~1u, (off & 1) ? (uint16_t)(v & 0xFF) : (uint16_t)(v << 8), (off & 1) ? 0x00FF : 0xFF00);
        return;
    }
    case 0x5D: {
        uint32_t off = a & 0x1F;
        if (size == 4) { vdp1_reg_write(s, off, (uint16_t)(v >> 16)); vdp1_reg_write(s, off + 2, (uint16_t)v); }
        else if (size == 2) vdp1_reg_write(s, off & ~1u, (uint16_t)v);
        else {
            uint16_t w = vdp1_reg_read(s, off & ~1u);
            w = (off & 1) ? (uint16_t)((w & 0xFF00) | (v & 0xFF)) : (uint16_t)((w & 0xFF) | (v & 0xFF) << 8);
            vdp1_reg_write(s, off & ~1u, w);
        }
        return;
    }
    case 0x5F:
        if (a < 0x05FE0000u) {
            uint32_t off = a & 0x1FF;
            if (size == 4) { vdp2_reg_write(s, off, (uint16_t)(v >> 16)); vdp2_reg_write(s, off + 2, (uint16_t)v); }
            else if (size == 2) vdp2_reg_write(s, off & ~1u, (uint16_t)v);
            else {
                uint16_t w = s->vdp2.regs[(off & 0x1FE) >> 1];
                w = (off & 1) ? (uint16_t)((w & 0xFF00) | (v & 0xFF)) : (uint16_t)((w & 0xFF) | (v & 0xFF) << 8);
                vdp2_reg_write(s, off & ~1u, w);
            }
        } else {
            uint32_t off = a & 0xFF;
            if (size == 4) scu_write(s, off, v);
            else {
                uint32_t w = scu_read(s, off & ~3u);
                if (size == 2) w = (off & 2) ? ((w & 0xFFFF0000u) | (v & 0xFFFF)) : ((w & 0xFFFF) | v << 16);
                else { int sh = 8 * (3 - (off & 3)); w = (w & ~(0xFFu << sh)) | (v & 0xFF) << sh; }
                scu_write(s, off & ~3u, w);
            }
        }
        return;
    default: break;
    }
    if (a >= 0x02000000u && a < 0x05800000u) return;        /* A-bus */
    s->unmapped_writes++;
    if (s->verbose > 1) fprintf(stderr, "unmapped write%d %08x=%x pc=%08x\n", size * 8, a, v, s->msh2.last_pc);
}

uint8_t sat_rd8(saturn_t *s, uint32_t a)
{
    uint8_t *p = mem_ptr(s, a, 0);
    return p ? *p : (uint8_t)mmio_read(s, a, 1);
}
uint16_t sat_rd16(saturn_t *s, uint32_t a)
{
    uint8_t *p = mem_ptr(s, a, 0);
    return p ? be16(p) : (uint16_t)mmio_read(s, a, 2);
}
uint32_t sat_rd32(saturn_t *s, uint32_t a)
{
    uint8_t *p = mem_ptr(s, a, 0);
    return p ? be32(p) : mmio_read(s, a, 4);
}
void sat_wr8(saturn_t *s, uint32_t a, uint8_t v)
{
    uint32_t pa = a & 0x07FFFFFFu;
    if (pa >= 0x06000000u) { s->wram_hi[pa & 0xFFFFFu] = v; s->wram_hi_gen[(pa >> 12) & 0xFFu]++; return; }
    uint8_t *p = mem_ptr(s, a, 1);
    if (p) *p = v; else mmio_write(s, a, v, 1);
}
void sat_wr16(saturn_t *s, uint32_t a, uint16_t v)
{
    uint32_t pa = a & 0x07FFFFFFu;
    if (pa >= 0x06000000u) { wbe16(&s->wram_hi[pa & 0xFFFFFu], v); s->wram_hi_gen[(pa >> 12) & 0xFFu]++; return; }
    uint8_t *p = mem_ptr(s, a, 1);
    if (p) wbe16(p, v); else mmio_write(s, a, v, 2);
}
void sat_wr32(saturn_t *s, uint32_t a, uint32_t v)
{
    uint32_t pa = a & 0x07FFFFFFu;
    if (pa >= 0x06000000u) { wbe32(&s->wram_hi[pa & 0xFFFFFu], v); s->wram_hi_gen[(pa >> 12) & 0xFFu]++; return; }
    uint8_t *p = mem_ptr(s, a, 1);
    if (p) wbe32(p, v); else mmio_write(s, a, v, 4);
}

/* SH-2 bus adapters */
static uint8_t b_rd8(void *c, uint32_t a) { return sat_rd8((saturn_t *)c, a); }
static uint16_t b_rd16(void *c, uint32_t a) { return sat_rd16((saturn_t *)c, a); }
static uint32_t b_rd32(void *c, uint32_t a) { return sat_rd32((saturn_t *)c, a); }
static void b_wr8(void *c, uint32_t a, uint8_t v) { sat_wr8((saturn_t *)c, a, v); }
static void b_wr16(void *c, uint32_t a, uint16_t v) { sat_wr16((saturn_t *)c, a, v); }
static void b_wr32(void *c, uint32_t a, uint32_t v) { sat_wr32((saturn_t *)c, a, v); }
static const uint8_t *b_fetch(void *c, uint32_t a)
{
    saturn_t *s = (saturn_t *)c;
    a &= 0x07FFFFFFu;
    if (a >= 0x06000000u) return &s->wram_hi[a & 0xFFFFF];
    if (a < 0x00100000u) return &s->bios[a & 0x7FFFF];
    if ((a >> 20) == 0x02 || (a >> 20) == 0x03) return &s->wram_lo[a & 0xFFFFF];
    return NULL;
}
static int b_hle(void *c, sh2_t *cpu, int n) { return bios_hle((saturn_t *)c, cpu, n); }
static int b_irq_ack(void *c, sh2_t *cpu, int level) { (void)cpu; return scu_irq_ack((saturn_t *)c, level); }

/* ------------------------------------------------------------- scheduler */

static void run_master(saturn_t *s, int64_t cycles, int run_slave)
{
    int64_t until = s->msh2.cycles + cycles;
    sh2_run(&s->msh2, until);
    if (run_slave && s->slave_on) sh2_run(&s->ssh2, s->ssh2.cycles + run_slave);
}

void saturn_run_frame(saturn_t *s)
{
    const int lines = 263;
    const int64_t cpl = s->cycles_per_line;
#if defined(__ANDROID__)
    /* Full SH-2 cycle budget for native AOT; CI interpreter builds (no FH_DISC) use the 60%
     * handheld budget so mid-range phones still hit smooth 60 FPS without audio breakup. */
    const int64_t sh2_cpl = s->msh2.native_run ? cpl : (cpl * 3) / 5;
#elif defined(__aarch64__) || defined(__arm__)
    const int64_t sh2_cpl = (cpl * 3) / 5;
#else
    const int64_t sh2_cpl = cpl;
#endif
    const int64_t active = sh2_cpl * 4 / 5;
    for (int line = 0; line < lines; line++) {
        s->line = line;
        s->vdp2.line = line;
        if (line == 0) {
            s->vdp2.vblank = 0;
            s->vdp2.odd ^= 1;
            vdp1_vblank_out(s);
            scu_vblank_out(s);
            scu_raise(s, SCU_VBO);
            scu_dma_trigger(s, 1);
        }
        s->vdp2.hblank = 0;
        run_master(s, active, (int)sh2_cpl);
        /* a line's VDP2 registers are taken at the end of its active part, so writes the
         * CPU makes while it is scanned (VBlank-OUT handlers, for line 0) reach it */
        if (line < s->vdp2.disp_lines) vdp2_latch_line(s, line);
        s->vdp2.hblank = 1;
        scu_hblank_in(s);
        run_master(s, sh2_cpl - active, 0);
        smpc_line(s);
        cdb_line(s);
        scsp_run_line(s);
        if (line == s->vdp2.disp_lines - 1) {
            if (s->skip_video != 1) vdp2_render_frame(s);
            else memset(s->vdp2.line_regs_valid, 0, sizeof s->vdp2.line_regs_valid);
            s->vdp2.vblank = 1;
            scu_raise(s, SCU_VBI);
            scu_dma_trigger(s, 0);
            vdp1_vblank_in(s);
        }
    }
    s->frame_count++;
    if (s->bram.dirty) bram_save(s);
}

void saturn_set_pad(saturn_t *s, int port, uint16_t bits)
{
    if (port >= 0 && port < 2) { s->smpc.pad[port] = bits; s->smpc.pad_connected[port] = 1; }
}

/* ------------------------------------------------------------------ boot */

static void set_err(char *err, int n, const char *m) { if (err && n > 0) snprintf(err, (size_t)n, "%s", m); }

saturn_t *saturn_create(disc_t *disc, const char *bram_path, char *err, int errlen)
{
    return saturn_create_ex(disc, bram_path, NULL, err, errlen);
}

saturn_t *saturn_create_ex(disc_t *disc, const char *bram_path, const char *bios_path, char *err, int errlen)
{
    saturn_t *s = (saturn_t *)calloc(1, sizeof *s);
    if (!s) { set_err(err, errlen, "out of memory"); return NULL; }
    if (bios_path && bios_path[0]) {
        FILE *f = fopen(bios_path, "rb");
        size_t n = 0;
        if (f) { n = fread(s->bios, 1, sizeof s->bios, f); fclose(f); }
        if (n != sizeof s->bios) {
            set_err(err, errlen, f ? "the BIOS file must be the 512 KB Saturn BIOS ROM" : "cannot open the BIOS file");
            free(s);
            return NULL;
        }
        s->real_bios = 1;
    }
    s->wram_lo = (uint8_t *)calloc(1, 0x100000);
    s->wram_hi = (uint8_t *)calloc(1, 0x100000);
    s->vdp2.frame = (uint32_t *)calloc(704 * 512, 4);
    if (!s->wram_lo || !s->wram_hi || !s->vdp2.frame) { saturn_destroy(s); set_err(err, errlen, "out of memory"); return NULL; }
    s->disc = disc;
    snprintf(s->bram.path, sizeof s->bram.path, "%s", bram_path ? bram_path : "");
    bram_load(s);

    sh2_bus_t bus = { b_rd8, b_rd16, b_rd32, b_wr8, b_wr16, b_wr32, b_fetch, b_hle, b_irq_ack, s };
    sh2_init(&s->msh2, &bus, 0);
    sh2_init(&s->ssh2, &bus, 1);
    for (int i = 0; i < 256; i++) s->wram_hi_gen[i] = 1;
    s->msh2.wram_hi = s->wram_hi; s->msh2.wram_lo = s->wram_lo; s->msh2.wram_hi_gen = s->wram_hi_gen;
    s->ssh2.wram_hi = s->wram_hi; s->ssh2.wram_lo = s->wram_lo; s->ssh2.wram_hi_gen = s->wram_hi_gen;

    scu_reset(s);
    smpc_reset(s);
    cdb_reset(s);
    vdp1_reset(s);
    vdp2_reset(s);
    scsp_reset(s);
    s->cycles_per_line = 1701;          /* 26.8465 MHz / (59.94 Hz * 263 lines) */

    /* What the BIOS leaves behind after booting a disc: IP.BIN at 0x06002000, the first file
     * of the root directory at the 1st read address, vectors and service table at 0x06000000. */
    uint8_t ip[0x1000];
    for (int i = 0; i < 2; i++)
        if (disc_read(disc, (uint32_t)i, ip + i * 2048)) { saturn_destroy(s); set_err(err, errlen, "cannot read IP.BIN"); return NULL; }
    uint32_t ip_size = be32(ip + 0xE0), mstack = be32(ip + 0xE8), first_read = be32(ip + 0xF0);
    if (ip_size == 0 || ip_size > 0x8000) ip_size = 0x1000;
    {
        uint8_t *ipfull = disc_load(disc, 0, ip_size);
        if (ipfull) { memcpy(&s->wram_hi[0x2000], ipfull, ip_size); free(ipfull); }
    }
    char name[64];
    uint32_t lba, size;
    if (disc_boot_file(disc, name, sizeof name, &lba, &size) || (first_read & 0xFFFFF) + size > 0x100000) {
        saturn_destroy(s); set_err(err, errlen, "cannot locate the boot program"); return NULL;
    }
    uint8_t *prog = disc_load(disc, lba, size);
    if (!prog) { saturn_destroy(s); set_err(err, errlen, "cannot read the boot program"); return NULL; }
    s->boot_image = prog;
    s->boot_addr = first_read;
    s->boot_size = size;
    if (s->real_bios) {
        /* Power on: the BIOS ROM boots the disc itself (and loads the program above). */
        memset(s->wram_hi, 0, 0x100000);
        sh2_reset(&s->msh2);
        return s;
    }
    memcpy(&s->wram_hi[first_read & 0xFFFFF], prog, size);

    bios_install(s);
    s->msh2.vbr = 0x06000000u;
    s->msh2.sr = 0xF0;
    s->msh2.pc = first_read;
    s->msh2.r[15] = mstack ? mstack : 0x06002000u;
    s->msh2.pr = 0;
    return s;
}

void saturn_destroy(saturn_t *s)
{
    if (!s) return;
    vdp2_sync(s);
    if (s->bram.dirty) bram_save(s);
    free(s->boot_image);
    free(s->wram_lo);
    free(s->wram_hi);
    free(s->vdp2.frame);
    free(s);
}
