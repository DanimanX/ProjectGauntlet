/* ROM 0x060161D6  FUN_060161d6  size=0x1C */
// @func 0x060161D6 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_060161d6(undefined4 *param_1, undefined4 *param_2)

{
  *param_1 = *param_2;
  param_1[1] = param_2[1];
  *(undefined1 *)((int)param_1 + 10) = *(undefined1 *)((int)param_2 + 0x19);
  *(undefined1 *)((int)param_1 + 0xb) = *(undefined1 *)((int)param_2 + 9);
  *(undefined1 *)(param_1 + 2) = *(undefined1 *)((int)param_2 + 10);
  *(undefined1 *)((int)param_1 + 9) = *(undefined1 *)((int)param_2 + 0xb);
  return;
}
