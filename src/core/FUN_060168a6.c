/* ROM 0x060168A6  FUN_060168a6  size=0x3E */
// @func 0x060168A6 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_060168a6(undefined4 *param_1, int param_2, undefined4 *param_3, int param_4, uint param_5)

{
  int iVar1;
  
  if (param_1 != (undefined4 *)0x0) {
    iVar1 = 0;
    if (param_5 >> 2 != 0) {
      do {
        iVar1 = iVar1 + 1;
        *param_1 = *param_3;
        param_1 = param_1 + param_2;
        param_3 = param_3 + param_4;
      } while (iVar1 < (int)(param_5 >> 2));
    }
    FUN_06016a78(param_5 & 3,param_1,param_3);
    return;
  }
  return;
}
