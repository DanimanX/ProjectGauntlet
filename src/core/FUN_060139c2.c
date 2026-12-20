/* ROM 0x060139C2  FUN_060139c2  size=0x68 */
// @func 0x060139C2 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_060139c2(int param_1, undefined4 param_2)

{
  int iVar1;
  uint local_14;
  undefined4 uStack_10;
  int iStack_c;
  
  uStack_10 = param_2;
  if (param_1 == 0) {
    iVar1 = FUN_06013e5c(0xfffffff5);
    return iVar1;
  }
  FUN_060132fa(param_1,0,0,0,&local_14);
  if ((local_14 & 0x40) != 0) {
    return -0x11;
  }
  iStack_c = *(int *)(param_1 + 0x68);
  *(undefined4 *)(param_1 + 0x68) = uStack_10;
  iVar1 = FUN_06013e5c(0);
  if (iVar1 < 0) {
    return iVar1;
  }
  return iStack_c;
}
