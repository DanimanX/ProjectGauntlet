/* ROM 0x0601916C  FUN_0601916c  size=0x1E */
// @func 0x0601916C DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_0601916c(undefined1 *param_1, undefined1 *param_2)

{
  *param_2 = *param_1;
  param_2[4] = param_1[1];
  param_2[5] = param_1[2];
  param_2[6] = param_1[3];
  param_2[7] = param_1[4];
  *(uint *)(param_2 + 8) = *(uint *)(param_1 + 4) & DAT_060191b0;
  return;
}
