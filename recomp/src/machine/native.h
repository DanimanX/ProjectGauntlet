/* FireHearth recomp: dispatch to statically recompiled SH-2 code (phase 3).
 *
 * tools/sh2recomp.py translates the game's boot program, read from the user's own disc at
 * build time, into C: one function per basic block, each instruction a call with constant
 * opcode and PC into the interpreter's own instruction semantics (sh2_ops.h), which the
 * compiler specialises. Nothing derived from the game is stored in this repository.
 *
 * At run time the interpreter asks native_hook() before every instruction; a block runs when
 * its address is in the table and its bytes in RAM still equal the original program (overlays
 * that replace code fall back to the interpreter).
 *
 * Verify mode runs each block natively with a journal of every memory write, rolls the
 * machine back, runs the same instructions through the interpreter and compares CPU state and
 * memory. Blocks that touch MMIO cannot be replayed and are counted as unverified. */
#ifndef FH_NATIVE_H
#define FH_NATIVE_H

#include "saturn.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint32_t addr;              /* first instruction */
    uint16_t len;               /* bytes covered, including a final delay slot */
    uint16_t ninsn;             /* instructions executed by the block (a delay slot is part of its branch) */
    void (*fn)(sh2_t *c);
} fh_native_block_t;

/* Provided by the generated code (or by native_none.c when no disc was given at build time). */
extern const fh_native_block_t fh_native_blocks[];
extern const int fh_native_block_count;
extern const uint32_t fh_native_image_addr, fh_native_image_size, fh_native_image_crc;

/* Portable decompiled C overrides from ../src (decomp_bridge.c). */
extern const fh_native_block_t fh_decomp_overrides[];
extern const int fh_decomp_override_count;

/* Overlays (phase 7): disc files the game loads over a fixed area at run time (the stage
 * overlays OL00..OL15.BIN at 0x060D0000), recompiled the same way. A block runs only while
 * its bytes in RAM equal the file's. */
typedef struct {
    const char *file;           /* name in the disc's root directory */
    uint32_t addr, size, crc;   /* load address, size and CRC-32 of the file it was made from */
    const fh_native_block_t *blocks;
    int count;
} fh_native_overlay_t;
extern const fh_native_overlay_t fh_native_overlays[];
extern const int fh_native_overlay_count;

enum { NATIVE_OFF = 0, NATIVE_ON = 1, NATIVE_VERIFY = 2 };

typedef struct {
    uint64_t blocks, insns;         /* native blocks run, instructions they covered (both CPUs) */
    uint64_t slave_insns;           /* of which on the slave SH-2 */
    uint64_t overlay_insns;         /* of which in overlays */
    uint64_t stale;                 /* table hit, but the code in RAM had changed */
    uint64_t verified, unverified_io, divergent;
} native_stats_t;

/* Attach the native code to both SH-2s. Returns 0, or -1 (message in err) if there is no
 * native code for the loaded program. */
int native_attach(saturn_t *s, int mode, char *err, int errlen);
void native_detach(saturn_t *s);
/* The overlay file loaded over pc, or NULL (for profiling; reads the files on first use). */
const char *native_overlay_file(saturn_t *s, uint32_t pc);
const native_stats_t *native_stats(void);

#ifdef __cplusplus
}
#endif

#endif
