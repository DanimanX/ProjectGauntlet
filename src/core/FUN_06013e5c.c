/* ROM 0x06013E5C  FUN_06013e5c  size=0x50 */
// @func 0x06013E5C DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_06013e5c(int param_1)

{
  int iVar1;
  int *piVar2;
  
  iVar1 = *DAT_06013eec;
  if (iVar1 == -0x10) {
    param_1 = -0x19;
  }
  else if (iVar1 == -0xe) {
    param_1 = -2;
  }
  else if (iVar1 == -0xd) {
    param_1 = -0x17;
  }
  piVar2 = (int *)(*DAT_06013ee4 + (int)DAT_06013ee0);
  piVar2[2] = param_1;
  if ((param_1 != 0) && (*piVar2 != 0)) {
    (*(code *)*piVar2)(piVar2[1],param_1);
  }
  return param_1;
}
