/* ROM 0x06014380  FUN_06014380  size=0x54 */
// @func 0x06014380 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

uint FUN_06014380(undefined4 *param_1, undefined4 *param_2, undefined4 *param_3, undefined4 *param_4, undefined4 *param_5, int *param_6, uint *param_7, uint *param_8)

{
  uint uVar1;
  
  if (param_2 != (undefined4 *)0x0) {
    *param_2 = *param_1;
  }
  if (param_3 != (undefined4 *)0x0) {
    *param_3 = param_1[1];
  }
  if (param_4 != (undefined4 *)0x0) {
    *param_4 = param_1[4];
  }
  if (param_5 != (undefined4 *)0x0) {
    *param_5 = param_1[5];
  }
  if (param_6 != (int *)0x0) {
    *param_6 = param_1[4] - param_1[6];
  }
  uVar1 = 0;
  if (param_7 != (uint *)0x0) {
    uVar1 = (uint)*(byte *)((int)param_1 + 0xe);
    *param_7 = uVar1;
  }
  if (param_8 != (uint *)0x0) {
    uVar1 = (uint)*(byte *)((int)param_1 + 0xf);
    *param_8 = uVar1;
  }
  return uVar1;
}
