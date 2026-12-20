/* ROM 0x0601840C  FUN_0601840c  size=0xB8 */
// @func 0x0601840C DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_0601840c(void)

{
  int *piVar1;
  int iVar2;
  int iVar3;
  int iVar4;
  int local_1c [2];
  
  piVar1 = DAT_060184a0;
  local_1c[0] = 0;
  iVar3 = *DAT_060184a0;
  iVar4 = 0;
  if ((*(int *)(iVar3 + 0x3c) == 0) ||
     (iVar2 = *(int *)(iVar3 + 0x3c) + -1, *(int *)(iVar3 + 0x3c) = iVar2, 0 < iVar2)) {
    FUN_06017fee(*piVar1 + 0x40);
    if (*DAT_060184a4 == 0) {
      iVar3 = FUN_06018f22((int)DAT_06018498);
      if ((iVar3 == 1) &&
         ((*(code *)PTR_FUN_060184a8)((int)DAT_0601849a), *(int *)(*piVar1 + 0x4c) != 0)) {
        (**(code **)(*piVar1 + 0x4c))(*(undefined4 *)(*piVar1 + 0x50));
      }
      for (iVar3 = 0; iVar3 < 8; iVar3 = iVar3 + 1) {
        iVar2 = FUN_060184d8(iVar3);
        if (iVar2 == 0) {
          iVar2 = FUN_06018550(iVar3,local_1c);
          if (iVar2 < 0) {
            return iVar2;
          }
          iVar4 = iVar4 + iVar2;
          if (0x1e < local_1c[0]) {
            return 1;
          }
        }
      }
      if (iVar4 < 1) {
        iVar3 = 0;
      }
      else {
        iVar3 = 1;
      }
    }
    else {
      iVar3 = 2;
    }
  }
  else {
    FUN_06018f48();
    iVar3 = 3;
  }
  return iVar3;
}
