/* ROM 0x06019BB0  FUN_06019bb0  size=0xE */
// @func 0x06019BB0 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

uint FUN_06019bb0(int param_1)

{
  return *(uint *)(param_1 * 0x10 + -0x74) & 2;
}
