/* ROM 0x06015DC2  FUN_06015dc2  size=0x48 */
// @func 0x06015DC2 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_06015dc2(undefined4 param_1, int *param_2)

{
  int iVar1;
  undefined4 local_14;
  undefined4 uStack_10;
  undefined1 auStack_c [8];
  
  uStack_10 = param_1;
  iVar1 = FUN_06015c6a(param_1,auStack_c,4);
  *param_2 = iVar1;
  if (iVar1 != 0) {
    return 0;
  }
  iVar1 = FUN_06015c6a(uStack_10,&local_14,4);
  *param_2 = iVar1;
  if (iVar1 != 0) {
    return 0;
  }
  return local_14;
}
