/* ROM 0x06014074  FUN_06014074  size=0x9C */
// @func 0x06014074 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_06014074(int *param_1)

{
  int iVar1;
  int iVar2;
  int iVar3;
  int local_10 [2];
  
  if ((*(uint *)(*DAT_06014144 + (int)DAT_0601412c) & 1) == 0) {
    iVar1 = -2;
  }
  else {
    iVar1 = FUN_06013fbe((int)DAT_0601412e + *DAT_06014144);
    if (iVar1 == 0) {
      iVar3 = *DAT_06014144 + (int)DAT_0601412e + (int)DAT_06014130;
      (*(code *)PTR_FUN_06014148)(param_1,iVar3 + 6,4);
      iVar2 = (int)DAT_06014132;
      iVar1 = *param_1;
      *param_1 = iVar1 + iVar2;
      if (iVar1 + iVar2 < (int)DAT_06014134) {
        iVar1 = -3;
      }
      else {
        (*(code *)PTR_FUN_06014148)(local_10,iVar3 + 0xe,4);
        if (local_10[0] < 1) {
          iVar1 = -3;
        }
        else {
          iVar2 = (int)DAT_06014136;
          iVar1 = (*(code *)PTR_FUN_0601414c)();
          param_1[1] = iVar1 * iVar2;
          *(undefined1 *)((int)param_1 + 10) = 0;
          *(char *)((int)param_1 + 0xb) = (char)DAT_06014138;
          iVar1 = 0;
          *(undefined1 *)(param_1 + 2) = 0;
          *(undefined1 *)((int)param_1 + 9) = 0;
        }
      }
    }
  }
  return iVar1;
}
