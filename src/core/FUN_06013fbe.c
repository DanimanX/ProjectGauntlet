/* ROM 0x06013FBE  FUN_06013fbe  size=0xA0 */
// @func 0x06013FBE DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_06013fbe(undefined4 param_1)

{
  undefined4 uVar1;
  int iVar2;
  int iVar3;
  int iVar4;
  undefined1 auStack_28 [8];
  int iStack_20;
  int local_1c;
  int iStack_18;
  undefined1 uStack_14;
  undefined1 uStack_13;
  undefined1 uStack_12;
  undefined1 uStack_11;
  
  local_1c = (*(code *)PTR_FUN_06014028)();
  iVar4 = (int)DAT_06014018;
  local_1c = local_1c + DAT_06014016;
  uStack_12 = 0;
  uStack_11 = 0;
  uStack_14 = 0;
  uStack_13 = 0;
  iStack_18 = iVar4;
  uVar1 = (undefined4)FUN_06013d98();
  iVar2 = FUN_06013f70(uVar1,&local_1c,0);
  if (iVar2 == 0) {
    iVar4 = -1;
  }
  else {
    iVar3 = FUN_06013430(iVar2,1,param_1,iVar4);
    if (iVar3 == iVar4) {
      FUN_06013b7a(auStack_28);
      iVar4 = iStack_20;
      if ((iStack_20 == 0) &&
         (iVar3 = (*(code *)PTR_FUN_06014140)(param_1,PTR_DAT_0601413c,6), iVar3 != 0)) {
        iVar4 = -3;
      }
      FUN_06013100(iVar2);
    }
    else {
      iVar4 = -1;
    }
  }
  return iVar4;
}
