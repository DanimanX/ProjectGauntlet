/* ROM 0x06016CE8  FUN_06016ce8  size=0x6A */
// @func 0x06016CE8 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_06016ce8(undefined4 *param_1, undefined4 *param_2, undefined4 *param_3, undefined4 *param_4, undefined4 *param_5, int *param_6, uint *param_7, uint *param_8)

{
  if (param_2 != (undefined4 *)0x0) {
    *param_2 = *param_1;
  }
  if (param_3 != (undefined4 *)0x0) {
    *param_3 = param_1[1];
  }
  if (param_7 != (uint *)0x0) {
    *param_7 = (uint)*(byte *)((int)param_1 + 0xe);
  }
  if (param_4 != (undefined4 *)0x0) {
    *param_4 = param_1[4];
  }
  if (param_5 != (undefined4 *)0x0) {
    *param_5 = param_1[5];
  }
  if (param_8 != (uint *)0x0) {
    *param_8 = (uint)*(byte *)((int)param_1 + 0xf);
  }
  if (param_6 != (int *)0x0) {
    if (((*(byte *)((int)param_1 + 0xf) & 8) == 0) || ((*(byte *)((int)param_1 + 0xf) & 0x10) == 0))
    {
      *param_6 = param_1[4] - param_1[6];
    }
    else {
      *param_6 = 0;
    }
  }
  return;
}
