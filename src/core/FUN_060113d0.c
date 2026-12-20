/* ROM 0x060113D0  FUN_060113d0  size=0x56 */
// @func 0x060113D0 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_060113d0(void)

{
  undefined *puVar1;
  undefined1 *puVar2;
  uint uVar3;
  int iVar4;
  
  puVar1 = PTR_FUN_060114f0;
  *DAT_060114ec = 0;
  uVar3 = (*(code *)puVar1)();
  if ((uVar3 & 0x20) != 0) {
    FUN_06011654();
  }
  iVar4 = (*(code *)PTR_FUN_060114f4)(0,0,5,0xf);
  if (iVar4 != 0) {
    FUN_06011654();
  }
  iVar4 = (*(code *)PTR_FUN_060114fc)(DAT_060114f8);
  if (iVar4 != 0) {
    FUN_06011654();
  }
  puVar2 = DAT_06011504;
  *DAT_06011500 = 0;
  *puVar2 = 0;
  puVar2 = DAT_0601150c;
  *DAT_06011508 = 0;
  *puVar2 = 1;
  return;
}
