/* ROM 0x06018F22  FUN_06018f22  size=0x26 */
// @func 0x06018F22 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_06018f22(uint param_1)

{
  uint uVar1;
  
  uVar1 = (*(code *)PTR_FUN_06018ffc)();
  if ((uVar1 & param_1) != 0) {
    return 1;
  }
  return 0;
}
