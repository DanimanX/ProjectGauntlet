/* ROM 0x060159C0  FUN_060159c0  size=0x66 */
// @func 0x060159C0 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_060159c0(int param_1, int *param_2, undefined4 param_3)

{
  int iVar1;
  uint local_14;
  undefined4 uStack_10;
  
  uStack_10 = param_3;
  if (param_1 != 0) {
    (*(code *)PTR_FUN_06015bcc)(param_1,0,0,0,&local_14);
    if ((local_14 & 0x80) == 0) {
      return -6;
    }
    iVar1 = (*(code *)PTR_FUN_06015bd0)(param_1,uStack_10);
    if (iVar1 != 0) {
      return iVar1;
    }
  }
  if (*param_2 == 0) {
    iVar1 = FUN_06015b2a(param_1,param_2[2],param_2[1]);
  }
  else {
    iVar1 = FUN_06015b92(param_1,param_2[2],param_2[1]);
  }
  return iVar1;
}
