/* ROM 0x06011FAA  FUN_06011faa  size=0x20 */
// @func 0x06011FAA DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_06011faa(void)

{
  int iVar1;
  int iVar2;
  
  iVar2 = 0;
  while (*(int *)(((u32)DAT_06011ff4) | DAT_06012004) != 0) {
    iVar1 = 0x10;
    do {
      iVar1 = iVar1 + -1;
      iVar2 = iVar2 + 1;
    } while (iVar1 != 0);
  }
  *DAT_06012008 = iVar2;
  return;
}
