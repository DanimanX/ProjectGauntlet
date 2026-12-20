/* ROM 0x060164B8  FUN_060164b8  size=0xDA */
// @func 0x060164B8 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_060164b8(int param_1, undefined4 *param_2)

{
  int iVar1;
  undefined4 uVar2;
  int iVar3;
  
  iVar3 = param_1 + 0x6c;
  uVar2 = 0;
  if (*(int *)(param_1 + 0x84) < 1) {
    *param_2 = 0;
    return 6;
  }
  if (*(int *)(param_1 + 0x9c) == 0) {
    *param_2 = 0;
    return *(undefined4 *)(param_1 + 0xa0);
  }
  iVar1 = *(int *)(param_1 + 0xa0);
  if (iVar1 == 0) {
    FUN_06016592(param_1);
    if (*(int *)(param_1 + 0x78) == 0) goto LAB_06016580;
    *(undefined4 *)(param_1 + 0xa0) = 1;
LAB_06016514:
    FUN_0601660e(iVar3);
    if (*(int *)(param_1 + 0x7c) == 0) goto LAB_06016580;
    *(undefined4 *)(param_1 + 0xa0) = 2;
LAB_06016522:
    iVar1 = FUN_06016904(iVar3);
    if (iVar1 == 0) goto LAB_06016580;
    *(undefined4 *)(param_1 + 0xa0) = 3;
LAB_0601652e:
    iVar1 = FUN_06016956(param_1);
    if (iVar1 == 0) goto LAB_06016580;
    *(undefined4 *)(param_1 + 0xa0) = 4;
LAB_0601653a:
    iVar1 = FUN_06016a18(iVar3);
    if (0 < iVar1) goto LAB_06016580;
    uVar2 = 1;
    *(undefined4 *)(param_1 + 0xa0) = 5;
  }
  else {
    if (iVar1 == 1) goto LAB_06016514;
    if (iVar1 == 2) goto LAB_06016522;
    if (iVar1 == 3) goto LAB_0601652e;
    if (iVar1 == 4) goto LAB_0601653a;
    if (iVar1 != 5) goto LAB_06016580;
  }
  if (*(int *)(param_1 + 0x8c) == *(int *)(*(int *)(param_1 + 0x78) + 8)) {
    (*(code *)PTR_FUN_060165b4)(param_1,*(undefined4 *)(param_1 + 0x78),0xffffffff);
    *(int *)(param_1 + 0x88) = *(int *)(param_1 + 0x88) + *(int *)(*(int *)(param_1 + 0x78) + 0xc);
    *(undefined4 *)(param_1 + 0x78) = 0;
  }
  FUN_06016afc(iVar3,*(undefined4 *)(param_1 + 0x7c));
  *(undefined4 *)(param_1 + 0x7c) = 0;
  if (*(int *)(param_1 + 0x88) < *(int *)(param_1 + 0x84)) {
    *(undefined4 *)(param_1 + 0xa0) = 0;
  }
  else {
    *(undefined4 *)(param_1 + 0xa0) = 6;
  }
LAB_06016580:
  *param_2 = uVar2;
  return *(undefined4 *)(param_1 + 0xa0);
}
