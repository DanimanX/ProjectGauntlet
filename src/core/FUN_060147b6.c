/* ROM 0x060147B6  FUN_060147b6  size=0x42 */
// @func 0x060147B6 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_060147b6(uint *param_1)

{
  undefined4 uVar1;
  uint local_1c [2];
  undefined4 local_14;
  undefined4 uStack_10;
  
  uStack_10 = 0;
  local_14 = 0x6000000;
  uVar1 = (*(code *)PTR_FUN_06014804)(0,&local_14,local_1c);
  *param_1 = local_1c[0] & DAT_06014808;
  (*(code *)PTR_FUN_06014800)(0xfffffffd);
  return uVar1;
}
