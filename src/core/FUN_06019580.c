/* ROM 0x06019580  FUN_06019580  size=0x30 */
// @func 0x06019580 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_06019580(undefined4 param_1, undefined4 param_2)

{
  uint uVar1;
  undefined4 uVar2;
  
  uVar1 = (*(code *)PTR_FUN_0601968c)();
  if ((uVar1 & 0x40) == 0) {
    return 0xffffffff;
  }
  uVar2 = (*(code *)PTR_FUN_06019680)(0,param_1,param_2);
  return uVar2;
}
