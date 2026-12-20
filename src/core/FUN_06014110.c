/* ROM 0x06014110  FUN_06014110  size=0x66 */
// @func 0x06014110 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_06014110(undefined4 param_1)

{
  int iVar1;
  undefined4 uVar2;
  int iVar3;
  undefined1 auStack_18 [4];
  undefined4 uStack_14;
  
  iVar1 = FUN_06014074(auStack_18);
  if (iVar1 == 0) {
    uVar2 = (undefined4)FUN_06013d98();
    iVar3 = FUN_06013f70(uVar2,auStack_18,0);
  }
  else {
    iVar3 = 0;
  }
  if ((((*(uint *)((int)DAT_06014250 + *DAT_06014258) & 1) == 0) || (iVar3 != 0)) &&
     (iVar1 = (*(code *)PTR_FUN_0601425c)(iVar3,param_1,uStack_14), iVar3 != 0)) {
    (*(code *)PTR_FUN_06014260)(iVar3);
  }
  return iVar1;
}
