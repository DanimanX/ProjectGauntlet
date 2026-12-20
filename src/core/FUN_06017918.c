/* ROM 0x06017918  FUN_06017918  size=0x1BE */
// @func 0x06017918 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_06017918(int param_1, undefined4 param_2)

{
  bool bVar1;
  int *piVar2;
  undefined4 *puVar3;
  int *piVar4;
  undefined *puVar5;
  int iVar6;
  int iVar7;
  int iVar8;
  byte bVar9;
  int local_38;
  undefined4 uStack_34;
  byte local_30 [4];
  byte local_2c [16];
  
  piVar4 = (int *)DAT_060179ec;
  puVar3 = (undefined4 *)DAT_060179e8;
  piVar2 = (int *)DAT_060179e4;
  *DAT_060179e4 = param_1;
  *puVar3 = 0;
  puVar5 = PTR_FUN_060179f0;
  *piVar4 = 0;
  uStack_34 = param_2;
  (*(code *)puVar5)();
  FUN_060178f0(uStack_34);
  FUN_06017fee(local_2c);
  if (*piVar4 != 0) {
    return *piVar4;
  }
  if ((local_2c[0] & 0xf) == 9) {
    return -10;
  }
  (*(code *)PTR_FUN_060179f4)();
  iVar6 = (*(code *)PTR_FUN_060179f8)(0,0,4,0xf);
  puVar5 = PTR_FUN_060179fc;
  if (iVar6 != 0) {
    return -2;
  }
  iVar6 = 0;
  local_38 = 0;
  while (iVar7 = (*(code *)puVar5)(0,0xffffffff), iVar7 != 0) {
    if ((iVar7 != -1) || ((int)PTR_DAT_06017a00 < iVar6)) {
      return -2;
    }
    iVar6 = iVar6 + 1;
    local_38 = -1;
  }
  *(undefined **)(*piVar2 + 0x3c) = PTR_DAT_06017a00;
  local_38 = 0;
  while (iVar6 = (*(code *)PTR_FUN_06017a04)(0x40), puVar5 = PTR_FUN_06017a08, iVar6 == 0) {
    iVar6 = *(int *)(*piVar2 + 0x3c) + -1;
    *(int *)(*piVar2 + 0x3c) = iVar6;
    if (iVar6 == 0) {
      return -2;
    }
  }
  *(undefined4 *)(*piVar2 + 0x3c) = 0;
  (*(code *)puVar5)(0xffffffe7);
  iVar6 = (int)DAT_060179e0;
  iVar7 = 0;
  bVar1 = false;
  while( true ) {
    do {
      if (bVar1) {
        (*(code *)PTR_FUN_06017ae8)(&local_38);
        iVar7 = *DAT_06017aec;
        iVar6 = (int)DAT_06017adc;
        local_38 = (*(code *)PTR_FUN_06017af0)(iVar7 + iVar6);
        if (local_38 != 0) {
          return -2;
        }
        (*(code *)PTR_FUN_06017af4)(0,local_30);
        (*(code *)PTR_FUN_06017af4)(local_30[0],local_30);
        if ((DAT_06017af8 & *(uint *)(iVar7 + iVar6 + (local_30[0] - 1) * 4)) != 0) {
          local_38 = (*(code *)PTR_FUN_06017afc)(DAT_06017ade + -3);
          *(undefined **)(*piVar2 + 0x3c) = PTR_DAT_06017b00;
          do {
            iVar6 = (*(code *)PTR_FUN_06017cfc)(0x40);
            if (iVar6 != 0) {
              *(undefined4 *)(*piVar2 + 0x3c) = 0;
              FUN_06017fee(*piVar2 + 0x40);
              return *piVar4;
            }
            iVar6 = *(int *)(*piVar2 + 0x3c) + -1;
            *(int *)(*piVar2 + 0x3c) = iVar6;
          } while (iVar6 != 0);
          return -2;
        }
        return -0xf;
      }
      iVar8 = (*(code *)PTR_FUN_06017ae0)((int)DAT_06017ad8);
    } while (iVar8 == 0);
    (*(code *)PTR_FUN_06017ae4)(iVar6);
    iVar7 = iVar7 + 1;
    if (DAT_06017ada < iVar7) {
      return -2;
    }
    FUN_06017fee(local_2c);
    if (*piVar4 != 0) break;
    bVar9 = local_2c[0] & 0xf;
    if ((bVar9 == 1) || (bVar9 == 2)) {
      bVar1 = true;
    }
    else if (bVar9 == 9) {
      return -10;
    }
  }
  return *piVar4;
}
