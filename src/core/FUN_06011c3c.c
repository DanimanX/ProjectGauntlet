/* ROM 0x06011C3C  FUN_06011c3c  size=0x18 */
// @func 0x06011C3C DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined1 * FUN_06011c3c(undefined1 *param_1, u32 param_2, uint param_3)

{
  undefined1 *puVar1;
  uint uVar2;
  
  uVar2 = 0;
  puVar1 = param_1;
  if (param_3 != 0) {
    do {
      uVar2 = uVar2 + 1;
      *puVar1 = param_2;
      puVar1 = puVar1 + 1;
    } while (uVar2 < param_3);
  }
  return param_1;
}
