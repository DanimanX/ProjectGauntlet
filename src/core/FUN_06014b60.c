/* ROM 0x06014B60  FUN_06014b60  size=0x18A */
// @func 0x06014B60 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_06014b60(u32 param_1, u32 param_2, undefined4 param_3, int param_4, u32 param_5)

{
  char cVar1;
  undefined4 *puVar2;
  undefined1 *puVar3;
  undefined1 *puVar4;
  char *pcVar5;
  byte *pbVar6;
  ushort *puVar7;
  int *piVar8;
  int *piVar9;
  int iVar10;
  int *piVar11;
  undefined1 uVar12;
  undefined1 *puVar13;
  uint in_sr;
  int iVar14;
  
  puVar2 = (undefined4 *)DAT_06014c1c;
  puVar13 = (undefined1 *)DAT_06014c18;
  *DAT_06014c14 = 0;
  *puVar13 = 0;
  *puVar2 = 0;
  puVar13 = (undefined1 *)DAT_06014c20;
  *DAT_06014c20 = 0;
  puVar13[1] = 0;
  puVar4 = (undefined1 *)DAT_06014c28;
  puVar3 = (undefined1 *)DAT_06014c24;
  uVar12 = (undefined1)DAT_06014c0e;
  puVar13[2] = uVar12;
  *puVar3 = 0;
  *puVar4 = 0;
  pcVar5 = (char *)DAT_06014c30;
  *DAT_06014c2c = 0;
  puVar3[4] = 0;
  *pcVar5 = param_1;
  puVar3 = (undefined1 *)DAT_06014c34;
  cVar1 = *pcVar5;
  if (cVar1 == '\0') {
    *puVar13 = 1;
    puVar13[1] = 0;
    *puVar3 = 0;
    (*(code *)PTR_FUN_06014c3c)(0x47,PTR_LAB_06014c38,param_3,param_4,(in_sr & 0xf0) >> 4);
    (*(code *)*DAT_06014c40)((int)DAT_06014c12,0);
    *DAT_06014c44 = 0;
    FUN_06015626();
    return;
  }
  if (cVar1 == '\x01') {
    *puVar13 = 0;
    puVar13[1] = 8;
  }
  else if (cVar1 == '\x02') {
    *puVar13 = 1;
    puVar3 = (undefined1 *)DAT_06014d54;
    puVar13[1] = 8;
    *puVar3 = 0;
  }
  puVar3 = (undefined1 *)DAT_06014d60;
  puVar7 = (ushort *)DAT_06014d5c;
  pbVar6 = (byte *)DAT_06014d58;
  *DAT_06014d58 = (byte)param_3;
  *puVar7 = param_2;
  piVar8 = (int *)DAT_06014d64;
  *puVar3 = param_5;
  *piVar8 = param_4;
  *DAT_06014d68 = 0;
  if (0xf < *pbVar6) {
    puVar13[1] = puVar13[1] | 0x50;
  }
  piVar9 = (int *)DAT_06014d74;
  iVar14 = DAT_06014d6c;
  *DAT_06014d70 = DAT_06014d6c;
  piVar11 = (int *)DAT_06014d7c;
  iVar10 = DAT_06014d78;
  *piVar9 = iVar14 + 7;
  *piVar11 = iVar10;
  piVar9 = (int *)DAT_06014d80;
  puVar13 = (undefined1 *)(iVar10 + 4);
  *DAT_06014d80 = (int)puVar13;
  *puVar13 = uVar12;
  *(undefined1 *)(*piVar9 + 1) = 0;
  *(undefined1 *)(*piVar9 + 2) = uVar12;
  *(undefined1 *)(*piVar9 + 3) = 0;
  *DAT_06014d84 = *piVar8;
  piVar9 = (int *)DAT_06014d8c;
  iVar14 = (*pbVar6 + 2) * (uint)*DAT_06014d5c;
  *DAT_06014d88 = *piVar8 + iVar14;
  puVar13 = (undefined1 *)DAT_06014d90;
  *piVar9 = iVar14 * 2 + *piVar8;
  *puVar13 = 0;
  FUN_060155d2();
  (*(code *)PTR_FUN_06014d98)(0x47,PTR_LAB_06014d94);
  (*(code *)*DAT_06014d9c)((int)DAT_06014d52,0);
  *DAT_06014da0 = 0;
  FUN_06015626();
  return;
}
