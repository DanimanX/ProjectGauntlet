/* ROM 0x06014514  FUN_06014514  size=0x44 */
// @func 0x06014514 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_06014514(byte *param_1)

{
  int iVar1;
  undefined1 auStack_14 [12];
  
  iVar1 = FUN_06014558(auStack_14);
  if (iVar1 == 0) {
    (*(code *)PTR_FUN_0601462c)(auStack_14,param_1);
    if ((*param_1 == DAT_06014622) || ((*param_1 & 0x20) == 0)) {
      iVar1 = -8;
    }
  }
  return iVar1;
}
