/* ROM 0x06016266  FUN_06016266  size=0x1E */
// @func 0x06016266 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_06016266(int param_1)

{
                    /* WARNING: Could not recover jumptable at 0x06016280. Too many branches */
                    /* WARNING: Treating indirect jump as call */
  (**(code **)(PTR_PTR_06016298 + *(int *)(param_1 + 0x28) * 0x10))(param_1 + 0xc);
  return;
}
