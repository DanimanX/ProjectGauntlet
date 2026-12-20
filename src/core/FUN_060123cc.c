/* ROM 0x060123CC  FUN_060123cc  size=0x36 */
// @func 0x060123CC DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_060123cc(int param_1, undefined4 param_2, undefined4 param_3, undefined4 param_4)

{
  undefined4 in_r0;
  undefined4 in_r1;
  undefined4 in_r2;
  undefined4 in_r3;
  undefined4 unaff_r8;
  undefined4 unaff_r9;
  undefined4 unaff_r10;
  undefined4 unaff_r11;
  undefined4 unaff_r12;
  undefined4 unaff_r13;
  undefined4 unaff_r14;
  undefined4 in_mach;
  undefined4 in_macl;
  undefined4 in_pr;
  
  *(BADSPACEBASE **)param_1 = register0x0000003c;
  *(undefined4 *)(param_1 + 4) = unaff_r14;
  *(undefined4 *)(param_1 + 8) = in_pr;
  *(undefined4 *)(param_1 + 0xc) = unaff_r13;
  *(undefined4 *)(param_1 + 0x10) = unaff_r12;
  *(undefined4 *)(param_1 + 0x14) = unaff_r11;
  *(undefined4 *)(param_1 + 0x18) = unaff_r10;
  *(undefined4 *)(param_1 + 0x1c) = unaff_r9;
  *(undefined4 *)(param_1 + 0x20) = unaff_r8;
  *(undefined4 *)(param_1 + 0x24) = param_4;
  *(undefined4 *)(param_1 + 0x28) = param_3;
  *(undefined4 *)(param_1 + 0x2c) = param_2;
  *(int *)(param_1 + 0x30) = param_1;
  *(undefined4 *)(param_1 + 0x34) = in_r3;
  *(undefined4 *)(param_1 + 0x38) = in_r2;
  *(undefined4 *)(param_1 + 0x3c) = in_r1;
  *(undefined4 *)(param_1 + 0x40) = in_r0;
  *(undefined4 *)(param_1 + 0x44) = in_mach;
  *(undefined4 *)(param_1 + 0x48) = in_macl;
  return 0;
}
