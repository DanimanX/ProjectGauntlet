/* ROM 0x06018216  FUN_06018216  size=0xDC */
// @func 0x06018216 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_06018216(int param_1, int param_2, int param_3)

{
  int *piVar1;
  undefined4 uVar2;
  int iVar3;
  int iVar4;
  int iVar5;
  undefined1 auStack_14 [8];
  
  piVar1 = DAT_060182a4;
  iVar3 = *DAT_060182a4;
  iVar5 = (int)DAT_060182a2;
  iVar4 = *(int *)(iVar3 + DAT_060182a0);
  if ((((param_1 == iVar5) || (param_1 == -2)) || ((-1 < param_1 && (param_1 < 0x18)))) &&
     (((-1 < param_2 && (param_2 < 0x18)) &&
      ((param_3 == iVar5 || ((param_3 == -2 || ((-1 < param_3 && (param_3 < 0x18)))))))))) {
    if (((param_1 == iVar5) || ((param_1 == -2 || (*(char *)(param_1 + iVar3 + 0x18) == '\x01'))))
       && (((param_3 == iVar5 || ((param_3 == -2 || (*(char *)(param_3 + iVar3 + 0x18) == '\x01'))))
           && (*(char *)(param_2 + iVar3) == '\x01')))) {
      if (iVar4 < 0x18) {
        if (*(int *)(iVar3 + DAT_0601838e) == 0) {
          *(undefined4 *)(iVar3 + DAT_0601838e) = 1;
        }
        iVar3 = (int)DAT_06018392;
        iVar5 = (int)DAT_06018390;
        iVar4 = (int)(short)((short)iVar4 * 0xc);
        *(int *)(*piVar1 + iVar5 + iVar4) = param_1;
        *(int *)(iVar5 + *piVar1 + iVar4 + 4) = param_2;
        *(int *)(iVar4 + iVar5 + *piVar1 + 8) = param_3;
        *(int *)(*piVar1 + iVar3) = *(int *)(*piVar1 + iVar3) + 1;
        FUN_06018da4(auStack_14);
        uVar2 = 0;
      }
      else {
        uVar2 = 0xfffffff8;
      }
    }
    else {
      uVar2 = 0xfffffff9;
    }
  }
  else {
    uVar2 = 0xfffffffa;
  }
  return uVar2;
}
