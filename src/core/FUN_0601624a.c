/* ROM 0x0601624A  FUN_0601624a  size=0x1C */
// @func 0x0601624A DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_0601624a(undefined4 param_1, int param_2)

{
                    /* WARNING: Could not recover jumptable at 0x06016262. Too many branches */
                    /* WARNING: Treating indirect jump as call */
  (**(code **)(PTR_PTR_06016294 + *(int *)(param_2 + 0x1c) * 0x10))(param_1,param_2 + 0x1c);
  return;
}
