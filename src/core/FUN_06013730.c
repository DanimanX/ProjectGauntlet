/* ROM 0x06013730  FUN_06013730  size=0x62 */
// @func 0x06013730 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_06013730(int param_1, undefined4 *param_2, undefined4 *param_3)

{
  undefined4 uVar1;
  uint local_14;
  int iStack_10;
  
  if (param_1 == 0) {
    FUN_06013e5c(0xfffffff5);
  }
  else {
    iStack_10 = param_1 + 0x6c;
    *param_2 = *(undefined4 *)(param_1 + 4);
    FUN_060132fa(param_1,0,0,0,&local_14);
    if ((local_14 & 0x40) == 0) {
      if (*(int *)(param_1 + 4) == 2) {
        uVar1 = (*(code *)PTR_FUN_06013848)(param_1);
        *param_3 = uVar1;
      }
      else {
        *param_3 = *(undefined4 *)(iStack_10 + 8);
      }
    }
    else {
      *param_3 = 0;
    }
  }
  FUN_06013e5c(0);
  return;
}
