/* ROM 0x06014916  FUN_06014916  size=0x12 */
// @func 0x06014916 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_06014916(uint param_1)

{
  *DAT_06014a30 = *DAT_06014a30 | *DAT_06014a2c;
  FUN_06014928(param_1 | 1);
  return;
}
