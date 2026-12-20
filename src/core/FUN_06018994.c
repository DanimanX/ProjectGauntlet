/* ROM 0x06018994  FUN_06018994  size=0xF8 */
// @func 0x06018994 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

bool FUN_06018994(int *param_1)

{
  bool bVar1;
  int *piVar2;
  int iVar3;
  
  piVar2 = DAT_06018a98;
  iVar3 = *DAT_06018a98;
  bVar1 = true;
  if (*(int *)(iVar3 + DAT_06018a8c) == 1) {
    if ((*(int *)(iVar3 + DAT_06018a8e) == 0) && (*(int *)(iVar3 + DAT_06018a90) == -1)) {
      iVar3 = (*(code *)PTR_FUN_06018a9c)(0,*(undefined4 *)(iVar3 + DAT_06018a92));
      if (iVar3 != 0) {
        return true;
      }
      FUN_06018fc0();
      iVar3 = (int)DAT_06018a8c;
      *param_1 = *param_1 + 1;
      *(undefined4 *)(*piVar2 + iVar3) = 4;
    }
    else if (*(int *)(iVar3 + DAT_06018a90) == 0) {
      bVar1 = false;
    }
    else {
      *(undefined4 *)(iVar3 + DAT_06018a8c) = 2;
    }
  }
  if (*(int *)((int)DAT_06018a8c + *piVar2) == 2) {
    iVar3 = (int)DAT_06018a90;
    iVar3 = (*(code *)PTR_FUN_06018aa0)
                      (*(undefined4 *)(*piVar2 + iVar3 + -8),*(undefined4 *)(*piVar2 + iVar3 + -4),
                       *(undefined4 *)(*piVar2 + iVar3));
    *param_1 = *param_1 + 1;
    if (iVar3 == 0) {
      *(undefined4 *)(*piVar2 + (int)DAT_06018a8c) = 3;
      FUN_06018fc0();
    }
  }
  if ((*(int *)((int)DAT_06018a8c + *piVar2) == 3) &&
     (iVar3 = FUN_06018f22((int)DAT_06018a94), iVar3 != 0)) {
    bVar1 = false;
  }
  if ((*(int *)((int)DAT_06018a8c + *piVar2) == 4) && (iVar3 = FUN_06018f22(0x40), iVar3 != 0)) {
    bVar1 = false;
  }
  if (!bVar1) {
    (*(code *)PTR_FUN_06018aa4)(0xfffffff7);
    *(undefined4 *)(*piVar2 + (int)DAT_06018a8c) = 0;
  }
  return bVar1;
}
