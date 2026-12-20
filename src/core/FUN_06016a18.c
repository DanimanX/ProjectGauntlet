/* ROM 0x06016A18  FUN_06016a18  size=0x5C */
// @func 0x06016A18 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_06016a18(int param_1)

{
  undefined4 uVar1;
  undefined *puVar2;
  int iVar3;
  
  iVar3 = *(int *)(param_1 + 0x38);
  if (iVar3 == 0) {
    puVar2 = (undefined *)(DAT_06016ab0 & **(uint **)(param_1 + 0x10));
    if ((((uint)PTR_DAT_06016ab4 <= (uint)puVar2) && ((uint)puVar2 < (uint)DAT_06016ab8)) ||
       (((uint)DAT_06016abc <= (uint)puVar2 && ((uint)puVar2 < (uint)DAT_06016ac0)))) {
      iVar3 = 3;
    }
  }
  else if (iVar3 == 4) {
    if (*(int *)(*(int *)(param_1 + 0x10) + 0xc) < 0) {
      return 1;
    }
    return 0;
  }
                    /* WARNING: Could not emulate address calculation at 0x06016a6e */
                    /* WARNING: Treating indirect jump as call */
  uVar1 = (**(code **)(PTR_PTR_06016ad0 + (char)((char)iVar3 * '\f')))();
  return uVar1;
}
