/* ROM 0x06014B48  FUN_06014b48  size=0xA */
// @func 0x06014B48 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_06014b48(int param_1)

{
  return *(undefined4 *)(DAT_06014b54 + param_1 * 4);
}
