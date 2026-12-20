/* ROM 0x060162DE  FUN_060162de  size=0x4 */
// @func 0x060162DE DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_060162de(int param_1, undefined4 param_2)

{
  *(undefined4 *)(param_1 + 0x2c) = param_2;
  return;
}
