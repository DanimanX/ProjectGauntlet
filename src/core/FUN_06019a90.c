/* ROM 0x06019A90  FUN_06019a90  size=0xDE */
// @func 0x06019A90 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

uint FUN_06019a90(undefined4 *param_1, int param_2)

{
  uint uVar1;
  int iVar2;
  uint uVar3;
  uint uVar4;
  
  iVar2 = param_2 * 0x10;
  if ((param_1[9] & 1) == 1) {
    *(undefined4 *)(iVar2 + -0x80) = *param_1;
  }
  if ((param_1[9] & 2) == 2) {
    *(undefined4 *)(iVar2 + -0x7c) = param_1[1];
  }
  if ((param_1[9] & 4) == 4) {
    *(undefined4 *)(iVar2 + -0x78) = param_1[2];
  }
  uVar3 = *(uint *)(iVar2 + -0x74);
  if ((param_1[9] & 8) == 8) {
    uVar3 = uVar3 & DAT_06019bcc | param_1[3] << 0xe;
  }
  if ((param_1[9] & 0x10) == 0x10) {
    uVar3 = uVar3 & (int)DAT_06019bbe | param_1[4] << 0xc;
  }
  if ((param_1[9] & 0x20) == 0x20) {
    uVar3 = uVar3 & (int)DAT_06019bc0 | param_1[5];
  }
  if ((param_1[9] & 0x40) == 0x40) {
    uVar3 = uVar3 & (int)DAT_06019bc2 | param_1[6];
  }
  uVar1 = param_1[9] & 0x80;
  uVar4 = uVar3 & 0xffffffe7;
  if (uVar1 == (int)DAT_06019bc4) {
    uVar1 = 0xfffffffb;
    uVar4 = uVar3 & 0xffffffe3 | param_1[7];
  }
  if ((param_1[9] & (int)DAT_06019bc6) == (int)DAT_06019bc6) {
    uVar4 = uVar4 & 0xfffffffd;
  }
  *(uint *)(iVar2 + -0x74) = uVar4;
  if (((param_1[9] & (int)DAT_06019bc8) == (int)DAT_06019bc8) &&
     ((uVar1 = param_1[8], uVar1 == 1 || (uVar1 == 2)))) {
    *(char *)(param_2 + DAT_06019bca) = (char)param_1[8];
  }
  return uVar1;
}
