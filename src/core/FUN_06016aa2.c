/* ROM 0x06016AA2  FUN_06016aa2  size=0xE */
// @func 0x06016AA2 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_06016aa2(int param_1)

{
  return *(int *)(param_1 + 4) * *(int *)(param_1 + 0x2c) - *(int *)(param_1 + 8);
}
