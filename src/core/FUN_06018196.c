/* ROM 0x06018196  FUN_06018196  size=0x6E */
// @func 0x06018196 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_06018196(int param_1, int param_2, undefined4 param_3)

{
  int *piVar1;
  int iVar2;
  undefined1 auStack_c [8];
  
  piVar1 = DAT_060181d8;
  iVar2 = *DAT_060181d8;
  if ((*(char *)(param_2 + iVar2 + 0x18) == '\x01') && (*(char *)(param_2 + iVar2) == '\x01')) {
    if (*(int *)(iVar2 + DAT_060181d0) != 0) {
      return 0xffffffff;
    }
    if (param_1 == -1) {
      *(undefined4 *)(iVar2 + DAT_0601829c) = 3;
    }
    else {
      *(undefined4 *)(iVar2 + DAT_0601829c) = 1;
    }
    iVar2 = (int)DAT_0601829e;
    *(short *)(*piVar1 + iVar2) = (short)param_1;
    *(short *)(*piVar1 + iVar2 + 2) = (short)param_2;
    *(undefined4 *)(*piVar1 + iVar2 + 4) = param_3;
    FUN_06018bcc(auStack_c);
    return 0;
  }
  return 0xfffffffb;
}
