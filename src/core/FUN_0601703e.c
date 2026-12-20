/* ROM 0x0601703E  FUN_0601703e  size=0x38 */
// @func 0x0601703E DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_0601703e(int param_1, int param_2)

{
  int iVar1;
  int extraout_r3;
  
  if (*(char *)(param_1 + 0xc) == '\0') {
    return param_2;
  }
  (*(code *)PTR_FUN_06017164)(param_1,param_2,*(undefined1 *)(param_1 + 0xc));
  iVar1 = (*(code *)PTR_FUN_06017168)();
  return iVar1 + extraout_r3;
}
