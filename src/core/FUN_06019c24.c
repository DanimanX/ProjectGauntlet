/* ROM 0x06019C24  FUN_06019c24  size=0xAC */
// @func 0x06019C24 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

uint FUN_06019c24(uint param_1)

{
  undefined *puVar1;
  undefined4 uVar2;
  uint uVar3;
  undefined4 *puVar4;
  undefined *unaff_r12;
  undefined4 unaff_r14;
  uint in_sr;
  uint uVar5;
  
  uVar3 = in_sr & (int)DAT_06019d02 & 0xfff0ffe | 0xf0;
  uVar5 = uVar3 | param_1 == 0;
  if (((byte)uVar5 & 1) == 1) {
    unaff_r14 = 0x4b;
    unaff_r12 = PTR_LAB_06019d14;
  }
  else {
    uVar5 = uVar3 | param_1 == 1;
    if (((byte)uVar5 & 1) == 1) {
      unaff_r14 = 0x4a;
      unaff_r12 = PTR_LAB_06019d18;
    }
    else {
      uVar5 = uVar3 | param_1 == 2;
      if (((byte)uVar5 & 1) == 1) {
        unaff_r14 = 0x49;
        unaff_r12 = PTR_LAB_06019d1c;
      }
    }
  }
  puVar4 = (undefined4 *)(DAT_06019d20 + param_1 * 4);
  uVar2 = (*(code *)PTR_FUN_06019d24)(unaff_r14);
  *puVar4 = uVar2;
  puVar4 = (undefined4 *)(param_1 * 4 + DAT_06019d28);
  uVar2 = (*(code *)*DAT_06019d2c)(unaff_r14);
  puVar1 = PTR_FUN_06019d34;
  *puVar4 = uVar2;
  *(undefined1 *)(param_1 + DAT_06019d30) = 1;
  (*(code *)puVar1)(unaff_r14,unaff_r12);
  (*(code *)*DAT_06019d38)(unaff_r14,0);
  uVar3 = (uint)DAT_06019d02;
  *(int *)(param_1 * 0x20 + DAT_06019d3c) = (int)DAT_06019d04;
  return (in_sr >> 4 & 0xf) << 4 | (uVar5 & 0xfffffffe | (uint)((param_1 & 0x8000000) != 0)) & uVar3
  ;
}
