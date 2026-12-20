/* ROM 0x06017484  FUN_06017484  size=0x96 */
// @func 0x06017484 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_06017484(int param_1, undefined4 param_2, int *param_3)

{
  int iVar1;
  int local_28;
  int iStack_24;
  int iStack_20;
  int iStack_1c;
  int iStack_18;
  undefined4 uStack_14;
  
  iStack_18 = param_1;
  uStack_14 = param_2;
  iVar1 = (*(code *)PTR_FUN_060174d8)
                    (*(undefined4 *)(param_1 + 0x20),*(undefined4 *)(param_1 + 0x40),param_2,
                     &local_28,param_3);
  if (iVar1 == 0) {
    iVar1 = (*(code *)PTR_FUN_060176d0)();
    if (iVar1 == 0) {
      if (param_3 != (int *)0x0) {
        (*(code *)PTR_FUN_060176d4)(iStack_18,0,0,&iStack_20,&iStack_1c,&iStack_24,0,0);
        iVar1 = FUN_06017594(param_1 + 0x1c);
        if (((iStack_1c <= iVar1 + local_28) && (iStack_24 != 0)) && (0 < local_28)) {
          *param_3 = *param_3 - (iStack_20 - iStack_24);
        }
      }
    }
    else {
      local_28 = 0;
    }
  }
  else {
    local_28 = 0;
  }
  return local_28;
}
