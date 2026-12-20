/* ROM 0x0601633E  FUN_0601633e  size=0x88 */
// @func 0x0601633E DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_0601633e(int param_1, undefined4 param_2)

{
  int *piVar1;
  int iVar2;
  int iVar3;
  undefined1 auStack_20 [4];
  undefined4 uStack_1c;
  
  iVar2 = DAT_060163d0;
  piVar1 = DAT_060163cc;
  *(undefined4 *)(*DAT_060163cc + (int)DAT_060163c6) = 0;
  uStack_1c = param_2;
  do {
    iVar3 = *(int *)(param_1 + 0xa0);
    if (((iVar3 == 0) || (iVar3 == 6)) || (iVar3 == 7)) break;
    FUN_060164b8(param_1,auStack_20);
    iVar3 = *(int *)(*piVar1 + (int)DAT_060163c6) + 1;
    *(int *)(*piVar1 + (int)DAT_060163c6) = iVar3;
  } while (iVar3 <= iVar2);
  if (*(int *)(param_1 + 0x78) != 0) {
    (*(code *)PTR_FUN_060163d4)(param_1,*(undefined4 *)(param_1 + 0x78),uStack_1c);
    *(int *)(param_1 + 0x88) = *(int *)(param_1 + 0x88) + *(int *)(*(int *)(param_1 + 0x78) + 0xc);
    *(undefined4 *)(param_1 + 0x78) = 0;
  }
  if (*(int *)(param_1 + 0x7c) != 0) {
    FUN_06016afc(param_1 + 0x6c,*(undefined4 *)(param_1 + 0x7c));
    *(undefined4 *)(param_1 + 0x7c) = 0;
  }
  *(undefined4 *)(param_1 + 0xa0) = 6;
  return;
}
