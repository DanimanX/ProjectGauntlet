/* FireHearth recomp: Hitachi SH-2 (SH7604) interpreter.
 *
 * Used for code that is not (yet) native and as the reference for --verify. The CPU sees the
 * Saturn bus through callbacks; on-chip modules that games rely on are modelled here (FRT,
 * DIVU, INTC, cache data array, DMAC registers as storage). Opcodes 0xFFnn, which SH-2 does not
 * define, are HLE traps: the host gets a callback with n (used for the BIOS services). */
#ifndef FH_SH2_H
#define FH_SH2_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct sh2 sh2_t;

typedef struct {
    uint8_t (*rd8)(void *ctx, uint32_t a);
    uint16_t (*rd16)(void *ctx, uint32_t a);
    uint32_t (*rd32)(void *ctx, uint32_t a);
    void (*wr8)(void *ctx, uint32_t a, uint8_t v);
    void (*wr16)(void *ctx, uint32_t a, uint16_t v);
    void (*wr32)(void *ctx, uint32_t a, uint32_t v);
    /* Instruction fetch fast path: host pointer to big-endian memory holding a, or NULL. */
    const uint8_t *(*fetch_ptr)(void *ctx, uint32_t a);
    /* HLE trap 0xFFnn. Returns nonzero if it changed the PC itself; otherwise the CPU does rts. */
    int (*hle)(void *ctx, sh2_t *cpu, int n);
    /* External interrupt acknowledge: returns the vector for the level being accepted. */
    int (*irq_ack)(void *ctx, sh2_t *cpu, int level);
    void *ctx;
} sh2_bus_t;

#define SH2_T 0x001u
#define SH2_S 0x002u
#define SH2_Q 0x100u
#define SH2_M 0x200u

struct sh2 {
    uint32_t r[16];
    uint32_t sr, gbr, vbr, mach, macl, pr, pc;
    int64_t cycles;             /* executed cycles (monotonic) */
    int sleeping;
    int irl;                    /* external interrupt level (0 = none) driven by the SCU */
    int is_slave;
    const char *name;
    sh2_bus_t bus;

    /* On-chip modules (0xFFFFFE00..0xFFFFFFFF). */
    uint32_t dma_irq;           /* DMAC channels with a pending end interrupt */
    uint8_t onchip[512];        /* register file storage for anything not modelled */
    uint8_t cache_data[4096];   /* 0xC0000000: cache data array usable as RAM */
    /* FRT */
    uint16_t frc, ocra, ocrb, icr;
    uint8_t ftcsr, tier, tcr, tocr;
    int64_t frc_base_cycles;    /* cycles at which frc was last synchronised */
    /* DIVU */
    uint32_t dvsr, dvdnt, dvcr, vcrdiv, dvdnth, dvdntl;
    /* INTC */
    uint16_t ipra, iprb, vcra, vcrb, vcrc, vcrd, vcrwdt, icr_intc;

    /* Fast direct WRAM pointers (NULL when bus journaling / --verify is active). */
    uint8_t *wram_hi;
    uint8_t *wram_lo;
    uint32_t *wram_hi_gen;
    int slice_dirty;            /* nonzero if any write or MMIO/onchip access occurred */

    /* Native code (phase 3): called before each interpreted instruction; returns nonzero if it
     * ran a recompiled block starting at pc. NULL = pure interpreter. */
    int (*native_hook)(sh2_t *c);
    /* Fast native slice loop: runs blocks directly until c->cycles >= until or fallback needed. */
    int (*native_run)(sh2_t *c, int64_t until);
    /* Block-entry profile: one byte per halfword of [entry_base, entry_base + entry_len),
     * set when execution arrives at that address other than by falling through. */
    uint8_t *entry_map;
    uint32_t entry_base, entry_len;

    uint64_t interp_insns;      /* instructions executed by the interpreter loop */
    /* Optional: called with the PC of every instruction the interpreter runs (fhrun --interp-map). */
    void (*interp_probe)(void *ctx, uint32_t pc);
    void *interp_probe_ctx;
    uint32_t last_pc;           /* for diagnostics */
    int trace;                  /* print every instruction (debug) */
    int illegal;                /* set when an undefined opcode was hit */
};

void sh2_init(sh2_t *c, const sh2_bus_t *bus, int is_slave);
/* Power-on reset: PC and R15 from the vector table at VBR=0. */
void sh2_reset(sh2_t *c);
/* Run until c->cycles >= until (or the CPU sleeps). */
void sh2_run(sh2_t *c, int64_t until);
/* Spin-wait and Z-sort fast paths shared by the native slice loop and the interpreter. */
int sh2_check_idle(sh2_t *c, uint32_t pc0, int64_t until);
int sh2_check_zsort_fastpath(sh2_t *c, uint32_t pc, int64_t until);

/* Native blocks stop where the interpreter would: after an instruction that reaches the end of
 * the slice being run (sh2_slice_until) or that may have changed what interrupt is pending
 * (sh2_irq_dirty: SR written, SCU interrupt level, on-chip interrupt sources). sh2_native_ran
 * is how many instructions of the block ran. */
extern int64_t sh2_slice_until;
extern int sh2_irq_dirty;
extern int sh2_native_ran;
/* Execute exactly one instruction (and its delay slot). */
void sh2_step(sh2_t *c);
/* Raise an exception/interrupt with the given vector and new interrupt mask level. */
void sh2_exception(sh2_t *c, int vector, int level);
/* FRT input capture (MINIT/SINIT write from the other CPU). */
void sh2_frt_input_capture(sh2_t *c);

/* On-chip register access (also used by the bus for 0xFFFFFE00+). */
uint32_t sh2_onchip_read(sh2_t *c, uint32_t a, int size);
void sh2_onchip_write(sh2_t *c, uint32_t a, uint32_t v, int size);

/* Disassembly of one opcode (debugging). */
void sh2_disasm(uint32_t pc, uint16_t op, char *out, int n);

#ifdef __cplusplus
}
#endif
#endif
