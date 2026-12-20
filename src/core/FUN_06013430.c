/* ROM 0x06013430  FUN_06013430  size=0x6E */
// @func 0x06013430 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_06013430(int param_1)

{
  int iVar1;
  int iVar2;
  int local_14;
  undefined1 auStack_10 [8];
  
  if (param_1 == 0) {
    iVar1 = FUN_06013e5c(0xfffffff5);
  }
  else {
    iVar1 = FUN_06013526(param_1);
    if (iVar1 == 0) {
      iVar2 = FUN_060139c2(param_1,DAT_0601361c);
      iVar1 = FUN_0601349e(param_1);
      if (iVar1 < 0) {
        local_14 = FUN_06013e5c();
      }
      else {
        FUN_06013730(param_1,auStack_10,&local_14);
        iVar1 = FUN_06013e5c(0);
        if (iVar1 < 0) {
          return iVar1;
        }
      }
      iVar1 = local_14;
      if (-1 < iVar2) {
        FUN_060139c2(param_1,iVar2);
        iVar1 = local_14;
      }
    }
  }
  return iVar1;
}
