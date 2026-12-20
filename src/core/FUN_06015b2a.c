/* ROM 0x06015B2A  FUN_06015b2a  size=0x68 */
// @func 0x06015B2A DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_06015b2a(undefined4 param_1, int param_2, int param_3, undefined4 param_4)

{
  int iVar1;
  int iVar2;
  undefined1 auStack_40 [8];
  char cStack_38;
  undefined1 auStack_24 [24];
  
  FUN_06015c4c(auStack_24,param_1,param_3,param_4,param_1);
  iVar2 = 0;
  for (; 0 < param_3; param_3 = param_3 + -1) {
    iVar1 = FUN_06015ea6(auStack_24,auStack_40);
    if (iVar1 != 0) {
      return iVar1;
    }
    if (cStack_38 == '\0') break;
    FUN_060161d6(param_2,auStack_40);
    param_2 = param_2 + 0xc;
    iVar2 = iVar2 + 1;
  }
  *(byte *)(param_2 + -1) = *(byte *)(param_2 + -1) | 1;
  return iVar2;
}
