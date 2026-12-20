/* ROM 0x0601954C  FUN_0601954c  size=0x34 */
// @func 0x0601954C DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_0601954c(uint *param_1)

{
  undefined4 uVar1;
  uint local_18 [2];
  undefined4 local_10;
  undefined4 uStack_c;
  
  uStack_c = 0;
  local_10 = 0x53000000;
  uVar1 = FUN_06019580(&local_10,local_18);
  *param_1 = local_18[0] & DAT_06019688;
  return uVar1;
}
