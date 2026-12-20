/* ROM 0x06018DA4  FUN_06018da4  size=0x16C */
// @func 0x06018DA4 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_06018da4(int *param_1)

{
  short sVar1;
  undefined *puVar2;
  int *piVar3;
  int iVar4;
  byte bVar6;
  int iVar5;
  int iVar7;
  int iVar8;
  int iVar9;
  
  piVar3 = (int *)DAT_06018e90;
  puVar2 = PTR_FUN_06018e8c;
  iVar8 = (int)DAT_06018e86;
  for (iVar9 = 0; iVar9 < *(int *)(*piVar3 + (int)DAT_06018e8a); iVar9 = iVar9 + 1) {
    sVar1 = (short)iVar9;
    bVar6 = *(int *)(*piVar3 + (int)DAT_06018e88 + (int)(short)(sVar1 * 0xc) + 4) != -2;
    iVar4 = iVar8;
    if ((bool)bVar6) {
      iVar4 = *(int *)(*piVar3 + (int)DAT_06018e88 + (int)(short)(sVar1 * 0xc) + 4);
    }
    iVar5 = iVar8;
    if (*(int *)(*piVar3 + (int)DAT_06018e88 + (int)(short)(sVar1 * 0xc) + 8) != -2) {
      bVar6 = bVar6 | 2;
      iVar5 = *(int *)(*piVar3 + (int)DAT_06018e88 + (int)(short)(sVar1 * 0xc) + 8);
    }
    iVar4 = (*(code *)puVar2)(*(undefined4 *)
                               (*piVar3 + (int)DAT_06018e88 + (int)(short)(sVar1 * 0xc)),bVar6,iVar4
                              ,iVar5);
    if (iVar4 != 0) break;
    FUN_06018fc0();
    *param_1 = *param_1 + 1;
  }
  if (iVar9 < *(int *)(*piVar3 + (int)DAT_06018e8a)) {
    iVar8 = 0;
    for (; iVar9 < *(int *)(*piVar3 + (int)DAT_06018ff4); iVar9 = iVar9 + 1) {
      iVar4 = (int)DAT_06018ff2;
      iVar5 = (int)(short)((short)iVar8 * 0xc);
      iVar7 = (int)(short)((short)iVar9 * 0xc);
      *(undefined4 *)(*piVar3 + iVar4 + iVar5) = *(undefined4 *)(iVar7 + *piVar3 + iVar4);
      *(undefined4 *)(*piVar3 + iVar4 + iVar5 + 4) = *(undefined4 *)(*piVar3 + iVar4 + iVar7 + 4);
      *(undefined4 *)(iVar5 + *piVar3 + iVar4 + 8) = *(undefined4 *)(iVar7 + *piVar3 + iVar4 + 8);
      iVar8 = iVar8 + 1;
    }
    *(int *)(*piVar3 + (int)DAT_06018ff4) = iVar8;
  }
  else {
    *(undefined4 *)(*piVar3 + (int)DAT_06018e8a) = 0;
  }
  iVar8 = FUN_06018f22(0x40);
  if ((iVar8 != 0) && (*(int *)(*piVar3 + (int)DAT_06018ff4) == 0)) {
    *(undefined4 *)(*piVar3 + (int)DAT_06018ff6) = 0;
  }
  return *(undefined4 *)((int)DAT_06018ff4 + *piVar3);
}
