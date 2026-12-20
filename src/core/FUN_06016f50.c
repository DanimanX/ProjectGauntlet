/* ROM 0x06016F50  FUN_06016f50  size=0x52 */
// @func 0x06016F50 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_06016f50(int param_1)

{
  int iVar1;
  undefined4 local_1c [2];
  undefined4 uStack_14;
  undefined1 uStack_c;
  
  iVar1 = (*(code *)PTR_FUN_06017050)(param_1 + 0x1c);
  if (iVar1 == 0) {
    return 8;
  }
  local_1c[0] = 3;
  uStack_14 = 3;
  uStack_c = (undefined1)DAT_0601704c;
  iVar1 = (*DAT_06017054)(local_1c,*(undefined4 *)(param_1 + 0x38));
  if (iVar1 != 0) {
    return 8;
  }
  return 2;
}
