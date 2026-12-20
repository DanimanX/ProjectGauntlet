/* ROM 0x06017E0E  FUN_06017e0e  size=0x4E */
// @func 0x06017E0E DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_06017e0e(undefined4 param_1, int param_2)

{
  undefined1 auStack_10 [16];
  
  if (*(int *)(*DAT_06017e54 + 0x38) != param_2) {
    return -9;
  }
  FUN_06017fee(auStack_10);
  if (*DAT_06017e58 != 0) {
    return *DAT_06017e58;
  }
  (*(code *)PTR_FUN_06017f90)(0xffffffeb);
  (*(code *)PTR_FUN_06017f94)(param_1);
  *DAT_06017f98 = 1;
  return 0;
}
