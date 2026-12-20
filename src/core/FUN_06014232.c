/* ROM 0x06014232  FUN_06014232  size=0x90 */
// @func 0x06014232 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_06014232(int param_1)

{
  int *piVar1;
  int iVar2;
  uint local_14;
  undefined1 auStack_10 [8];
  
  piVar1 = DAT_06014258;
  if ((*(int *)(*DAT_06014258 + (int)DAT_06014254) == param_1) ||
     (*(int *)(*DAT_06014258 + (int)DAT_06014254) == 0)) {
    FUN_060132fa(param_1,0,0,0,&local_14);
    if ((local_14 & 0x40) == 0) {
      iVar2 = (*(code *)PTR_FUN_06014368)(param_1 + 0x6c);
      if (iVar2 == 0) {
        iVar2 = (*(code *)PTR_FUN_0601436c)(param_1);
      }
      else {
        iVar2 = (*(code *)PTR_FUN_06014370)(param_1,auStack_10);
      }
      if (iVar2 == 6) {
        if (*(int *)(*piVar1 + (int)DAT_06014366) == param_1) {
          *(undefined4 *)(*piVar1 + (int)DAT_06014366) = 0;
        }
      }
      else if (*(int *)(*piVar1 + (int)DAT_06014366) == 0) {
        *(int *)(*piVar1 + (int)DAT_06014366) = param_1;
      }
    }
    else {
      iVar2 = 6;
    }
  }
  else {
    iVar2 = 1;
  }
  return iVar2;
}
