/* ROM 0x06015A26  FUN_06015a26  size=0x54 */
// @func 0x06015A26 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_06015a26(int param_1, undefined4 param_2, int param_3)

{
  undefined *puVar1;
  int iVar2;
  int iVar3;
  
  puVar1 = PTR_FUN_06015bd4;
  iVar3 = 0;
  if (0 < param_3) {
    do {
      iVar2 = (*(code *)puVar1)(param_2,param_1 + 0xc,0xc);
      if (iVar2 == 0) {
        return iVar3;
      }
      if ((*(byte *)(param_1 + 0xb) & 1) != 0) {
        return -1;
      }
      iVar3 = iVar3 + 1;
      param_1 = param_1 + 0x18;
    } while (iVar3 < param_3);
  }
  return -1;
}
