/* ROM 0x060137BC  FUN_060137bc  size=0xBC */
// @func 0x060137BC DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_060137bc(int param_1)

{
  int iVar1;
  undefined1 auStack_c [8];
  
  if (param_1 == 0) {
    iVar1 = FUN_06013e5c(0xfffffff5);
    return iVar1;
  }
  if (*(int *)(param_1 + 8) != 0) {
    if ((*DAT_06013850 == 1) && ((*(code *)PTR_FUN_06013854)(param_1,auStack_c), *DAT_06013850 == 1)
       ) {
      return *(int *)(param_1 + 8);
    }
    if (*(int *)(param_1 + 8) == -1) {
      iVar1 = FUN_06013792(param_1);
      return iVar1;
    }
    iVar1 = FUN_0601419a(param_1);
    if (iVar1 < 0) {
      return iVar1;
    }
    if ((*(int *)(param_1 + 0x5c) != 0) && (iVar1 = FUN_06014232(param_1), iVar1 == 6)) {
      iVar1 = FUN_0601419a(param_1);
      if (iVar1 < 0) {
        return iVar1;
      }
      iVar1 = FUN_0601440e(param_1);
      if (iVar1 != 0) {
        *(undefined4 *)(param_1 + 4) = 0;
        *(undefined4 *)(param_1 + 8) = 0;
        FUN_06013f24(param_1);
      }
    }
  }
  iVar1 = FUN_06013e5c(0);
  if (iVar1 < 0) {
    return iVar1;
  }
  return *(int *)(param_1 + 8);
}
