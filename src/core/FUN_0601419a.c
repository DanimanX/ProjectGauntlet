/* ROM 0x0601419A  FUN_0601419a  size=0x98 */
// @func 0x0601419A DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_0601419a(int param_1)

{
  int *piVar1;
  undefined4 uVar2;
  int iVar3;
  int iVar4;
  int iVar5;
  
  piVar1 = DAT_06014258;
  if (*(int *)(param_1 + 0x5c) == 4) {
    uVar2 = *(undefined4 *)(param_1 + 0x5c);
  }
  else {
    iVar5 = *(int *)(*DAT_06014258 + (int)DAT_06014252);
    if ((iVar5 == 0) || (iVar5 == param_1)) {
      iVar5 = (**(code **)(*(int *)(param_1 + 0x28) * 0x10 + *DAT_06014258 + 4))(param_1 + 0xc);
      if (iVar5 == 1) {
        *(int *)(*piVar1 + (int)DAT_06014252) = param_1;
      }
      else if ((iVar5 == 4) && (*(int *)(*piVar1 + (int)DAT_06014252) == param_1)) {
        iVar3 = (int)DAT_06014252;
        *(undefined4 *)(*piVar1 + iVar3) = 0;
        iVar4 = *piVar1;
        *(undefined4 *)(iVar4 + iVar3 + 8) = 0;
        *(undefined4 *)(iVar4 + iVar3 + 4) = 0;
      }
      *(int *)(param_1 + 0x5c) = iVar5;
      uVar2 = FUN_0601445c(param_1);
      return uVar2;
    }
    uVar2 = 7;
  }
  return uVar2;
}
