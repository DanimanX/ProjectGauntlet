/* ROM 0x06017250  FUN_06017250  size=0x12A */
// @func 0x06017250 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_06017250(int param_1, int *param_2, undefined4 *param_3)

{
  undefined *puVar1;
  int *piVar2;
  undefined4 uVar3;
  int iVar4;
  int iVar5;
  
  iVar4 = *(int *)(param_1 + 0x54) - *(int *)(param_1 + 0x58);
  *param_2 = iVar4;
  iVar5 = *(int *)(param_1 + 0x5c);
  if (iVar4 < iVar5) {
    iVar5 = iVar4;
  }
  *param_2 = iVar5;
  uVar3 = (*(code *)PTR_FUN_0601736c)(param_1 + 0x1c);
  iVar5 = FUN_0601703e(param_1,uVar3);
  piVar2 = DAT_06017370;
  iVar5 = *(int *)(param_1 + 4) + iVar5;
  if (*(int *)(param_1 + 0x4c) == 1) {
    iVar4 = (*(code *)PTR_FUN_06017378)(param_1,DAT_06017374,0);
    if (iVar4 < 0) {
      iVar4 = 0;
    }
    if ((0 < iVar4) && (iVar5 < *(int *)(*DAT_06017370 + (int)DAT_06017366))) {
      iVar4 = iVar4 - (*(int *)(*piVar2 + (int)DAT_06017366) - iVar5);
    }
  }
  else {
    iVar4 = 0;
  }
  puVar1 = PTR_FUN_0601736c;
  if (iVar4 < *param_2) {
    *param_2 = *param_2 - iVar4;
    *(int *)(param_1 + 0x44) = iVar5;
    iVar5 = (*(code *)puVar1)(param_1 + 0x1c);
    iVar5 = FUN_0601703e(param_1,*param_2 + iVar5);
    *(int *)(param_1 + 0x48) = iVar5 + *(int *)(param_1 + 4);
    if ((((*(int *)(param_1 + 0x44) < *(int *)(*piVar2 + (int)DAT_06017366)) ||
         (*(int *)(*piVar2 + (int)DAT_06017368) <= *(int *)(param_1 + 0x44))) ||
        (*(int *)(param_1 + 0x48) <= *(int *)(*piVar2 + (int)DAT_06017366))) ||
       (*(int *)(*piVar2 + (int)DAT_06017368) < *(int *)(param_1 + 0x48))) {
      uVar3 = 1;
    }
    else {
      *(undefined4 *)(*piVar2 + (int)DAT_06017366) = *(undefined4 *)(param_1 + 0x44);
      *param_3 = 1;
      uVar3 = 0;
    }
  }
  else {
    iVar4 = *(int *)(param_1 + 0x58) + *param_2;
    *(int *)(param_1 + 0x58) = iVar4;
    if (*(int *)(param_1 + 0x54) == iVar4) {
      iVar5 = (int)DAT_06017368;
      *param_3 = 4;
      *(undefined4 *)(*piVar2 + iVar5 + -4) = *(undefined4 *)(*piVar2 + iVar5);
    }
    else {
      iVar4 = (int)DAT_06017366;
      *param_3 = 2;
      *(int *)(*piVar2 + iVar4) = iVar5;
    }
    uVar3 = 0;
  }
  return uVar3;
}
