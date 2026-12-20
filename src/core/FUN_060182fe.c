/* ROM 0x060182FE  FUN_060182fe  size=0xC8 */
// @func 0x060182FE DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_060182fe(int param_1, int param_2)

{
  int iVar1;
  int iVar2;
  undefined4 uVar3;
  int local_1c;
  int iStack_18;
  int aiStack_14 [2];
  
  iVar1 = (*(code *)PTR_FUN_06018398)(&local_1c,&iStack_18,aiStack_14);
  if (iVar1 != 0) {
    return 0xfffffff5;
  }
  if ((param_1 < local_1c) || (local_1c + iStack_18 <= param_1)) {
    iVar1 = (*(code *)PTR_FUN_0601839c)(0x17,param_1);
    if (iVar1 != 0) {
      return 0xfffffff5;
    }
    iVar1 = (int)DAT_06018394;
    do {
      iVar2 = FUN_06018f22(iVar1);
    } while (iVar2 == 0);
    iVar1 = (*(code *)PTR_FUN_06018398)(&local_1c,&iStack_18,aiStack_14);
    if ((iVar1 != 0) || ((param_1 < local_1c && (local_1c + iStack_18 <= param_1)))) {
      return 0xfffffff5;
    }
  }
  iVar1 = (*(code *)PTR_FUN_060183a0)(param_1,param_2);
  if (iVar1 == 0) {
    if ((*(byte *)(param_2 + 0xb) & 2) != 0) {
      *(byte *)(param_2 + 0xb) = *(byte *)(param_2 + 0xb) | 0x80;
    }
    if ((aiStack_14[0] != 0) && (local_1c + iStack_18 + -1 == param_1)) {
      *(byte *)(param_2 + 0xb) = *(byte *)(param_2 + 0xb) | 1;
    }
    FUN_06018fc0();
    uVar3 = 0;
  }
  else {
    uVar3 = 0xfffffff5;
  }
  return uVar3;
}
