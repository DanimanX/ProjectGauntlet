/* ROM 0x060143D4  FUN_060143d4  size=0x32 */
// @func 0x060143D4 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_060143d4(int param_1)

{
  if (param_1 != 0) {
    FUN_06013f24(param_1);
    FUN_06013dca(param_1);
    (*(code *)PTR_FUN_060144c8)(param_1 + 0x28);
    return;
  }
  return;
}
