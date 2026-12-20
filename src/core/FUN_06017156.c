/* ROM 0x06017156  FUN_06017156  size=0x2E */
// @func 0x06017156 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_06017156(uint param_1)

{
  int iVar1;
  
  if ((param_1 & 0x40) == 0) {
    if ((param_1 & 0x10) == 0) {
      iVar1 = (int)DAT_06017240;
    }
    else if ((param_1 & 8) == 0) {
      iVar1 = (int)DAT_0601723e;
    }
    else {
      iVar1 = 0;
    }
  }
  else {
    iVar1 = (int)DAT_06017162;
  }
  return iVar1;
}
