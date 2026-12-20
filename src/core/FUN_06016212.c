/* ROM 0x06016212  FUN_06016212  size=0x1A */
// @func 0x06016212 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_06016212(int param_1)

{
                    /* WARNING: Could not recover jumptable at 0x06016228. Too many branches */
                    /* WARNING: Treating indirect jump as call */
  (**(code **)(PTR_PTR_06016288 + *(int *)(param_1 + 0x28) * 0x10))
            (param_1 + 0xc,PTR_DAT_0601628c,0);
  return;
}
