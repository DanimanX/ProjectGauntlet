/* ROM 0x060184D8  FUN_060184d8  size=0x64 */
// @func 0x060184D8 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_060184d8(int param_1)

{
  int iVar1;
  
  if (param_1 == 0) {
    iVar1 = 0x58;
  }
  else if (param_1 == 1) {
    iVar1 = (int)DAT_0601853c;
  }
  else if (param_1 == 2) {
    iVar1 = (int)DAT_0601853e;
  }
  else if (param_1 == 3) {
    iVar1 = (int)DAT_06018540;
  }
  else if (param_1 == 4) {
    iVar1 = (int)DAT_06018542;
  }
  else if (param_1 == 5) {
    iVar1 = (int)DAT_06018544;
  }
  else if (param_1 == 6) {
    iVar1 = (int)DAT_06018546;
  }
  else {
    if (param_1 != 7) goto LAB_0601852e;
    iVar1 = (int)DAT_06018548;
  }
  param_1 = *(int *)(*DAT_0601854c + iVar1);
LAB_0601852e:
  if (param_1 != 0) {
    return 0;
  }
  return 1;
}
