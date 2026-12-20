/* ROM 0x06012E74  FUN_06012e74  size=0x44 */
// @func 0x06012E74 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_06012e74(int param_1)

{
  undefined4 uVar1;
  int iVar2;
  
  iVar2 = *DAT_06012ee0 + (int)DAT_06012edc;
  if (param_1 == 0) {
    if (*(int *)(iVar2 + 8) != 0) {
      (*(code *)PTR_FUN_06012ee4)(0xfffffff9);
      return;
    }
    *(undefined4 *)(iVar2 + 8) = 0;
    *(undefined4 *)(iVar2 + 0xc) = 0;
    *(undefined4 *)(iVar2 + 4) = 0;
  }
  else {
    (*(code *)PTR_FUN_06012ef0)();
    uVar1 = FUN_06013d38();
    *(undefined4 *)(iVar2 + 0xc) = uVar1;
  }
  (*(code *)PTR_FUN_06012ee4)(0);
  return;
}
