/* ROM 0x06016B20  FUN_06016b20  size=0xC */
// @func 0x06016B20 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_06016b20(undefined4 *param_1, undefined4 param_2, undefined4 param_3, undefined4 param_4)

{
  *param_1 = param_2;
  param_1[1] = param_3;
  param_1[0xb] = param_4;
  param_1[2] = 0;
  return;
}
