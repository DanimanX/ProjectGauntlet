/* ROM 0x06017ED4  FUN_06017ed4  size=0x52 */
// @func 0x06017ED4 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_06017ed4(undefined4 param_1, undefined4 param_2, undefined4 param_3)

{
  int *piVar1;
  int iVar2;
  int iVar3;
  undefined1 auStack_8 [8];
  
  piVar1 = DAT_06017f9c;
  iVar3 = *DAT_06017f9c;
  if (*(int *)(iVar3 + DAT_06017f8a) != 0) {
    return 0xffffffff;
  }
  if (*(int *)(iVar3 + 0x34) != -1) {
    return 0xfffffffb;
  }
  iVar2 = (int)DAT_06017f8a;
  *(undefined4 *)(iVar3 + 0x34) = param_1;
  *(undefined4 *)(*piVar1 + iVar2) = 1;
  *(undefined4 *)(*piVar1 + iVar2 + 4) = param_1;
  *(undefined4 *)(*piVar1 + iVar2 + 8) = param_2;
  *(undefined4 *)(*piVar1 + iVar2 + 0xc) = param_3;
  FUN_06018906(auStack_8);
  return 0;
}
