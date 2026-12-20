/* ROM 0x060146C2  FUN_060146c2  size=0x6A */
// @func 0x060146C2 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_060146c2(uint param_1, u32 param_2, u32 param_3, u32 param_4)

{
  int iVar1;
  undefined2 local_14;
  undefined2 uStack_12;
  uint uStack_10;
  
  local_14 = CONCAT22(CONCAT11(4,(char)param_1),param_2);
  uStack_10 = (uint)CONCAT11(param_3,param_4);
  if (((int)DAT_0601474c & param_1) == 1) {
    (*(code *)PTR_FUN_0601475c)((int)DAT_0601474e);
    (*(code *)PTR_FUN_06014760)(0x41);
    iVar1 = (*(code *)PTR_FUN_06014764)(0x40,&local_14);
    if (iVar1 == 0) {
      (*(code *)PTR_FUN_06014768)();
    }
  }
  else {
    iVar1 = (*(code *)PTR_FUN_06014764)(0,&local_14);
  }
  return iVar1;
}
