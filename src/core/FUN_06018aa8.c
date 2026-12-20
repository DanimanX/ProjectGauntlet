/* ROM 0x06018AA8  FUN_06018aa8  size=0x10C */
// @func 0x06018AA8 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_06018aa8(int *param_1)

{
  int *piVar1;
  int iVar2;
  
  piVar1 = DAT_06018b84;
  iVar2 = *DAT_06018b84;
  if (*(int *)(iVar2 + DAT_06018b7c) == 1) {
    (*(code *)PTR_FUN_06018b88)(*(undefined4 *)(iVar2 + DAT_06018b80),DAT_06018b7e + iVar2);
    *param_1 = *param_1 + 1;
    FUN_06018fc0();
    iVar2 = (*(code *)PTR_FUN_06018b8c)(*(undefined4 *)(*piVar1 + (int)DAT_06018b80),0);
    if (iVar2 != 0) {
      return 1;
    }
    FUN_06018fc0();
    *param_1 = *param_1 + 1;
    *(undefined4 *)(*piVar1 + (int)DAT_06018b7c) = 2;
  }
  if (*(int *)((int)DAT_06018b7c + *piVar1) == 2) {
    iVar2 = (int)DAT_06018b80;
    iVar2 = (*(code *)PTR_FUN_06018b90)
                      (*(undefined4 *)(*piVar1 + iVar2 + 4),*(undefined4 *)(*piVar1 + iVar2 + 8),
                       *(undefined4 *)(*piVar1 + iVar2 + 0xc),*(undefined4 *)(*piVar1 + iVar2));
    if (iVar2 != 0) {
      return 1;
    }
    FUN_06018fc0();
    iVar2 = (int)DAT_06018b7c;
    *param_1 = *param_1 + 1;
    *(undefined4 *)(*piVar1 + iVar2) = 3;
  }
  if ((*(int *)((int)DAT_06018b7c + *piVar1) == 3) &&
     (iVar2 = FUN_06018f22((int)DAT_06018b82), iVar2 != 0)) {
    *(undefined4 *)(*piVar1 + (int)DAT_06018b7c) = 4;
  }
  if (*(int *)((int)DAT_06018b7c + *piVar1) == 4) {
    iVar2 = (*(code *)PTR_FUN_06018b8c)
                      (*(undefined4 *)(*piVar1 + DAT_06018b7e + -0x10),
                       *(undefined4 *)(*piVar1 + (int)DAT_06018b7e));
    if (iVar2 != 0) {
      return 1;
    }
    *param_1 = *param_1 + 1;
    *(undefined4 *)(*piVar1 + (int)DAT_06018c6a) = 5;
  }
  if ((*(int *)((int)DAT_06018c6a + *piVar1) == 5) && (iVar2 = FUN_06018f22(0x40), iVar2 == 1)) {
    *(undefined4 *)(*piVar1 + (int)DAT_06018c6a) = 0;
  }
  return *(undefined4 *)((int)DAT_06018c6a + *piVar1);
}
