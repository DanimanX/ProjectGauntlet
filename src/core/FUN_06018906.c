/* ROM 0x06018906  FUN_06018906  size=0x72 */
// @func 0x06018906 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_06018906(int *param_1)

{
  int *piVar1;
  int iVar2;
  undefined4 uVar3;
  int iVar4;
  
  piVar1 = DAT_06018988;
  iVar4 = *DAT_06018988;
  if (*(int *)(iVar4 + DAT_0601897c) == 1) {
    iVar2 = (int)DAT_0601897e;
    iVar4 = (*(code *)PTR_FUN_0601898c)
                      (*(undefined4 *)(iVar4 + iVar2 + -8),*(undefined4 *)(iVar4 + iVar2 + -4),
                       *(undefined4 *)(iVar4 + iVar2));
    if (iVar4 != 0) {
      return 1;
    }
    FUN_06018fc0();
    iVar4 = (int)DAT_0601897c;
    *param_1 = *param_1 + 1;
    *(undefined4 *)(*piVar1 + iVar4) = 2;
  }
  if ((*(int *)((int)DAT_0601897c + *piVar1) == 2) &&
     (iVar4 = (*(code *)PTR_FUN_06018990)(0), iVar4 == 0)) {
    *(undefined4 *)(*piVar1 + (int)DAT_0601897c) = 0;
    uVar3 = 0;
  }
  else {
    uVar3 = 1;
  }
  return uVar3;
}
