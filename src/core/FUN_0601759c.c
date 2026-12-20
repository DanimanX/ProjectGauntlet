/* ROM 0x0601759C  FUN_0601759c  size=0x50 */
// @func 0x0601759C DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_0601759c(int param_1)

{
  int iVar1;
  int local_c;
  int iStack_8;
  
  iStack_8 = param_1;
  iVar1 = (*(code *)PTR_FUN_060176e8)(*(undefined4 *)(param_1 + 4),0,PTR_DAT_060176e4,&local_c,0);
  if (iVar1 != 0) {
    return -1;
  }
  iVar1 = (*(code *)PTR_FUN_060176d0)();
  if (iVar1 != 0) {
    return -1;
  }
  if (local_c < 0) {
    local_c = 0;
  }
  return local_c;
}
