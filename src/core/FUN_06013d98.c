/* ROM 0x06013D98  FUN_06013d98  size=0x32 */
// @func 0x06013D98 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int * FUN_06013d98(void)

{
  int *piVar1;
  int iVar2;
  int *piVar3;
  
  piVar3 = (int *)*DAT_06013ddc;
  iVar2 = 0;
  for (piVar1 = (int *)((int)DAT_06013dd2 + (int)piVar3); (iVar2 < *piVar3 && (*piVar1 != 0));
      piVar1 = (int *)((int)piVar1 + (int)DAT_06013dd4)) {
    iVar2 = iVar2 + 1;
  }
  if (iVar2 == *piVar3) {
    piVar1 = (int *)0x0;
  }
  else {
    *piVar1 = 1;
  }
  return piVar1;
}
