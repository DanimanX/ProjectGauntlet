/* ROM 0x060163D8  FUN_060163d8  size=0x72 */
// @func 0x060163D8 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_060163d8(int param_1, undefined4 param_2)

{
  int iVar1;
  int iVar2;
  int iVar3;
  
  iVar2 = *(int *)(param_1 + 0xa4);
  if (((iVar2 == 0) || (iVar2 == 1)) || (iVar2 == 2)) {
    if (*(int *)(param_1 + 0xa0) == 0) {
      iVar2 = 1;
    }
    else {
      iVar2 = 2;
    }
  }
  else {
    iVar2 = 1;
  }
  iVar1 = 0;
  iVar3 = 0;
  if (iVar2 != 0) {
    do {
      iVar1 = FUN_060164b8(param_1,param_2);
      if (iVar1 == 7) {
        return 7;
      }
      if ((iVar1 != 0) && (iVar1 != 6)) {
        return iVar1;
      }
      iVar3 = iVar3 + 1;
    } while (iVar3 < iVar2);
  }
  return iVar1;
}
