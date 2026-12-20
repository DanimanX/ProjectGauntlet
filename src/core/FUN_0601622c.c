/* ROM 0x0601622C  FUN_0601622c  size=0x1E */
// @func 0x0601622C DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_0601622c(int param_1)

{
                    /* WARNING: Could not recover jumptable at 0x06016246. Too many branches */
                    /* WARNING: Treating indirect jump as call */
  (**(code **)(PTR_PTR_06016290 + *(int *)(param_1 + 0x28) * 0x10))(param_1 + 0xc);
  return;
}
