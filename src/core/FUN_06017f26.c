/* ROM 0x06017F26  FUN_06017f26  size=0x3A */
// @func 0x06017F26 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_06017f26(void)

{
  int iVar1;
  
  if (*(int *)(*DAT_06017f9c + 0x34) == -1) {
    return 0xfffffff9;
  }
  iVar1 = (*(code *)PTR_FUN_06017fa0)();
  *(undefined4 *)(*DAT_06017f9c + 0x34) = 0xffffffff;
  if (iVar1 != 0) {
    return 0xfffffff6;
  }
  (*(code *)PTR_FUN_06017fa4)();
  return 0;
}
