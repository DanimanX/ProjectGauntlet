/* ROM 0x06014B28  FUN_06014b28  size=0x20 */
// @func 0x06014B28 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_06014b28(int param_1, undefined4 param_2)

{
  undefined4 *puVar1;
  undefined *puVar2;
  
  puVar2 = PTR_PTR_06014b5c;
  puVar1 = DAT_06014b58;
  *(undefined4 *)(param_1 * 4 + DAT_06014b54) = param_2;
                    /* WARNING: Could not recover jumptable at 0x06014b44. Too many branches */
                    /* WARNING: Treating indirect jump as call */
  (*(code *)*puVar1)(param_1,*(undefined4 *)(puVar2 + param_1 * 4));
  return;
}
