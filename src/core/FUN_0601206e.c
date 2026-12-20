/* ROM 0x0601206E  FUN_0601206e  size=0x20 */
// @func 0x0601206E DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_0601206e(void)

{
  int iVar1;
  int iVar2;
  
  iVar2 = 0;
  while (*(int *)(((u32)DAT_060120b8) | DAT_060120c8) != 0) {
    iVar1 = 0x10;
    do {
      iVar1 = iVar1 + -1;
      iVar2 = iVar2 + 1;
    } while (iVar1 != 0);
  }
  *DAT_060120cc = iVar2;
  return;
}
