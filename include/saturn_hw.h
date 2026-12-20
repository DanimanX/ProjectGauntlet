/*
 * saturn_hw.h — Sega Saturn physical memory map and register bases
 *
 * Target: Hitachi SH7604 (SH-2) pair, big-endian. Addresses are physical
 * 29-bit addresses as seen by the SH-2; the 0x20000000 region is a
 * cache-through mirror of 0x00000000-0x1FFFFFFF.
 *
 * Scope: this header only carries what the decompilation needs to name
 * MMIO and memory blocks. Register *field* definitions are added per
 * driver as they are recovered from the binary, never guessed.
 *
 * Offsets marked (verify) are the commonly documented ones but have not
 * been cross-checked against the Sega Saturn hardware manual yet.
 */
#ifndef FIREHEARTH_SATURN_HW_H
#define FIREHEARTH_SATURN_HW_H

#include "sh2.h"

/* ------------------------------------------------------------------ */
/* Address translation                                                */
/* ------------------------------------------------------------------ */

#define SAT_CACHE_THROUGH 0x20000000u          /* OR into a physical address */
#define SAT_PHYS(addr)    ((u32)(addr) & 0x1FFFFFFFu)
#define SAT_CACHED(addr)  (SAT_PHYS(addr) | SAT_CACHE_THROUGH)

/* ------------------------------------------------------------------ */
/* Memory blocks                                                      */
/* ------------------------------------------------------------------ */

#define BIOS_ROM_BASE        0x00000000u
#define BIOS_ROM_SIZE        0x00080000u       /* 512 KB */

#define SMPC_BASE            0x00100000u       /* system manager registers */

#define LOW_WORK_RAM_BASE    0x00200000u
#define LOW_WORK_RAM_SIZE    0x00100000u       /* 1 MB, 16-bit bus */

#define CD_BLOCK_BASE        0x05800000u

#define SCSP_SOUND_RAM_BASE  0x05A00000u
#define SCSP_SOUND_RAM_SIZE  0x00080000u       /* 512 KB */
#define SCSP_REGS_BASE       0x05B00000u

#define VDP1_VRAM_BASE       0x05C00000u
#define VDP1_VRAM_SIZE       0x00080000u       /* 512 KB */
#define VDP1_FB_BASE         0x05C80000u
#define VDP1_FB_SIZE         0x00040000u       /* 256 KB (2 x 128 KB) */
#define VDP1_REGS_BASE       0x05D00000u

#define VDP2_VRAM_BASE       0x05E00000u
#define VDP2_VRAM_SIZE       0x00080000u       /* 512 KB */
#define VDP2_COLOR_RAM_BASE  0x05F00000u
#define VDP2_REGS_BASE       0x05F80000u

#define SCU_REGS_BASE        0x05FE0000u

#define HIGH_WORK_RAM_BASE   0x06000000u
#define HIGH_WORK_RAM_SIZE   0x00100000u       /* 1 MB, 32-bit bus */

#define LOAD_ADDR_1ST_READ   0x06004000u       /* IP bootstrap load address */

/* ------------------------------------------------------------------ */
/* VDP1 registers (16-bit, word-addressed)                            */
/* ------------------------------------------------------------------ */

#define VDP1_REG(off)        (*(volatile u16 *)(VDP1_REGS_BASE + (off)))
#define VDP1_TVMR            0x00u             /* (verify) */
#define VDP1_FBCR            0x02u
#define VDP1_PTMR            0x04u
#define VDP1_EWDR            0x06u
#define VDP1_EDSR            0x08u
#define VDP1_LOPR            0x0Au
#define VDP1_COPR            0x0Cu
#define VDP1_MODR            0x0Eu

/* ------------------------------------------------------------------ */
/* VDP2 registers (16-bit, word-addressed)                            */
/* ------------------------------------------------------------------ */

#define VDP2_REG(off)        (*(volatile u16 *)(VDP2_REGS_BASE + (off)))
#define VDP2_TVMD            0x00u             /* (verify) */
#define VDP2_EXTEN           0x02u
#define VDP2_TVSTAT          0x04u
#define VDP2_VRSIZE          0x06u
#define VDP2_HCNT            0x08u
#define VDP2_VCNT            0x0Au
#define VDP2_HSCR            0x0Cu
#define VDP2_VSCR            0x0Eu

/* ------------------------------------------------------------------ */
/* SCU registers (32-bit)                                             */
/* ------------------------------------------------------------------ */

#define SCU_REG(off)         (*(volatile u32 *)(SCU_REGS_BASE + (off)))
#define SCU_D0R              0x00u             /* (verify) */
#define SCU_D0W              0x04u
#define SCU_D0C              0x08u
#define SCU_D0AD             0x0Cu
#define SCU_D0EN             0x10u
#define SCU_D0MD             0x14u
#define SCU_IMS              0xA0u
#define SCU_IST              0xA4u
#define SCU_AIACK            0xA8u
#define SCU_ASR0             0xB0u
#define SCU_ASR1             0xB4u
#define SCU_AREF             0xB8u
#define SCU_RSEL             0xC4u
#define SCU_VER              0xC8u

#endif /* FIREHEARTH_SATURN_HW_H */
