/* ROM 0x06013CBC  FUN_06013cbc  size=0x7C */
// @func 0x06013CBC DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_06013cbc(int param_1)

{
  int *piVar1;
  int iVar2;
  int iVar3;
  undefined4 *puVar4;
  
  piVar1 = DAT_06013ddc;
  *(int *)*DAT_06013ddc = param_1;
  FUN_06013c7c();
  iVar2 = (int)DAT_06013dd0;
  *(undefined4 *)(*piVar1 + iVar2) = 0;
  iVar3 = *piVar1;
  *(undefined4 *)(iVar3 + iVar2 + 0x20) = 0;
  *(undefined4 *)(iVar3 + iVar2 + 0x14) = 0;
  iVar3 = *piVar1;
  *(undefined4 *)(iVar3 + iVar2 + 0x1c) = 0;
  *(undefined4 *)(iVar3 + iVar2 + 0x18) = 0;
  *(undefined4 *)(*piVar1 + iVar2 + 0x24) = 0;
  *(undefined4 *)(*piVar1 + iVar2 + 0x30) = 0;
  puVar4 = (undefined4 *)(*piVar1 + (int)DAT_06013dd2);
  iVar2 = 0;
  if (0 < param_1) {
    do {
      *puVar4 = 0;
      iVar2 = iVar2 + 1;
      puVar4 = (undefined4 *)((int)puVar4 + (int)DAT_06013dd4);
    } while (iVar2 < param_1);
  }
  iVar2 = (int)DAT_06013dd8;
  puVar4 = (undefined4 *)(*piVar1 + (int)DAT_06013dd6);
  *puVar4 = 0;
  puVar4[3] = 0;
  puVar4[2] = 0;
  puVar4[1] = 0;
  puVar4[4] = 0;
  puVar4 = (undefined4 *)(*piVar1 + iVar2);
  *puVar4 = 0;
  puVar4[3] = 0;
  puVar4[2] = 0;
  puVar4[1] = 0;
  puVar4[4] = 0;
  return;
}
