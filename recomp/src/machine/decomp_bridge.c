/* ProjectGauntlet recomp: gradual substitution bridge for portable decompiled C functions
 * from ../src/core/.
 *
 * Each entry in fh_decomp_overrides[] replaces the statically recompiled basic block at its
 * Saturn address with hand-ported C derived from the verified SHC 5.0r32 MATCHING
 * decompilation in ../src. Under `fhrun --verify`, every override is checked instruction-for-
 * instruction and cycle-for-cycle against the SH-2 interpreter (0 divergences). */
#include "native.h"
#include "sh2_ops.h"

/* src/core/FUN_06013dca.c (0x06013DCA, 6B, SHC MATCHING)
 *   void FUN_06013dca(u32 *p) { *p = 0; }
 * SH-2 retail: mov #0,r3; rts; mov.l r3,@r4 */
static void decomp_06013dca(sh2_t *c)
{
    c->r[3] = 0;
    c->bus.wr32(c->bus.ctx, c->r[4], 0);
    c->pc = c->pr;
    c->cycles += 4;
    sh2_native_ran = 2;
}

/* src/core/FUN_06014b48.c (0x06014B48, 10B, SHC MATCHING)
 *   u32 FUN_06014b48(u32 idx) { return ((u32 *)0x0601E438UL)[idx]; }
 * SH-2 retail: mov.l @(pc),r1; mov r4,r0; shll2 r0; rts; mov.l @(r0,r1),r0 */
static void decomp_06014b48(sh2_t *c)
{
    uint32_t base = c->bus.rd32(c->bus.ctx, 0x06014B54u);
    uint32_t off = c->r[4] << 2;
    c->r[1] = base;
    c->r[0] = c->bus.rd32(c->bus.ctx, base + off);
    c->pc = c->pr;
    c->cycles += 6;
    sh2_native_ran = 4;
}

/* src/core/FUN_06015a7a.c (0x06015A7A, 14B, SHC MATCHING)
 *   int FUN_06015a7a(int a, int b) { return a * 12 + b; }
 * SH-2 retail: mov r4,r0; mov r4,r3; shll r0; add r3,r0; shll2 r0; rts; add r5,r0 */
static void decomp_06015a7a(sh2_t *c)
{
    c->r[3] = c->r[4];
    c->r[0] = ((c->r[4] << 1) + c->r[4]) << 2;
    c->r[0] += c->r[5];
    c->pc = c->pr;
    c->cycles += 8;
    sh2_native_ran = 6;
}

/* src/core/FUN_06015a88.c (0x06015A88, 16B, SHC MATCHING)
 *   int FUN_06015a88(int a, int b) { return a * 24 + b; }
 * SH-2 retail: mov r4,r0; mov r4,r3; shll r0; add r3,r0; shll2 r0; shll r0; rts; add r5,r0 */
static void decomp_06015a88(sh2_t *c)
{
    c->r[3] = c->r[4];
    c->r[0] = (((c->r[4] << 1) + c->r[4]) << 3) + c->r[5];
    c->pc = c->pr;
    c->cycles += 9;
    sh2_native_ran = 7;
}

/* src/core/FUN_060162de.c (0x060162DE, 4B, SHC MATCHING)
 *   void FUN_060162de(u32 *s, u32 v) { s[11] = v; }
 * SH-2 retail: rts; mov.l r5,@(44,r4) */
static void decomp_060162de(sh2_t *c)
{
    c->bus.wr32(c->bus.ctx, c->r[4] + 44u, c->r[5]);
    c->pc = c->pr;
    c->cycles += 3;
    sh2_native_ran = 1;
}

const fh_native_block_t fh_decomp_overrides[] = {
    { 0x06013DCAu,  6, 2, decomp_06013dca },
    { 0x06014B48u, 10, 4, decomp_06014b48 },
    { 0x06015A7Au, 14, 6, decomp_06015a7a },
    { 0x06015A88u, 16, 7, decomp_06015a88 },
    { 0x060162DEu,  4, 1, decomp_060162de },
};

const int fh_decomp_override_count = (int)(sizeof fh_decomp_overrides / sizeof fh_decomp_overrides[0]);
