/* FireHearth recomp: BIOS services without a BIOS image.
 *
 * The game reaches the BIOS only through the service table at 0x06000200..0x060003FF and the
 * exception vectors at VBR=0x06000000. Every service pointer is aimed at a one-instruction stub
 * in the synthesised ROM area whose opcode (0xFFnn) traps into bios_hle(). Interrupt vectors
 * registered with SYS_SETUINT go through a wrapper that saves the caller-saved registers, calls
 * the game's (ordinary, rts-terminated) handler and returns with rte, as the real BIOS does.
 * The backup library (BUP_*) is implemented over a host file. */
#include "saturn.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Trap numbers (opcode 0xFF00 | n) */
enum {
    HLE_SETUINT = 1, HLE_GETUINT, HLE_SETSINT, HLE_GETSINT, HLE_CHGSYSCK, HLE_SETSCUIM, HLE_CHGSCUIM,
    HLE_TASSEM, HLE_CLRSEM, HLE_EXECDMP, HLE_BUP_INIT,
    HLE_BUP_SELPART, HLE_BUP_FORMAT, HLE_BUP_STAT, HLE_BUP_WRITE, HLE_BUP_READ, HLE_BUP_DELETE,
    HLE_BUP_DIR, HLE_BUP_VERIFY, HLE_BUP_GETDATE, HLE_BUP_SETDATE,
    HLE_UINT_EXIT = 0xF0,       /* return path of the SETUINT wrapper */
    HLE_VEC_DEFAULT = 0xFB,     /* default handler: plain rte */
    HLE_VECTOR = 0xFC,          /* SCU interrupt entry point, vector from its address (scu_entry) */
    HLE_UNKNOWN_SVC = 0xFD,     /* unimplemented service slot = (pc - SVC_STUBS) / 2 */
    HLE_EXCEPTION = 0xFE        /* unexpected exception vector = (pc - EXC_STUBS) / 2 */
};

#define STUB_BASE 0x00001000u   /* named services: STUB_BASE + 2n */
#define VEC_STUBS 0x00000800u   /* 128 interrupt wrapper entries */
#define SVC_STUBS 0x00000A00u   /* 128 unknown service slots (0x06000200 + 4*i) */
#define EXC_STUBS 0x00000C00u   /* 128 unexpected exception vectors */

static void rom_op(saturn_t *s, uint32_t a, uint16_t op) { s->bios[a] = (uint8_t)(op >> 8); s->bios[a + 1] = (uint8_t)op; }
static uint32_t stub(int n) { return STUB_BASE + 2u * (uint32_t)n; }

static void wr32(saturn_t *s, uint32_t a, uint32_t v) { sat_wr32(s, a, v); }
static uint32_t rd32(saturn_t *s, uint32_t a) { return sat_rd32(s, a); }

/* The real BIOS keeps its interrupt entry points in high work RAM, and games store what
 * SYS_GETUINT/SYS_GETSINT return in their own variables. So that work RAM matches a real
 * console, our HLE traps sit at the same addresses (the addresses only, not BIOS code):
 * one 6-byte entry per SCU interrupt from 0x06000840 (HBlank-in has its own at 0x060008F0),
 * the default handler at 0x0600094A, and 0x0600083C as the "no user handler" value. */
#define BIOS_NO_UINT   0x0600083Cu
#define BIOS_DEFAULT   0x0600094Au
#define BIOS_NMI       0x00000420u

static uint32_t scu_entry(int v)
{
    if (v == 0x42) return 0x060008F0u;
    if (v >= 0x40 && v <= 0x41) return 0x06000840u + 6u * (uint32_t)(v - 0x40);
    if (v >= 0x43 && v <= 0x4D) return 0x0600084Cu + 6u * (uint32_t)(v - 0x43);
    if (v >= 0x50 && v <= 0x5F) return 0x0600088Eu + 6u * (uint32_t)(v - 0x50);
    return 0;
}

static uint32_t default_vector(int v)
{
    uint32_t e = scu_entry(v);
    if (e) return e;
    if (v == 11) return BIOS_NMI;
    return BIOS_DEFAULT;
}

static int vector_of_entry(uint32_t pc)
{
    for (int v = 0x40; v < 0x60; v++) if (scu_entry(v) == pc) return v;
    return -1;
}

void bios_install(saturn_t *s)
{
    int i;
    memset(s->bios, 0, sizeof s->bios);
    /* Power-on vectors (not used: the machine starts after boot) */
    for (i = 0; i < 128; i++) {
        rom_op(s, VEC_STUBS + 2u * (uint32_t)i, 0xFF00 | HLE_VECTOR);
        rom_op(s, SVC_STUBS + 2u * (uint32_t)i, 0xFF00 | HLE_UNKNOWN_SVC);
        rom_op(s, EXC_STUBS + 2u * (uint32_t)i, 0xFF00 | HLE_EXCEPTION);
    }
    for (i = 1; i <= HLE_BUP_SETDATE; i++) rom_op(s, stub(i), (uint16_t)(0xFF00 | i));
    rom_op(s, stub(HLE_UINT_EXIT), 0xFF00 | HLE_UINT_EXIT);
    rom_op(s, BIOS_NMI, 0xFF00 | HLE_VEC_DEFAULT);
    /* entry points in work RAM */
    for (i = 0x40; i < 0x60; i++) if (scu_entry(i)) sat_wr16(s, scu_entry(i), 0xFF00 | HLE_VECTOR);
    sat_wr16(s, BIOS_DEFAULT, 0xFF00 | HLE_VEC_DEFAULT);
    sat_wr16(s, BIOS_NO_UINT, 0x000B);              /* rts */
    sat_wr16(s, BIOS_NO_UINT + 2, 0x0009);          /* nop */

    /* Vector tables: Master at 0x06000000, Slave at 0x06000400 */
    for (i = 0; i < 128; i++) wr32(s, 0x06000000u + 4u * (uint32_t)i, default_vector(i));
    for (i = 0; i < 128; i++) wr32(s, 0x06000400u + 4u * (uint32_t)i, BIOS_DEFAULT);
    /* Service table */
    for (i = 0; i < 128; i++) wr32(s, 0x06000200u + 4u * (uint32_t)i, SVC_STUBS + 2u * (uint32_t)i);
    wr32(s, 0x06000300, stub(HLE_SETUINT));
    wr32(s, 0x06000304, stub(HLE_GETUINT));
    wr32(s, 0x06000310, stub(HLE_SETSINT));
    wr32(s, 0x06000314, stub(HLE_GETSINT));
    wr32(s, 0x06000320, stub(HLE_CHGSYSCK));
    wr32(s, 0x06000324, 0);                         /* SYS_GETSYSCK: 0 = 26 MHz (320 dots) */
    wr32(s, 0x06000330, stub(HLE_TASSEM));
    wr32(s, 0x06000334, stub(HLE_CLRSEM));
    wr32(s, 0x06000340, stub(HLE_SETSCUIM));
    wr32(s, 0x06000344, stub(HLE_CHGSCUIM));
    s->scu_mask_var = 0xFFFFFFFFu;
    wr32(s, 0x06000348, s->scu_mask_var);           /* SYS_GETSCUIM */
    wr32(s, 0x0600026C, stub(HLE_EXECDMP));
    wr32(s, 0x06000354, 0);                         /* BUP library table, set by BUP_Init */
    wr32(s, 0x06000358, stub(HLE_BUP_INIT));
    /* Fields that sit between service pointers and are read as data */
    for (uint32_t a = 0x06000328; a < 0x06000330; a += 4) wr32(s, a, 0);
    for (uint32_t a = 0x06000338; a < 0x06000340; a += 4) wr32(s, a, 0);
    for (uint32_t a = 0x0600034C; a < 0x06000354; a += 4) wr32(s, a, 0);
    for (i = 0; i < 0x80; i++) s->hle_uint[i] = BIOS_NO_UINT;
    scu_write(s, 0xA0, s->scu_mask_var);
}

/* ------------------------------------------------------------ backup RAM */
/* Host format: "FHBRAM01" then records [name 12][comment 11][lang 1][date 4][size 4][data]. */

#define BUP_NON 1
#define BUP_NOT_FOUND 5
#define BUP_FOUND 6
#define BUP_NO_MATCH 7
#define BUP_NOT_ENOUGH_MEMORY 4

#define BRAM_TOTAL 0x8000u
#define BRAM_BLOCK 0x40u
#define BRAM_BLOCKS (BRAM_TOTAL / BRAM_BLOCK)

typedef struct {
    char name[12], comment[11];
    uint8_t lang;
    uint32_t date, size;
    uint32_t off;               /* data offset in bram.ram */
} bfile_t;

static uint32_t g32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static void p32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }

static int bram_list(saturn_t *s, bfile_t *out, int max)
{
    uint8_t *r = s->bram.ram;
    uint32_t p = 8;
    int n = 0;
    if (memcmp(r, "FHBRAM01", 8)) return 0;
    while (p + 32 <= BRAM_TOTAL && r[p] && n < max) {
        bfile_t *f = &out[n];
        memcpy(f->name, r + p, 12); f->name[11] = 0;
        memcpy(f->comment, r + p + 12, 11); f->comment[10] = 0;
        f->lang = r[p + 23];
        f->date = g32(r + p + 24);
        f->size = g32(r + p + 28);
        f->off = p + 32;
        if (f->off + f->size > BRAM_TOTAL) break;
        p = f->off + f->size;
        n++;
    }
    return n;
}

/* Blocks a file takes in the real format: 64-byte blocks, 4-byte tag each, a 30-byte header
 * and a 2-byte block number per extra block in the first blocks. */
static uint32_t blocks_for(uint32_t size)
{
    uint32_t nb = 1;
    for (;;) {
        uint32_t need = 30 + 2 * nb + size;
        uint32_t fit = nb * (BRAM_BLOCK - 4);
        if (need <= fit) return nb;
        nb++;
    }
}

static uint32_t used_blocks(saturn_t *s)
{
    bfile_t f[64];
    int n = bram_list(s, f, 64), i;
    uint32_t b = 2;             /* format header blocks */
    for (i = 0; i < n; i++) b += blocks_for(f[i].size);
    return b;
}

static void bram_rewrite(saturn_t *s, bfile_t *files, int n, const uint8_t *const *data)
{
    static uint8_t tmp[BRAM_TOTAL];
    uint32_t p = 8;
    int i;
    memset(tmp, 0, sizeof tmp);
    memcpy(tmp, "FHBRAM01", 8);
    for (i = 0; i < n; i++) {
        if (p + 32 + files[i].size > BRAM_TOTAL) break;
        memcpy(tmp + p, files[i].name, 12);
        memcpy(tmp + p + 12, files[i].comment, 11);
        tmp[p + 23] = files[i].lang;
        p32(tmp + p + 24, files[i].date);
        p32(tmp + p + 28, files[i].size);
        memcpy(tmp + p + 32, data[i], files[i].size);
        p += 32 + files[i].size;
    }
    memcpy(s->bram.ram, tmp, BRAM_TOTAL);
    s->bram.dirty = 1;
}

void bram_load(saturn_t *s)
{
    memset(s->bram.ram, 0, sizeof s->bram.ram);
    if (s->real_bios) {                 /* raw contents, kept as the BIOS writes them */
        FILE *f = s->bram.path[0] ? fopen(s->bram.path, "rb") : NULL;
        int ok = 0;
        if (f) { ok = fread(s->bram.ram, 1, sizeof s->bram.ram, f) == sizeof s->bram.ram; fclose(f); }
        if (!ok) {
            /* No saved memory: start as a console whose internal memory was formatted (the
             * BIOS only formats it in its first-power-on setup, which a set clock skips): the
             * format mark four times, no files. Unformatted, the game refuses to start. */
            memset(s->bram.ram, 0, sizeof s->bram.ram);
            for (int k = 0; k < 4; k++) memcpy(s->bram.ram + 16 * k, "BackUpRam Format", 16);
        }
        return;
    }
    memcpy(s->bram.ram, "FHBRAM01", 8);
    if (!s->bram.path[0]) return;
    FILE *f = fopen(s->bram.path, "rb");
    if (!f) return;
    size_t n = fread(s->bram.ram, 1, sizeof s->bram.ram, f);
    fclose(f);
    if (n < 8 || memcmp(s->bram.ram, "FHBRAM01", 8)) {
        memset(s->bram.ram, 0, sizeof s->bram.ram);
        memcpy(s->bram.ram, "FHBRAM01", 8);
    }
}

void bram_save(saturn_t *s)
{
    s->bram.dirty = 0;
    if (!s->bram.path[0]) return;
    FILE *f = fopen(s->bram.path, "wb");
    if (!f) return;
    fwrite(s->bram.ram, 1, sizeof s->bram.ram, f);
    fclose(f);
}

static void read_name(saturn_t *s, uint32_t a, char *out, int n)
{
    int i;
    for (i = 0; i < n - 1; i++) {
        out[i] = (char)sat_rd8(s, a + (uint32_t)i);
        if (!out[i]) break;
    }
    out[n - 1] = 0;
    if (i < n - 1) out[i] = 0;
}

static int find_file(bfile_t *f, int n, const char *name)
{
    for (int i = 0; i < n; i++) if (!strncmp(f[i].name, name, 11)) return i;
    return -1;
}

static int32_t bup_call(saturn_t *s, sh2_t *c, int which)
{
    uint32_t dev = c->r[4];
    bfile_t f[64];
    int n, i;
    if (which != HLE_BUP_GETDATE && which != HLE_BUP_SETDATE && dev != 0) return BUP_NON;
    switch (which) {
    case HLE_BUP_SELPART: return 0;
    case HLE_BUP_FORMAT: {
        memset(s->bram.ram, 0, sizeof s->bram.ram);
        memcpy(s->bram.ram, "FHBRAM01", 8);
        s->bram.dirty = 1;
        return 0;
    }
    case HLE_BUP_STAT: {
        uint32_t datasize = c->r[5], tb = c->r[6];
        uint32_t used = used_blocks(s), freeb = BRAM_BLOCKS > used ? BRAM_BLOCKS - used : 0;
        uint32_t per = datasize ? blocks_for(datasize) : 0;
        wr32(s, tb + 0, BRAM_TOTAL);
        wr32(s, tb + 4, BRAM_BLOCKS);
        wr32(s, tb + 8, BRAM_BLOCK);
        wr32(s, tb + 12, freeb * BRAM_BLOCK);
        wr32(s, tb + 16, freeb);
        wr32(s, tb + 20, per ? freeb / per : 0);
        return 0;
    }
    case HLE_BUP_WRITE: {
        uint32_t dir = c->r[5], data = c->r[6], mode = c->r[7] & 0xFF;
        bfile_t nf;
        static uint8_t buf[64][BRAM_TOTAL / 8];
        const uint8_t *ptrs[65];
        memset(&nf, 0, sizeof nf);
        read_name(s, dir, nf.name, 12);
        read_name(s, dir + 12, nf.comment, 11);
        nf.lang = sat_rd8(s, dir + 23);
        nf.date = rd32(s, dir + 24);
        nf.size = rd32(s, dir + 28);
        n = bram_list(s, f, 64);
        i = find_file(f, n, nf.name);
        if (i >= 0 && mode) return BUP_FOUND;
        uint32_t used = used_blocks(s) - (i >= 0 ? blocks_for(f[i].size) : 0);
        if (used + blocks_for(nf.size) > BRAM_BLOCKS || nf.size > sizeof buf[0]) return BUP_NOT_ENOUGH_MEMORY;
        /* rebuild: all other files, then the new one */
        int m = 0;
        bfile_t out[65];
        static uint8_t newdata[BRAM_TOTAL];
        for (int k = 0; k < n; k++) {
            if (k == i) continue;
            out[m] = f[k];
            memcpy(buf[m], s->bram.ram + f[k].off, f[k].size);
            ptrs[m] = buf[m];
            m++;
        }
        for (uint32_t k = 0; k < nf.size; k++) newdata[k] = sat_rd8(s, data + k);
        out[m] = nf;
        ptrs[m] = newdata;
        bram_rewrite(s, out, m + 1, ptrs);
        return 0;
    }
    case HLE_BUP_READ: {
        char name[12];
        read_name(s, c->r[5], name, 12);
        n = bram_list(s, f, 64);
        i = find_file(f, n, name);
        if (i < 0) return BUP_NOT_FOUND;
        for (uint32_t k = 0; k < f[i].size; k++) sat_wr8(s, c->r[6] + k, s->bram.ram[f[i].off + k]);
        return 0;
    }
    case HLE_BUP_VERIFY: {
        char name[12];
        read_name(s, c->r[5], name, 12);
        n = bram_list(s, f, 64);
        i = find_file(f, n, name);
        if (i < 0) return BUP_NOT_FOUND;
        for (uint32_t k = 0; k < f[i].size; k++)
            if (sat_rd8(s, c->r[6] + k) != s->bram.ram[f[i].off + k]) return BUP_NO_MATCH;
        return 0;
    }
    case HLE_BUP_DELETE: {
        char name[12];
        static uint8_t buf[64][BRAM_TOTAL / 8];
        const uint8_t *ptrs[64];
        bfile_t out[64];
        int m = 0;
        read_name(s, c->r[5], name, 12);
        n = bram_list(s, f, 64);
        i = find_file(f, n, name);
        if (i < 0) return BUP_NOT_FOUND;
        for (int k = 0; k < n; k++) {
            if (k == i) continue;
            out[m] = f[k];
            memcpy(buf[m], s->bram.ram + f[k].off, f[k].size);
            ptrs[m] = buf[m];
            m++;
        }
        bram_rewrite(s, out, m, ptrs);
        return 0;
    }
    case HLE_BUP_DIR: {
        char name[12];
        uint32_t tbsize = c->r[6] & 0xFFFF, tb = c->r[7];
        int count = 0;
        read_name(s, c->r[5], name, 12);
        size_t plen = strlen(name);
        n = bram_list(s, f, 64);
        for (i = 0; i < n; i++) {
            if (strncmp(f[i].name, name, plen)) continue;
            if ((uint32_t)count < tbsize) {
                uint32_t e = tb + (uint32_t)count * 36;
                for (int k = 0; k < 12; k++) sat_wr8(s, e + (uint32_t)k, (uint8_t)f[i].name[k]);
                for (int k = 0; k < 11; k++) sat_wr8(s, e + 12 + (uint32_t)k, (uint8_t)f[i].comment[k]);
                sat_wr8(s, e + 23, f[i].lang);
                wr32(s, e + 24, f[i].date);
                wr32(s, e + 28, f[i].size);
                sat_wr16(s, e + 32, (uint16_t)blocks_for(f[i].size));
            }
            count++;
        }
        return (uint32_t)count > tbsize ? -count : count;
    }
    case HLE_BUP_GETDATE: {
        /* minutes since 1980-01-01 -> {year-1980, month, day, hour, minute, weekday} */
        uint32_t mins = c->r[4], tb = c->r[5];
        time_t t = (time_t)315532800 + (time_t)mins * 60;    /* 1980-01-01 UTC */
        struct tm tmv;
#ifdef _WIN32
        gmtime_s(&tmv, &t);
#else
        gmtime_r(&t, &tmv);
#endif
        sat_wr8(s, tb + 0, (uint8_t)(tmv.tm_year + 1900 - 1980));
        sat_wr8(s, tb + 1, (uint8_t)(tmv.tm_mon + 1));
        sat_wr8(s, tb + 2, (uint8_t)tmv.tm_mday);
        sat_wr8(s, tb + 3, (uint8_t)tmv.tm_hour);
        sat_wr8(s, tb + 4, (uint8_t)tmv.tm_min);
        sat_wr8(s, tb + 5, (uint8_t)tmv.tm_wday);
        return 0;
    }
    case HLE_BUP_SETDATE: {
        uint32_t tb = c->r[4];
        struct tm tmv;
        memset(&tmv, 0, sizeof tmv);
        tmv.tm_year = sat_rd8(s, tb) + 1980 - 1900;
        tmv.tm_mon = sat_rd8(s, tb + 1) - 1;
        tmv.tm_mday = sat_rd8(s, tb + 2);
        tmv.tm_hour = sat_rd8(s, tb + 3);
        tmv.tm_min = sat_rd8(s, tb + 4);
        /* days from civil, independent of the host time zone */
        int y = tmv.tm_year + 1900, mo = tmv.tm_mon + 1, d = tmv.tm_mday;
        y -= mo <= 2;
        int era = (y >= 0 ? y : y - 399) / 400;
        int yoe = y - era * 400;
        int doy = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1;
        int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
        long days = (long)era * 146097 + doe - 719468 - 3652;   /* since 1980-01-01 */
        return (int32_t)(days * 1440 + tmv.tm_hour * 60 + tmv.tm_min);
    }
    default: return 0;
    }
}

/* ---------------------------------------------------------------- traps */

static void push32(saturn_t *s, sh2_t *c, uint32_t v) { c->r[15] -= 4; wr32(s, c->r[15], v); }
static uint32_t pop32(saturn_t *s, sh2_t *c) { uint32_t v = rd32(s, c->r[15]); c->r[15] += 4; return v; }

static void set_scu_mask(saturn_t *s, uint32_t m)
{
    s->scu_mask_var = m;
    wr32(s, 0x06000348, m);
    scu_write(s, 0xA0, m);
}

int bios_hle(saturn_t *s, sh2_t *c, int n)
{
    uint32_t pc = c->pc;
    switch (n) {
    case HLE_SETUINT: {
        uint32_t v = c->r[4] & 0x7F;
        s->hle_uint[v] = c->r[5] ? c->r[5] : BIOS_NO_UINT;
        wr32(s, 0x06000000u + 4 * v, default_vector((int)v));
        return 0;
    }
    case HLE_GETUINT: c->r[0] = s->hle_uint[c->r[4] & 0x7F]; return 0;
    case HLE_SETSINT: {
        uint32_t v = c->r[4];
        uint32_t base = (v >= 0x100u || c->is_slave) ? 0x06000400u : 0x06000000u;
        uint32_t idx = (v >= 0x100u || c->is_slave) ? (v & 0x7Fu) : (v & 0xFFu);
        wr32(s, base + 4u * idx, c->r[5] ? c->r[5] : ((v >= 0x100u || c->is_slave) ? BIOS_DEFAULT : default_vector((int)idx)));
        return 0;
    }
    case HLE_GETSINT: {
        uint32_t v = c->r[4];
        uint32_t base = (v >= 0x100u || c->is_slave) ? 0x06000400u : 0x06000000u;
        uint32_t idx = (v >= 0x100u || c->is_slave) ? (v & 0x7Fu) : (v & 0xFFu);
        c->r[0] = rd32(s, base + 4u * idx);
        return 0;
    }
    case HLE_CHGSYSCK: {
        int m = (int)(c->r[4] & 1);
        wr32(s, 0x06000324, (uint32_t)m);
        s->smpc.clock352 = m;
        s->cycles_per_line = m ? 1815 : 1701;
        return 0;
    }
    case HLE_SETSCUIM: set_scu_mask(s, c->r[4]); return 0;
    case HLE_CHGSCUIM: set_scu_mask(s, (s->scu_mask_var & c->r[4]) | c->r[5]); return 0;
    case HLE_TASSEM: {
        uint32_t a = 0x06000B00u + (c->r[4] & 0xFF);
        uint8_t v = sat_rd8(s, a);
        sat_wr8(s, a, 0x80);
        c->r[0] = v ? 0 : 1;
        return 0;
    }
    case HLE_CLRSEM: sat_wr8(s, 0x06000B00u + (c->r[4] & 0xFF), 0); return 0;
    case HLE_EXECDMP:
        fprintf(stderr, "game asked to return to the BIOS menu (soft reset) from %08x\n", c->pr);
        s->reset_requested = 1;
        c->sleeping = 1;
        return 0;
    case HLE_BUP_INIT: {
        uint32_t lib = c->r[4], cfg = c->r[6];
        /* function table at lib: +4 SelPart .. +40 SetDate */
        for (int i = 0; i < 10; i++) wr32(s, lib + 4 + 4u * (uint32_t)i, stub(HLE_BUP_SELPART + i));
        wr32(s, lib, 0);
        wr32(s, 0x06000354, lib);
        /* config: internal backup RAM present (1 partition), no cartridge, no floppy */
        sat_wr16(s, cfg + 0, 1); sat_wr16(s, cfg + 2, 1);
        sat_wr16(s, cfg + 4, 0); sat_wr16(s, cfg + 6, 0);
        sat_wr16(s, cfg + 8, 0); sat_wr16(s, cfg + 10, 0);
        return 0;
    }
    case HLE_UINT_EXIT: {
        /* pop what the vector wrapper pushed, then rte */
        c->gbr = pop32(s, c);
        c->mach = pop32(s, c);
        c->macl = pop32(s, c);
        c->pr = pop32(s, c);
        for (int i = 7; i >= 0; i--) c->r[i] = pop32(s, c);
        c->pc = pop32(s, c);
        c->sr = pop32(s, c) & 0x3F3;
        return 1;
    }
    case HLE_VECTOR: {
        int v = vector_of_entry(pc);
        uint32_t h = v >= 0 ? s->hle_uint[v] : 0;
        if (!h || h == BIOS_NO_UINT) {  /* nothing registered: plain rte */
            c->pc = pop32(s, c);
            c->sr = pop32(s, c) & 0x3F3;
            return 1;
        }
        for (int i = 0; i < 8; i++) push32(s, c, c->r[i]);
        push32(s, c, c->pr);
        push32(s, c, c->macl);
        push32(s, c, c->mach);
        push32(s, c, c->gbr);
        c->pr = stub(HLE_UINT_EXIT);
        c->pc = h;
        c->cycles += 20;
        return 1;
    }
    case HLE_VEC_DEFAULT:
        if (s->verbose) fprintf(stderr, "%s: default interrupt/exception handler entered\n", c->name);
        c->pc = pop32(s, c);
        c->sr = pop32(s, c) & 0x3F3;
        return 1;
    case HLE_UNKNOWN_SVC:
        fprintf(stderr, "unimplemented BIOS service 0x%08x called from %08x\n",
                0x06000200u + 4 * ((pc - SVC_STUBS) / 2), c->pr);
        c->r[0] = 0;
        return 0;
    case HLE_EXCEPTION: {
        int v = (int)((pc - EXC_STUBS) / 2);
        uint32_t epc = rd32(s, c->r[15]);
        fprintf(stderr, "%s: unexpected exception vector %d (pc %08x, sr %08x)\n", c->name, v, epc, rd32(s, c->r[15] + 4));
        c->sleeping = 1;
        s->quit = 1;
        return 1;
    }
    default:
        if (n >= HLE_BUP_SELPART && n <= HLE_BUP_SETDATE) {
            c->r[0] = (uint32_t)bup_call(s, c, n);
            return 0;
        }
        fprintf(stderr, "unknown HLE trap %d at %08x\n", n, pc);
        return 0;
    }
}
