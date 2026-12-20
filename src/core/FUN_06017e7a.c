/* ROM 0x06017E7A  FUN_06017e7a  size=0x5A */
// @func 0x06017E7A DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4
FUN_06017e7a(undefined4 param_1, undefined4 param_2, undefined4 param_3, undefined4 param_4, undefined4 param_5)

{
  int *piVar1;
  int iVar2;
  undefined1 auStack_c [8];
  
  piVar1 = DAT_06017f9c;
  if (*(int *)(*DAT_06017f9c + (int)DAT_06017f86) != 0) {
    return 0xffffffff;
  }
  iVar2 = (int)DAT_06017f86;
  *(undefined4 *)(*DAT_06017f9c + iVar2) = 1;
  *(undefined4 *)(*piVar1 + iVar2 + 4) = param_1;
  *(undefined4 *)(*piVar1 + iVar2 + 8) = param_2;
  *(undefined4 *)(*piVar1 + iVar2 + 0xc) = param_3;
  *(undefined4 *)(*piVar1 + iVar2 + 0x10) = 0;
  *(undefined4 *)(*piVar1 + iVar2 + 0x14) = param_4;
  *(undefined4 *)(*piVar1 + (int)DAT_06017f88) = param_5;
  FUN_060187b2(auStack_c);
  return 0;
}
