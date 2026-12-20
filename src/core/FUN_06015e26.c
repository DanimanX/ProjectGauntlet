/* ROM 0x06015E26  FUN_06015e26  size=0x78 */
// @func 0x06015E26 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

char FUN_06015e26(undefined4 *param_1, int *param_2)

{
  char cVar1;
  int iVar2;
  
  cVar1 = FUN_06015d42();
  if (*param_2 == 0) {
    if ((cVar1 == '\0') && (iVar2 = param_1[3], param_1[3] = iVar2 + 1, iVar2 + 1 < (int)param_1[4])
       ) {
      iVar2 = (*(code *)PTR_FUN_06015f44)(*param_1,1,param_1[1],(int)DAT_06015f3e);
      if (iVar2 == DAT_06015f3e) {
        param_1[2] = 0;
        cVar1 = FUN_06015d42(param_1,param_2);
        if (*param_2 != 0) {
          cVar1 = '\0';
        }
      }
      else {
        if (iVar2 < 1) {
          *param_2 = iVar2;
        }
        else {
          *param_2 = -1;
        }
        cVar1 = '\0';
      }
    }
  }
  else {
    cVar1 = '\0';
  }
  return cVar1;
}
