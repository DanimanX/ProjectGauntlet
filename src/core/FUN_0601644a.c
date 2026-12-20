/* ROM 0x0601644A  FUN_0601644a  size=0x6E */
// @func 0x0601644A DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_0601644a(int param_1)

{
  if (*(int *)(param_1 + 0x84) < 1) {
    return 6;
  }
  if (*(int *)(param_1 + 0x9c) == 0) {
    return *(undefined4 *)(param_1 + 0xa0);
  }
  if (*(int *)(param_1 + 0xa0) == 0) {
    FUN_06016592(param_1);
    if (*(int *)(param_1 + 0x78) == 0) goto LAB_060164ae;
    *(undefined4 *)(param_1 + 0xa0) = 5;
  }
  else if (*(int *)(param_1 + 0xa0) != 5) goto LAB_060164ae;
  (*(code *)PTR_FUN_060165b4)(param_1,*(undefined4 *)(param_1 + 0x78),0xffffffff);
  *(int *)(param_1 + 0x88) = *(int *)(param_1 + 0x88) + *(int *)(*(int *)(param_1 + 0x78) + 0xc);
  *(undefined4 *)(param_1 + 0x78) = 0;
  if (*(int *)(param_1 + 0x88) < *(int *)(param_1 + 0x84)) {
    *(undefined4 *)(param_1 + 0xa0) = 0;
  }
  else {
    *(undefined4 *)(param_1 + 0xa0) = 6;
  }
LAB_060164ae:
  return *(undefined4 *)(param_1 + 0xa0);
}
