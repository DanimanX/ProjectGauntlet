/* ROM 0x06017594  FUN_06017594  size=0x8 */
// @func 0x06017594 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_06017594(int param_1)

{
  return *(int *)(param_1 + 0x20) + *(int *)(param_1 + 0x24);
}
