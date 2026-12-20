/* ROM 0x0601440E  FUN_0601440e  size=0x4E */
// @func 0x0601440E DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_0601440e(int param_1)

{
  int iVar1;
  uint local_10;
  int iStack_c;
  
  iStack_c = param_1 + 0xc;
  (*(code *)PTR_FUN_060144cc)(param_1,0,0,0,&local_10);
  if ((*(int *)(iStack_c + 0x50) == 4) &&
     ((iVar1 = (*(code *)PTR_FUN_060144d0)(param_1), iVar1 == 0 || ((local_10 & 0x40) != 0)))) {
    return 1;
  }
  return 0;
}
