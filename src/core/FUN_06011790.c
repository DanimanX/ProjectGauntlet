/* ROM 0x06011790  FUN_06011790  size=0x88 */
// @func 0x06011790 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_06011790(undefined4 param_1, undefined4 param_2)

{
  undefined *puVar1;
  undefined *puVar2;
  uint uVar3;
  int iVar4;
  int iVar5;
  
  (*(code *)PTR_FUN_060118e8)(DAT_060118e4,param_1,0x10);
  uVar3 = (*(code *)PTR_FUN_060118d4)();
  if ((uVar3 & 0x20) != 0) {
    FUN_060116f6();
  }
  iVar4 = (*(code *)PTR_FUN_060118ec)(DAT_060118e4);
  if (-1 < iVar4) {
    (*(code *)PTR_FUN_060118f0)();
    puVar2 = PTR_FUN_06011900;
    puVar1 = PTR_FUN_060118fc;
    uVar3 = 0;
    do {
      iVar5 = (*(code *)puVar2)(iVar4,0,param_2,0xffffffff);
      if (-1 < iVar5) {
        (*(code *)puVar1)();
        return iVar5;
      }
      uVar3 = uVar3 + 1;
    } while (uVar3 < 0x10);
  }
  iVar4 = FUN_060116f6();
  return iVar4;
}
