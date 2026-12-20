/* ROM 0x06017856  FUN_06017856  size=0x3C */
// @func 0x06017856 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_06017856(int param_1, undefined4 param_2, undefined4 param_3, undefined4 param_4)

{
  int iVar1;
  
  iVar1 = (*(code *)PTR_FUN_060178dc)
                    (*(undefined4 *)(param_1 + 0xc),*(undefined4 *)(param_1 + 0x1c),param_3,param_4,
                     param_1);
  if (iVar1 != 0) {
    return 0;
  }
  iVar1 = (*(code *)PTR_FUN_060178e0)();
  if (iVar1 != 0) {
    return 0;
  }
  return 1;
}
