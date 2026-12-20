/* ROM 0x06018550  FUN_06018550  size=0x5E */
// @func 0x06018550 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_06018550(int param_1, undefined4 param_2)

{
  int iVar1;
  
  if (param_1 == 0) {
    iVar1 = FUN_060185d6(param_2);
    return iVar1;
  }
  if (param_1 == 1) {
    iVar1 = FUN_06018750(param_2);
    return iVar1;
  }
  if (param_1 == 2) {
    iVar1 = FUN_060187b2(param_2);
    return iVar1;
  }
  if (param_1 == 3) {
    iVar1 = FUN_06018906(param_2);
    return iVar1;
  }
  if (param_1 == 4) {
    iVar1 = FUN_06018994(param_2);
    return iVar1;
  }
  if (param_1 == 5) {
    iVar1 = FUN_06018aa8(param_2);
    return iVar1;
  }
  if (param_1 == 6) {
    iVar1 = FUN_06018da4(param_2);
    return iVar1;
  }
  if (param_1 != 7) {
    return param_1;
  }
  iVar1 = FUN_06018bcc(param_2);
  return iVar1;
}
