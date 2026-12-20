/* ROM 0x0601476C  FUN_0601476c  size=0x4A */
// @func 0x0601476C DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_0601476c(int param_1)

{
  int iVar1;
  uint local_14;
  int iStack_10;
  undefined1 auStack_c [8];
  
  iVar1 = 2;
  if (param_1 == 1) {
    iVar1 = (int)DAT_060147f8;
  }
  iStack_10 = param_1;
  iVar1 = (*(code *)PTR_FUN_060147fc)(iVar1,&local_14);
  if (((iStack_10 == 1) && (iVar1 == 0)) && ((local_14 & 0x80) != 0)) {
    iVar1 = -4;
  }
  if (iVar1 != 0) {
    FUN_060147b6(auStack_c);
  }
  (*(code *)PTR_FUN_06014800)(0xfffffffd);
  return iVar1;
}
