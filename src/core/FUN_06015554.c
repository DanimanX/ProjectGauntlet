/* ROM 0x06015554  FUN_06015554  size=0x36 */
// @func 0x06015554 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined1 * FUN_06015554(uint param_1)

{
  int *piVar1;
  int *piVar2;
  undefined1 *puVar3;
  uint *puVar4;
  
  puVar3 = DAT_06015658;
  piVar1 = DAT_0601564c;
  *DAT_06015650 = *DAT_0601564c;
  puVar4 = DAT_0601565c;
  piVar2 = DAT_06015654;
  *DAT_06015654 = *piVar1;
  *puVar3 = 1;
  while (*puVar4 < param_1) {
    *(undefined1 *)*piVar2 = *(undefined1 *)*puVar4;
    *piVar2 = *piVar2 + 1;
    *puVar4 = *puVar4 + 2;
  }
  return puVar3;
}
