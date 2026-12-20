/* ROM 0x06013DE8  FUN_06013de8  size=0x74 */
// @func 0x06013DE8 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_06013de8(int param_1, undefined4 param_2)

{
  int *piVar1;
  undefined *puVar2;
  int iVar3;
  
  puVar2 = PTR_FUN_06013ee8;
  piVar1 = DAT_06013ee4;
  if (*(int *)(*DAT_06013ee4 + (int)DAT_06013edc) == param_1) {
    *(undefined4 *)(*DAT_06013ee4 + (int)DAT_06013edc) = 0;
    (*(code *)puVar2)(param_1,0xffffffff);
  }
  iVar3 = *(int *)(param_1 + 0x28);
  if ((*(int *)(*piVar1 + (int)DAT_06013ede) == param_1) ||
     ((iVar3 != 0 && (*(int *)(*piVar1 + (int)DAT_06013ede) == 0)))) {
    *(undefined4 *)(*piVar1 + (int)DAT_06013ede) = 0;
    (**(code **)(iVar3 * 0x10 + *piVar1 + 8))(param_1 + 0xc,param_2);
    *(undefined4 *)(param_1 + 0x5c) = 0;
    *(undefined4 *)(param_1 + 100) = 0;
  }
  return;
}
