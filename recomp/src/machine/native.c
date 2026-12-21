/* FireHearth recomp: dispatch to statically recompiled SH-2 code. See native.h. */
#include "native.h"
#include "disc.h"
#include "sh2_ops.h"

#include <stdlib.h>

static saturn_t *g_sat;
static const fh_native_block_t **g_table;   /* one slot per halfword of the program */
static uint32_t *g_table_ver;               /* cached wram_hi_gen per block slot */
static uint32_t g_base, g_size;
static int g_mode;
static native_stats_t g_stats;

/* overlays: the file's bytes from the user's disc and a block table per file */
typedef struct {
    const fh_native_overlay_t *o;
    const fh_native_block_t **table;
    uint32_t *ver;
    uint8_t *image;
    uint32_t probe_off[4];
    uint32_t probe_val[4];
} ovl_rt_t;
static ovl_rt_t *g_ovl;
static int g_novl, g_ovl_last;
static uint32_t g_ovl_lo, g_ovl_hi;

/* ------------------------------------------------------------ journal */

typedef struct { uint8_t *p; uint8_t old; } jent_t;

static jent_t *g_j;
static size_t g_jn, g_jcap;
static int g_io;
static sh2_bus_t g_bus;                     /* the machine's real bus */
#define JOURNAL_MAX 65536

static void jlog(uint8_t *p, int n)
{
    for (int i = 0; i < n; i++) {
        if (g_jn == g_jcap) {
            g_jcap = g_jcap ? g_jcap * 2 : 1024;
            g_j = realloc(g_j, g_jcap * sizeof *g_j);
            if (!g_j) abort();
        }
        g_j[g_jn].p = p + i;
        g_j[g_jn].old = p[i];
        g_jn++;
    }
}

static void jread(uint32_t a)
{
    if (!sat_mem_ptr(g_sat, a, 0)) g_io = 1;
}

static void jwrite(uint32_t a, int n)
{
    uint8_t *p = sat_mem_ptr(g_sat, a, 1);
    if (p) jlog(p, n); else g_io = 1;
}

static uint8_t j_rd8(void *x, uint32_t a) { jread(a); return g_bus.rd8(x, a); }
static uint16_t j_rd16(void *x, uint32_t a) { jread(a); return g_bus.rd16(x, a); }
static uint32_t j_rd32(void *x, uint32_t a) { jread(a); return g_bus.rd32(x, a); }
static void j_wr8(void *x, uint32_t a, uint8_t v) { jwrite(a, 1); g_bus.wr8(x, a, v); }
static void j_wr16(void *x, uint32_t a, uint16_t v) { jwrite(a, 2); g_bus.wr16(x, a, v); }
static void j_wr32(void *x, uint32_t a, uint32_t v) { jwrite(a, 4); g_bus.wr32(x, a, v); }

static void journal_bus(sh2_t *c)
{
    c->bus.rd8 = j_rd8; c->bus.rd16 = j_rd16; c->bus.rd32 = j_rd32;
    c->bus.wr8 = j_wr8; c->bus.wr16 = j_wr16; c->bus.wr32 = j_wr32;
}

/* CPU state that must agree after a block: everything except host plumbing. */
static void normalise(sh2_t *c)
{
    memset(&c->bus, 0, sizeof c->bus);
    c->native_hook = NULL;
    c->wram_hi = NULL;
    c->wram_lo = NULL;
    c->wram_hi_gen = NULL;
    c->slice_dirty = 0;
    c->last_pc = 0;
    c->trace = 0;
    c->name = NULL;
}

static void report_divergence(const fh_native_block_t *b, const sh2_t *nat, const sh2_t *ref, size_t addr_diffs)
{
    if (g_stats.divergent > 20) return;
    fprintf(stderr, "native: block %08x diverges from the interpreter\n", b->addr);
    for (int i = 0; i < 16; i++)
        if (nat->r[i] != ref->r[i]) fprintf(stderr, "  r%d native=%08x interp=%08x\n", i, nat->r[i], ref->r[i]);
    if (nat->sr != ref->sr) fprintf(stderr, "  sr native=%08x interp=%08x\n", nat->sr, ref->sr);
    if (nat->pc != ref->pc) fprintf(stderr, "  pc native=%08x interp=%08x\n", nat->pc, ref->pc);
    if (nat->pr != ref->pr) fprintf(stderr, "  pr native=%08x interp=%08x\n", nat->pr, ref->pr);
    if (nat->cycles != ref->cycles) fprintf(stderr, "  cycles native=%lld interp=%lld\n", (long long)nat->cycles, (long long)ref->cycles);
    if (addr_diffs) fprintf(stderr, "  %zu memory bytes differ\n", addr_diffs);
}

static void run_verified(sh2_t *c, const fh_native_block_t *b)
{
    uint8_t *saved_hi = c->wram_hi, *saved_lo = c->wram_lo;
    uint32_t *saved_gen = c->wram_hi_gen;
    c->wram_hi = NULL; c->wram_lo = NULL; c->wram_hi_gen = NULL;
    sh2_t snap = *c;
    g_bus = c->bus;
    journal_bus(c);
    g_jn = 0;
    g_io = 0;

    b->fn(c);
    const int ran = sh2_native_ran;     /* the block may stop where the interpreter would */
    c->bus = g_bus;
    c->wram_hi = saved_hi; c->wram_lo = saved_lo; c->wram_hi_gen = saved_gen;
    if (g_io || g_jn > JOURNAL_MAX) { g_stats.unverified_io++; return; }

    /* native result */
    sh2_t nat = *c;
    size_t njn = g_jn;
    uint8_t *nfinal = malloc(njn ? njn : 1);
    if (!nfinal) abort();
    for (size_t i = 0; i < njn; i++) nfinal[i] = *g_j[i].p;

    /* roll back and replay through the interpreter */
    for (size_t i = njn; i-- > 0;) *g_j[i].p = g_j[i].old;
    *c = snap;
    journal_bus(c);
    for (int k = 0; k < ran; k++) {
        uint32_t pc = c->pc;
        exec(c, fetch(c, pc), pc, 0);
    }
    c->bus = g_bus;
    c->wram_hi = saved_hi; c->wram_lo = saved_lo; c->wram_hi_gen = saved_gen;

    /* compare memory: every byte either run wrote */
    size_t diffs = 0;
    for (size_t i = 0; i < g_jn; i++) {
        uint8_t *p = g_j[i].p;
        uint8_t want = 0;
        int found = 0;
        for (size_t k = njn; k-- > 0;) if (g_j[k].p == p) { want = nfinal[k]; found = 1; break; }
        if (!found) {                       /* only the interpreter wrote it: native left the old value */
            for (size_t k = njn; k < g_jn; k++) if (g_j[k].p == p) { want = g_j[k].old; break; }
        }
        if (*p != want) diffs++;
    }
    free(nfinal);

    sh2_t a = nat, r = *c;
    normalise(&a);
    normalise(&r);
    if (g_io || diffs || memcmp(&a, &r, sizeof a)) {
        g_stats.divergent++;
        report_divergence(b, &nat, c, diffs);
        /* the interpreter's result stands */
    } else {
        g_stats.verified++;
    }
}

/* ------------------------------------------------------------ dispatch */

/* The block for pc in whichever overlay is loaded: the file whose first word (its id) is in
 * RAM at its load address, tried from the last one found. */
static inline int overlay_matches(const saturn_t *s, const ovl_rt_t *r)
{
    for (int j = 0; j < 4; j++) {
        uint32_t w;
        memcpy(&w, &s->wram_hi[(r->o->addr + r->probe_off[j]) & 0xFFFFFu], 4);
        if (w != r->probe_val[j]) return 0;
    }
    return 1;
}

static const fh_native_block_t *overlay_block(uint32_t pc)
{
    for (int k = 0; k < g_novl; k++) {
        const int i = (g_ovl_last + k) % g_novl;
        const ovl_rt_t *r = &g_ovl[i];
        const uint32_t off = pc - r->o->addr;
        if (off >= r->o->size) continue;
        if (!overlay_matches(g_sat, r)) continue;
        g_ovl_last = i;
        const uint32_t idx = off >> 1;
        const fh_native_block_t *b = r->table[idx];
        if (!b) return NULL;
        const uint32_t pg = (pc >> 12) & 0xFFu;
        const uint32_t gen = g_sat->wram_hi_gen[pg];
        if (r->ver[idx] != gen) {
            if (memcmp(&g_sat->wram_hi[pc & 0xFFFFF], r->image + off, b->len)) { g_stats.stale++; return NULL; }
            if (((pc + b->len - 1u) >> 12) == (pc >> 12)) r->ver[idx] = gen;
        }
        return b;
    }
    return NULL;
}

typedef struct {
    uint32_t pc;
    uint32_t gen;
    const fh_native_block_t *b;
} bcache_ent_t;
#define BCACHE_BITS 13
#define BCACHE_SIZE (1u << BCACHE_BITS)
#define BCACHE_MASK (BCACHE_SIZE - 1u)
static bcache_ent_t g_bcache[BCACHE_SIZE];

static inline int check_sgl_idle(sh2_t *c, uint32_t pc0, int64_t until)
{
    if (!c->wram_hi || (pc0 & 0x07F00000u) != 0x06000000u) return 0;
    const uint8_t *p = &c->wram_hi[pc0 & 0xFFFFEu];
    /* Pattern 1: pure WRAM-HI 4-insn poll loop:
     *   mov.l @(disp,pc), rN; mov.{b,w,l} @rN, r0; tst r0, r0; bf/bt -5
     * (e.g., 0x060284C0, 0x060284E6, 0x0602907E, 0x0602908A). */
    if ((p[0] & 0xF0u) == 0xD0u && p[2] == 0x60u && p[4] == 0x20u && p[5] == 0x08u &&
        (p[6] == 0x8Bu || p[6] == 0x89u) && p[7] == 0xFBu) {
        const uint32_t rn = p[0] & 0x0Fu;
        const uint32_t sz = p[3] & 0x0Fu;
        if (((uint32_t)(p[3] >> 4) == rn) && sz <= 2u) {
            const uint32_t lit = ((pc0 + 4u) & ~3u) + (uint32_t)p[1] * 4u;
            const uint8_t *lp = &c->wram_hi[lit & 0xFFFFCu];
            const uint32_t a = (uint32_t)lp[0] << 24 | (uint32_t)lp[1] << 16 |
                               (uint32_t)lp[2] << 8 | (uint32_t)lp[3];
            if ((a & 0x07F00000u) == 0x06000000u) {
                uint32_t val;
                if (sz == 0u) val = (uint32_t)(int32_t)(int8_t)c->wram_hi[a & 0xFFFFFu];
                else if (sz == 1u) {
                    const uint8_t *vp = &c->wram_hi[a & 0xFFFFEu];
                    val = (uint32_t)(int32_t)(int16_t)(vp[0] << 8 | vp[1]);
                } else {
                    const uint8_t *vp = &c->wram_hi[a & 0xFFFFCu];
                    val = (uint32_t)vp[0] << 24 | (uint32_t)vp[1] << 16 |
                          (uint32_t)vp[2] << 8 | (uint32_t)vp[3];
                }
                const int loop_if_nz = (p[6] == 0x8Bu);
                if (loop_if_nz ? (val != 0u) : (val == 0u)) {
                    c->r[rn] = a;
                    c->r[0] = val;
                    if (val == 0u) c->sr |= 1u; else c->sr &= ~1u;
                    c->cycles = until;
                    return 1;
                }
            }
        }
        return 0;
    }
    /* Patterns 2..5: dt-based SGL / Thunder Force V spin-wait loops. */
    if (p[3] != 0x10u || (p[2] != 0x44u && p[2] != 0x45u)) return 0;
    uint16_t op0 = (uint16_t)(p[0] << 8 | p[1]);
    uint16_t op2 = (uint16_t)(p[4] << 8 | p[5]);
    uint16_t op3 = (uint16_t)(p[6] << 8 | p[7]);
    if (op2 != 0x8FFDu) return 0;
    /* TF5 Master VBlank/sync wait #1 (0x06026DF0):
     *   mov r6,r4; dt r4; bf/s -3; add #1,r5; mov.l @(pc),r3; mov.b @r3,r0; extu.b r0,r0; cmp/eq #1,r0; bt -10 */
    if (!c->is_slave && p[2] == 0x44u && op0 == 0x6463u && op3 == 0x7501u &&
        p[8] == 0xD3u && p[10] == 0x60u && p[11] == 0x30u && p[12] == 0x60u && p[13] == 0x0Cu &&
        p[14] == 0x88u && p[15] == 0x01u && p[16] == 0x89u && p[17] == 0xF6u &&
        c->r[6] > 0u && c->r[6] <= 64u) {
        const uint32_t lit = ((pc0 + 8u + 4u) & ~3u) + (uint32_t)p[9] * 4u;
        const uint8_t *lp = &c->wram_hi[lit & 0xFFFFCu];
        const uint32_t a = (uint32_t)lp[0] << 24 | (uint32_t)lp[1] << 16 |
                           (uint32_t)lp[2] << 8 | (uint32_t)lp[3];
        if ((a & 0x07F00000u) == 0x06000000u && c->wram_hi[a & 0xFFFFFu] == 1u) {
            const int64_t per_iter = (int64_t)c->r[6] * 3 + 8;
            const int64_t iters = (until - c->cycles) / per_iter + 1;
            c->r[5] += (uint32_t)(iters * (int64_t)c->r[6]);
            c->r[4] = 0;
            c->r[3] = a;
            c->r[0] = 1;
            c->sr |= 1u;
            c->cycles = until;
            return 1;
        }
    }
    /* TF5 Master VBlank/sync wait #2 (0x06026D6C):
     *   mov r7,r5; dt r5; bf/s -3; add #1,r6; mov.l @(pc),r2; mov.b @r2,r3; extu.b r3,r3; cmp/hs r4,r3; bf -10 */
    if (!c->is_slave && p[2] == 0x45u && op0 == 0x6573u && op3 == 0x7601u &&
        p[8] == 0xD2u && p[10] == 0x63u && p[11] == 0x20u && p[12] == 0x63u && p[13] == 0x3Cu &&
        p[14] == 0x33u && p[15] == 0x42u && p[16] == 0x8Bu && p[17] == 0xF6u &&
        c->r[7] > 0u && c->r[7] <= 64u) {
        const uint32_t lit = ((pc0 + 8u + 4u) & ~3u) + (uint32_t)p[9] * 4u;
        const uint8_t *lp = &c->wram_hi[lit & 0xFFFFCu];
        const uint32_t a = (uint32_t)lp[0] << 24 | (uint32_t)lp[1] << 16 |
                           (uint32_t)lp[2] << 8 | (uint32_t)lp[3];
        if ((a & 0x07F00000u) == 0x06000000u) {
            const uint32_t v = c->wram_hi[a & 0xFFFFFu];
            if (v < c->r[4]) {
                const int64_t per_iter = (int64_t)c->r[7] * 3 + 8;
                const int64_t iters = (until - c->cycles) / per_iter + 1;
                c->r[6] += (uint32_t)(iters * (int64_t)c->r[7]);
                c->r[5] = 0;
                c->r[2] = a;
                c->r[3] = v;
                c->sr &= ~1u;
                c->cycles = until;
                return 1;
            }
        }
    }
    if (p[2] != 0x44u) return 0;
    if (c->is_slave && op0 == 0x64B3u && op3 == 0x7501u &&
        c->r[13] == 0xFFFFFE11u && (c->ftcsr & (uint8_t)c->r[10]) == 0 &&
        p[8] == 0x63 && p[9] == 0xD0 && p[14] == 0x89 && p[15] == 0xF7 &&
        c->r[11] > 0 && c->r[11] <= 64) {
        int64_t per_iter = (int64_t)c->r[11] * 3 + 6;
        int64_t iters = (until - c->cycles) / per_iter + 1;
        c->r[5] += (uint32_t)(iters * (int64_t)c->r[11]);
        c->cycles = until;
        return 1;
    }
    if (!c->is_slave && op0 == 0x64D3u && op3 == 0x7601u &&
        p[8] == 0xD3 && p[10] == 0x61 && p[11] == 0x30 && p[12] == 0x21 && p[13] == 0x18 &&
        p[14] == 0x89 && p[15] == 0x08 &&
        p[34] == 0xD3 && p[36] == 0x62 && p[37] == 0x30 && p[38] == 0x22 && p[39] == 0x28 &&
        p[40] == 0x8B && p[41] == 0xEA &&
        c->r[13] > 0 && c->r[13] <= 64) {
        uint32_t lit1 = ((pc0 + 8u + 4u) & ~3u) + (uint32_t)p[9] * 4u;
        uint32_t lit2 = ((pc0 + 34u + 4u) & ~3u) + (uint32_t)p[35] * 4u;
        const uint8_t *lp1 = &c->wram_hi[lit1 & 0xFFFFCu];
        const uint8_t *lp2 = &c->wram_hi[lit2 & 0xFFFFCu];
        uint32_t a1 = (uint32_t)lp1[0] << 24 | lp1[1] << 16 | lp1[2] << 8 | lp1[3];
        uint32_t a2 = (uint32_t)lp2[0] << 24 | lp2[1] << 16 | lp2[2] << 8 | lp2[3];
        if ((a1 & 0x07F00000u) == 0x06000000u && (a2 & 0x07F00000u) == 0x06000000u &&
            c->wram_hi[a1 & 0xFFFFFu] == 0 && c->wram_hi[a2 & 0xFFFFFu] != 0) {
            int64_t per_iter = (int64_t)c->r[13] * 3 + 12;
            int64_t iters = (until - c->cycles) / per_iter + 1;
            c->r[6] += (uint32_t)(iters * (int64_t)c->r[13]);
            c->cycles = until;
            return 1;
        }
    }
    return 0;
}

/* Tight native execution loop: stays in L1 block cache without returning to sh2_run per block. */
static int native_run_slice(sh2_t *c, int64_t until)
{
    const uint32_t *const wgen = g_sat->wram_hi_gen;
    uint64_t loc_blocks = 0, loc_insns = 0;
    uint32_t prev_pc = 0xFFFFFFFFu;
    while (c->cycles < until) {
        const uint32_t pc = c->pc;
        /* Fast-path SGL Z-sort empty bucket scan (mov.w @r14,r3; tst r3,r3; bt +13; ...;
         * add #1,r11; add #8,r12; add #2,r13; cmp/hs r10,r11; bf/s -23; add #2,r14). */
        if (__builtin_expect(pc == 0x060206A6u && c->wram_hi && (c->r[14] & 0x07F00000u) == 0x06000000u, 0)) {
            const uint8_t *code = &c->wram_hi[0x206A6u];
            if (code[0] == 0x63 && code[1] == 0xE1 && code[2] == 0x23 && code[3] == 0x38 &&
                code[4] == 0x89 && code[5] == 0x0D && code[0x2A] == 0x8F && code[0x2B] == 0xE9) {
                uint32_t r11 = c->r[11], r10 = c->r[10], r12 = c->r[12], r13 = c->r[13], r14 = c->r[14];
                int64_t cyc = c->cycles;
                while (r11 < r10 && cyc < until && (r14 & 0x07F00000u) == 0x06000000u) {
                    const uint8_t *bp = &c->wram_hi[r14 & 0xFFFFEu];
                    if (bp[0] | bp[1]) break;
                    r11 += 1; r12 += 8; r13 += 2; r14 += 2;
                    cyc += 9;
                }
                c->r[11] = r11; c->r[12] = r12; c->r[13] = r13; c->r[14] = r14;
                c->cycles = cyc;
                if (r11 >= r10) {
                    c->r[3] = 0; c->sr |= 1u; c->pc = 0x060206D4u;
                    continue;
                }
                if (cyc >= until) break;
            }
        }
        /* Fast-path Slave Z-sort empty bucket scan (0x060286DE):
         * mov.l @r11,r5; tst r5,r5; bt/s 060286f8; mov.l r7,@r11; ... cmp/eq r9,r11; bf/s 060286de; add #-4,r11. */
        if (__builtin_expect(pc == 0x060286DEu && c->wram_hi && (c->r[11] & 0x07F00000u) == 0x06000000u, 0)) {
            const uint8_t *code = &c->wram_hi[0x286DEu];
            if (code[0] == 0x65 && code[1] == 0xB2 && code[2] == 0x25 && code[3] == 0x58 &&
                code[4] == 0x8D && code[5] == 0x09 && code[6] == 0x2B && code[7] == 0x72 &&
                code[0x1A] == 0x3B && code[0x1B] == 0x90 && code[0x1C] == 0x8F && code[0x1D] == 0xF0) {
                uint32_t r11 = c->r[11], r9 = c->r[9], r7 = c->r[7];
                int64_t cyc = c->cycles;
                int ran_any = 0;
                while (cyc < until && (r11 & 0x07F00000u) == 0x06000000u) {
                    uint8_t *bp = &c->wram_hi[r11 & 0xFFFFCu];
                    if (bp[0] | bp[1] | bp[2] | bp[3]) break;
                    if (r7 != 0) {
                        bp[0] = (uint8_t)(r7 >> 24); bp[1] = (uint8_t)(r7 >> 16);
                        bp[2] = (uint8_t)(r7 >> 8);  bp[3] = (uint8_t)r7;
                        c->wram_hi_gen[(r11 >> 12) & 0xFFu]++;
                    }
                    ran_any = 1;
                    if (r11 == r9) {
                        c->r[11] = r11; c->r[5] = 0; c->sr |= 1u;
                        c->cycles = cyc + 7;
                        c->pc = 0x060286FEu;
                        ran_any = 2;
                        break;
                    }
                    r11 -= 4u;
                    cyc += 9;
                }
                if (ran_any == 2) continue;
                if (ran_any == 1) {
                    c->r[11] = r11; c->r[5] = 0; c->sr &= ~1u;
                    c->cycles = cyc;
                    if (cyc >= until) break;
                }
            }
        }
        if (__builtin_expect(pc <= prev_pc, 0)) {
            if (check_sgl_idle(c, pc, until)) {
                g_stats.blocks += loc_blocks;
                g_stats.insns += loc_insns;
                if (c->is_slave) g_stats.slave_insns += loc_insns;
                return 1;
            }
        }
        prev_pc = pc;
        const uint32_t pg = (pc >> 12) & 0xFFu;
        const uint32_t gen = wgen[pg];
        bcache_ent_t *e = &g_bcache[(pc >> 1) & BCACHE_MASK];
        const fh_native_block_t *b;
        if (__builtin_expect(e->pc == pc && e->gen == gen, 1)) {
            b = e->b;
        } else {
            uint32_t off = pc - g_base;
            if (off < g_size) {
                const uint32_t idx = off >> 1;
                b = g_table[idx];
                if (!b) break;
                if (g_table_ver[idx] != gen) {
                    if (memcmp(&g_sat->wram_hi[pc & 0xFFFFF], g_sat->boot_image + off, b->len)) {
                        g_stats.stale++;
                        break;
                    }
                    if (((pc + b->len - 1u) >> 12) == (pc >> 12)) g_table_ver[idx] = gen;
                }
            } else if (pc - g_ovl_lo < g_ovl_hi - g_ovl_lo) {
                b = overlay_block(pc);
                if (!b) break;
                g_stats.overlay_insns += b->ninsn;
            } else {
                break;
            }
            if (((pc + b->len - 1u) >> 12) == (pc >> 12)) {
                e->pc = pc;
                e->gen = gen;
                e->b = b;
            }
        }
        sh2_irq_dirty = 0;
        b->fn(c);
        loc_blocks++;
        loc_insns += b->ninsn;
        if (__builtin_expect(sh2_irq_dirty | c->sleeping | c->irl | c->dma_irq, 0)) break;
    }
    g_stats.blocks += loc_blocks;
    g_stats.insns += loc_insns;
    if (c->is_slave) g_stats.slave_insns += loc_insns;
    return c->cycles >= until;
}

static int native_hook(sh2_t *c)
{
    const uint32_t pc = c->pc;
    const fh_native_block_t *b;
    if (__builtin_expect(g_mode != NATIVE_VERIFY, 1)) {
        const uint32_t pg = (pc >> 12) & 0xFFu;
        const uint32_t gen = g_sat->wram_hi_gen[pg];
        bcache_ent_t *e = &g_bcache[(pc >> 1) & BCACHE_MASK];
        if (__builtin_expect(e->pc == pc && e->gen == gen, 1)) {
            sh2_irq_dirty = 0;
            e->b->fn(c);
            g_stats.blocks++;
            g_stats.insns += e->b->ninsn;
            if (c == &g_sat->ssh2) g_stats.slave_insns += e->b->ninsn;
            return 1;
        }
        uint32_t off = pc - g_base;
        if (off < g_size) {
            const uint32_t idx = off >> 1;
            b = g_table[idx];
            if (!b) return 0;
            if (g_table_ver[idx] != gen) {
                if (memcmp(&g_sat->wram_hi[pc & 0xFFFFF], g_sat->boot_image + off, b->len)) {
                    g_stats.stale++;
                    return 0;
                }
                if (((pc + b->len - 1u) >> 12) == (pc >> 12)) g_table_ver[idx] = gen;
            }
        } else if (pc - g_ovl_lo < g_ovl_hi - g_ovl_lo) {
            b = overlay_block(pc);
            if (!b) return 0;
            g_stats.overlay_insns += b->ninsn;
        } else {
            return 0;
        }
        if (((pc + b->len - 1u) >> 12) == (pc >> 12)) {
            e->pc = pc;
            e->gen = gen;
            e->b = b;
        }
        sh2_irq_dirty = 0;
        b->fn(c);
        g_stats.blocks++;
        g_stats.insns += b->ninsn;
        if (c == &g_sat->ssh2) g_stats.slave_insns += b->ninsn;
        return 1;
    }

    uint32_t off = pc - g_base;
    if (off < g_size) {
        const uint32_t idx = off >> 1;
        b = g_table[idx];
        if (!b) return 0;
        const uint32_t pg = (pc >> 12) & 0xFFu;
        const uint32_t gen = g_sat->wram_hi_gen[pg];
        if (g_table_ver[idx] != gen) {
            if (memcmp(&g_sat->wram_hi[pc & 0xFFFFF], g_sat->boot_image + off, b->len)) {
                g_stats.stale++;
                return 0;
            }
            if (((pc + b->len - 1u) >> 12) == (pc >> 12)) g_table_ver[idx] = gen;
        }
    } else if (pc - g_ovl_lo < g_ovl_hi - g_ovl_lo) {
        b = overlay_block(pc);
        if (!b) return 0;
        g_stats.overlay_insns += b->ninsn;
    } else {
        return 0;
    }
    c->last_pc = pc;
    sh2_irq_dirty = 0;
    sh2_native_ran = b->ninsn;
    run_verified(c, b);
    g_stats.blocks++;
    g_stats.insns += sh2_native_ran;
    if (c == &g_sat->ssh2) g_stats.slave_insns += sh2_native_ran;
    return 1;
}

static void overlays_free(void);

/* Read the overlay files from the user's disc; those that differ from what the code was made
 * from are left out (the interpreter runs them). */
static int overlays_load(saturn_t *s)
{
    overlays_free();
    g_ovl = calloc((size_t)fh_native_overlay_count + 1, sizeof *g_ovl);
    if (!g_ovl) return -1;
    g_ovl_lo = 0xFFFFFFFFu;
    g_ovl_hi = 0;
    for (int i = 0; i < fh_native_overlay_count; i++) {
        const fh_native_overlay_t *o = &fh_native_overlays[i];
        uint32_t lba, size;
        if ((o->addr & 0x0FF00000u) != 0x06000000u || disc_find(s->disc, o->file, &lba, &size) || size != o->size) continue;
        uint8_t *img = disc_load(s->disc, lba, size);
        if (!img) continue;
        if (disc_crc32(img, size) != o->crc) { free(img); continue; }   /* another disc: interpreter */
        ovl_rt_t *r = &g_ovl[g_novl];
        r->table = calloc(size / 2 + 1, sizeof *r->table);
        r->ver = calloc(size / 2 + 1, sizeof *r->ver);
        if (!r->table || !r->ver) { free(r->table); free(r->ver); free(img); continue; }
        for (int k = 0; k < o->count; k++) {
            const uint32_t off = o->blocks[k].addr - o->addr;
            if (off < size) r->table[off >> 1] = &o->blocks[k];
        }
        r->o = o;
        r->image = img;
        r->probe_off[0] = 0;
        r->probe_off[1] = size > 0x104u ? 0x100u : 0;
        r->probe_off[2] = size > 0x1004u ? 0x1000u : 0;
        r->probe_off[3] = size > 8u ? ((size / 2u) & ~3u) : 0;
        for (int j = 0; j < 4; j++) memcpy(&r->probe_val[j], img + r->probe_off[j], 4);
        g_novl++;
        if (o->addr < g_ovl_lo) g_ovl_lo = o->addr;
        if (o->addr + size > g_ovl_hi) g_ovl_hi = o->addr + size;
    }
    if (!g_novl) g_ovl_lo = g_ovl_hi = 0;
    g_sat = s;
    return 0;
}

const char *native_overlay_file(saturn_t *s, uint32_t pc)
{
    if (!g_ovl && overlays_load(s)) return NULL;
    if (pc - g_ovl_lo >= g_ovl_hi - g_ovl_lo) return NULL;
    for (int i = 0; i < g_novl; i++) {
        const ovl_rt_t *r = &g_ovl[i];
        if (pc - r->o->addr < r->o->size && overlay_matches(s, r)) return r->o->file;
    }
    return NULL;
}

static void set_err(char *err, int errlen, const char *msg)
{
    if (err && errlen > 0) snprintf(err, (size_t)errlen, "%s", msg);
}

int native_attach(saturn_t *s, int mode, char *err, int errlen)
{
    if (mode == NATIVE_OFF) { native_detach(s); return 0; }
    if (fh_native_block_count == 0) {
        set_err(err, errlen, "no native code in this build (configure with -DFH_DISC=<your .cue> to generate it)");
        return -1;
    }
    if (!s->boot_image || s->boot_addr != fh_native_image_addr || s->boot_size != fh_native_image_size ||
        disc_crc32(s->boot_image, s->boot_size) != fh_native_image_crc) {
        set_err(err, errlen, "the native code was generated from a different boot program than this disc's");
        return -1;
    }
    free(g_table);
    free(g_table_ver);
    g_table = calloc(s->boot_size / 2 + 1, sizeof *g_table);
    g_table_ver = calloc(s->boot_size / 2 + 1, sizeof *g_table_ver);
    if (!g_table || !g_table_ver) { set_err(err, errlen, "out of memory"); return -1; }
    for (int i = 0; i < fh_native_block_count; i++) {
        uint32_t off = fh_native_blocks[i].addr - s->boot_addr;
        if (off < s->boot_size) g_table[off >> 1] = &fh_native_blocks[i];
    }
    for (int i = 0; i < fh_decomp_override_count; i++) {
        uint32_t off = fh_decomp_overrides[i].addr - s->boot_addr;
        if (off < s->boot_size) g_table[off >> 1] = &fh_decomp_overrides[i];
    }
    if (overlays_load(s)) { set_err(err, errlen, "out of memory"); return -1; }
    g_sat = s;
    g_base = s->boot_addr;
    g_size = s->boot_size;
    g_mode = mode;
    memset(&g_stats, 0, sizeof g_stats);
    memset(g_bcache, 0, sizeof g_bcache);
    /* both CPUs run the same program image: the slave's jobs are game code too */
    s->msh2.native_hook = native_hook;
    s->ssh2.native_hook = native_hook;
    s->msh2.native_run = (mode == NATIVE_VERIFY) ? NULL : native_run_slice;
    s->ssh2.native_run = (mode == NATIVE_VERIFY) ? NULL : native_run_slice;
    return 0;
}

static void overlays_free(void)
{
    for (int i = 0; i < g_novl; i++) { free(g_ovl[i].table); free(g_ovl[i].ver); free(g_ovl[i].image); }
    free(g_ovl);
    g_ovl = NULL;
    g_novl = g_ovl_last = 0;
    g_ovl_lo = g_ovl_hi = 0;
}

void native_detach(saturn_t *s)
{
    overlays_free();
    memset(g_bcache, 0, sizeof g_bcache);
    s->msh2.native_hook = NULL;
    s->ssh2.native_hook = NULL;
    s->msh2.native_run = NULL;
    s->ssh2.native_run = NULL;
    free(g_table);
    free(g_table_ver);
    g_table = NULL;
    g_table_ver = NULL;
}

const native_stats_t *native_stats(void) { return &g_stats; }
