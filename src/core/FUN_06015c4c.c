/* ROM 0x06015C4C  FUN_06015c4c  size=0x1E */
// @func 0x06015C4C DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_06015c4c(int *param_1, int param_2)

{
  *param_1 = param_2;
  param_1[1] = (int)DAT_06015cd4 + *DAT_06015cdc;
  param_1[2] = -1;
  param_1[4] = *(int *)(param_2 + 0x20);
  param_1[3] = 0;
  return;
}
