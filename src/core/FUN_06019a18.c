/* ROM 0x06019A18  FUN_06019a18  size=0x1E */
// @func 0x06019A18 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_06019a18(uint param_1, int param_2)

{
  bool bVar1;
  uint uVar2;
  undefined4 *puVar3;
  
  uVar2 = param_1 & DAT_06019a40 | DAT_06019a44;
  puVar3 = (undefined4 *)(uVar2 & 0xfffffff0);
  do {
    bVar1 = puVar3 < (undefined4 *)(param_2 + uVar2 + -0x10);
    *puVar3 = 0;
    puVar3 = puVar3 + 4;
  } while (bVar1);
  return;
}
