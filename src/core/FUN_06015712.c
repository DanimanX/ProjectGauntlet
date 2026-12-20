/* ROM 0x06015712  FUN_06015712  size=0x1A */
// @func 0x06015712 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_06015712(u32 param_1)

{
  *(undefined1 *)((*DAT_060157dc + 2) * *DAT_060157d0 + *DAT_060157e0) = param_1;
  return;
}
