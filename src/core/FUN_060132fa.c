/* ROM 0x060132FA  FUN_060132fa  size=0x6C */
// @func 0x060132FA DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_060132fa(int param_1, undefined4 param_2, undefined4 param_3, int *param_4, uint *param_5)

{
  int local_1c;
  int iStack_18;
  int *piStack_14;
  undefined4 uStack_10;
  int iStack_c;
  
  piStack_14 = param_4;
  uStack_10 = param_3;
  if (param_1 == 0) {
    FUN_06013e5c(0xfffffff5);
  }
  else {
    iStack_c = param_1 + 0xc;
    (*(code *)PTR_FUN_06013420)(iStack_c,param_2,0,0,&local_1c,&iStack_18,param_3,param_5);
    if (param_5 != (uint *)0x0) {
      *param_5 = *param_5 & 0xfffffff9;
    }
    if (piStack_14 != (int *)0x0) {
      *piStack_14 = (local_1c + -1) * 0x800 + iStack_18;
    }
  }
  FUN_06013e5c(0);
  return;
}
