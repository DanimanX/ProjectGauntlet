/* ROM 0x060132A2  FUN_060132a2  size=0x58 */
// @func 0x060132A2 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_060132a2(int param_1, undefined4 *param_2, undefined4 param_3, undefined4 param_4)

{
  uint local_1c;
  undefined4 *puStack_18;
  undefined4 uStack_14;
  undefined4 uStack_10;
  int iStack_c;
  
  puStack_18 = param_2;
  uStack_14 = param_4;
  uStack_10 = param_3;
  if (param_1 == 0) {
    FUN_06013e5c(0xfffffff5);
  }
  else {
    iStack_c = param_1 + 0xc;
    (*(code *)PTR_FUN_06013320)(iStack_c,0,0,param_2,param_3,param_4,0,&local_1c);
    if (((local_1c & 8) != 0) && ((local_1c & 0x10) != 0)) {
      *puStack_18 = 0;
    }
  }
  FUN_06013e5c(0);
  return;
}
