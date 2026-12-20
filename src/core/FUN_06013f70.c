/* ROM 0x06013F70  FUN_06013f70  size=0x4E */
// @func 0x06013F70 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_06013f70(int param_1, undefined4 param_2, undefined4 param_3)

{
  int iVar1;
  
  if (param_1 == 0) {
    return 0;
  }
  (*(code *)PTR_FUN_06014020)(param_1 + 0x6c);
  iVar1 = (*(code *)PTR_FUN_06014024)(param_1 + 0xc,param_2,param_3);
  if (iVar1 == 0) {
    return 0;
  }
  *(undefined4 *)(param_1 + 4) = 0;
  *(undefined4 *)(param_1 + 8) = 0;
  return param_1;
}
