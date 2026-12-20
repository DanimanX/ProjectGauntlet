/* ROM 0x06011690  FUN_06011690  size=0x66 */
// @func 0x06011690 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_06011690(undefined4 param_1, undefined4 param_2)

{
  undefined4 *puVar1;
  undefined4 *puVar2;
  undefined *puVar3;
  int iVar4;
  uint uVar5;
  
  *DAT_060118b8 = 0;
  iVar4 = (*(code *)PTR_FUN_060118c4)(DAT_060118c0,PTR_s_SEGA_SEGASATURN_060118bc,0x10);
  if (iVar4 == 0) {
    *DAT_060118b8 = DAT_060118c8;
  }
  puVar2 = DAT_060118d0;
  puVar1 = DAT_060118cc;
  *DAT_060118cc = 1;
  puVar1[2] = param_1;
  puVar1[1] = param_2;
  puVar3 = PTR_FUN_060118d4;
  *puVar2 = 0;
  uVar5 = (*(code *)puVar3)();
  if ((uVar5 & 0x20) != 0) {
    FUN_060116f6();
  }
  iVar4 = (*(code *)PTR_FUN_060118dc)(1,DAT_060118d8,DAT_060118cc);
  if (iVar4 < 3) {
    iVar4 = FUN_060116f6();
    return iVar4;
  }
  return iVar4;
}
