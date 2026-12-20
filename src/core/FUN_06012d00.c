/* ROM 0x06012D00  FUN_06012d00  size=0xCA */
// @func 0x06012D00 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_06012d00(int param_1, uint param_2, int *param_3)

{
  int iVar1;
  int iVar2;
  
  *DAT_06012dd0 = 0;
  if ((param_1 < 1) || (0x18 < param_1)) {
    iVar1 = -5;
  }
  else if ((param_2 & 3) == 0) {
    if ((param_3 == (int *)0x0) ||
       ((((*param_3 == 0 || (*param_3 == 1)) && (1 < param_3[1])) && (param_3[2] != 0)))) {
      (*(code *)*DAT_06012dd4)((int)DAT_06012dca,0);
      *DAT_06012dd8 = param_2;
      (*(code *)PTR_FUN_06012ddc)(param_1);
      iVar1 = (*(code *)PTR_FUN_06012de0)(param_3 == (int *)0x0);
      if (iVar1 == 0) {
        if ((*(uint *)((int)DAT_06012dcc + *DAT_06012dd8) & 1) == 0) {
          iVar1 = (*(code *)PTR_FUN_06012de4)(0xfffffffe);
          return iVar1;
        }
        iVar1 = FUN_06013bdc(param_3);
        if (-1 < iVar1) {
          iVar2 = (*(code *)PTR_FUN_06012de4)(0);
          if (-1 < iVar2) {
            return iVar1;
          }
          return iVar2;
        }
      }
      iVar1 = (*(code *)PTR_FUN_06012de4)(iVar1);
      return iVar1;
    }
    iVar1 = -4;
  }
  else {
    iVar1 = -0x15;
  }
  return iVar1;
}
