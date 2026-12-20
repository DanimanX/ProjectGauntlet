/* ROM 0x060162E2  FUN_060162e2  size=0x42 */
// @func 0x060162E2 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_060162e2(int param_1, undefined4 param_2)

{
  undefined *puVar1;
  int iVar2;
  int iVar3;
  
  *(undefined4 *)(param_1 + 0x18) = param_2;
  *(undefined4 *)(param_1 + 0x1c) = 0;
  iVar2 = *(int *)(param_1 + 0x34);
  if (iVar2 == 6) {
    *(undefined4 *)(param_1 + 0x34) = 0;
    puVar1 = PTR_FUN_060163c8;
    iVar2 = *(int *)(param_1 + 0x38);
    if (((iVar2 == 1) || (iVar2 == 2)) || (iVar2 == 3)) {
      iVar3 = 4;
      *(int *)(param_1 + 8) = *(int *)(param_1 + 8) + 3;
      iVar2 = (*(code *)puVar1)();
      *(int *)(param_1 + 8) = iVar2 * iVar3;
    }
  }
  return iVar2;
}
