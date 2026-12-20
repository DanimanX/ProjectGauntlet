/* ROM 0x06014940  FUN_06014940  size=0xA */
// @func 0x06014940 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_06014940(u32 param_1)

{
  *DAT_06014a30 = *DAT_06014a30 | param_1;
  return;
}
