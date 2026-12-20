/* ROM 0x06019B6E  FUN_06019b6e  size=0x12 */
// @func 0x06019B6E DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_06019b6e(int param_1)

{
  uint *puVar1;
  
  puVar1 = (uint *)(param_1 * 0x10 + -0x74);
  *puVar1 = *puVar1 | 1;
  return;
}
