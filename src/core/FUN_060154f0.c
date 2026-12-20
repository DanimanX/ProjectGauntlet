/* ROM 0x060154F0  FUN_060154f0  size=0x18 */
// @func 0x060154F0 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int * FUN_060154f0(void)

{
  int *piVar1;
  
  piVar1 = DAT_06015544;
  if ((int)(uint)*DAT_06015540 <= *DAT_06015544) {
    *DAT_06015548 = 1;
  }
  return piVar1;
}
