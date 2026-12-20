/* ROM 0x06019008  FUN_06019008  size=0x1C */
// @func 0x06019008 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_06019008(void)

{
  uint uVar1;
  
  uVar1 = (*(code *)PTR_FUN_060190a8)();
  if (((int)DAT_060190a0 & uVar1) != 0) {
    return 1;
  }
  return 0;
}
