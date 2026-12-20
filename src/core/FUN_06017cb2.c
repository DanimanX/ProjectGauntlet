/* ROM 0x06017CB2  FUN_06017cb2  size=0x1E */
// @func 0x06017CB2 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_06017cb2(int param_1)

{
  if (*(int *)(*DAT_06017d00 + 0x30) == 0) {
    return 0;
  }
  if (*(int *)(*DAT_06017d00 + 0x38) == param_1) {
    return 1;
  }
  return 0;
}
