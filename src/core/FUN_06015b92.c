/* ROM 0x06015B92  FUN_06015b92  size=0x96 */
// @func 0x06015B92 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_06015b92(undefined4 param_1, int param_2, int param_3, undefined4 param_4)

{
  undefined *puVar1;
  int iVar2;
  int iVar3;
  undefined1 auStack_48 [8];
  char cStack_40;
  undefined1 auStack_3c [16];
  undefined1 auStack_2c [24];
  
  FUN_06015c4c(auStack_2c,param_1,param_3,param_4,param_1);
  puVar1 = PTR_FUN_06015bec;
  iVar3 = 0;
  for (; 0 < param_3; param_3 = param_3 + -1) {
    iVar2 = FUN_06015ea6(auStack_2c,auStack_48);
    if (iVar2 != 0) {
      return iVar2;
    }
    if (cStack_40 == '\0') break;
    if ((iVar3 < 3) ||
       (iVar2 = (*(code *)PTR_FUN_06015cd8)(param_2 + -0xc,auStack_3c,0xc), iVar2 != 0)) {
      FUN_060161d6(param_2,auStack_48);
      (*(code *)puVar1)(param_2 + 0xc,auStack_3c,0xc);
    }
    param_2 = param_2 + 0x18;
    iVar3 = iVar3 + 1;
  }
  *(byte *)(param_2 + -0xd) = *(byte *)(param_2 + -0xd) | 1;
  return iVar3;
}
