/* ROM 0x06018076  FUN_06018076  size=0x42 */
// @func 0x06018076 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_06018076(undefined4 param_1, int param_2)

{
  undefined1 auStack_10 [16];
  
  if (*(int *)(*DAT_060180ac + 0x38) != param_2) {
    return -9;
  }
  FUN_06017fee(auStack_10);
  if (*DAT_060180c0 != 0) {
    return *DAT_060180c0;
  }
  (*(code *)PTR_FUN_060181d4)(param_1);
  return 0;
}
