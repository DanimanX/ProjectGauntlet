/* ROM 0x0601212C  FUN_0601212c  size=0x40 */
// @func 0x0601212C DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_0601212c(void)

{
  int *piVar1;
  int *piVar2;
  int iVar3;
  int iVar4;
  
  piVar1 = DAT_060121e0;
  iVar3 = 0;
  while (*(int *)(((u32)DAT_060121c4) | DAT_060121d4) != 0) {
    iVar4 = 0x10;
    do {
      iVar4 = iVar4 + -1;
      iVar3 = iVar3 + 1;
    } while (iVar4 != 0);
  }
  while ((DAT_060121dc & *DAT_060121d8) != 0) {
    iVar4 = 0x10;
    do {
      iVar4 = iVar4 + -1;
      iVar3 = iVar3 + 1;
    } while (iVar4 != 0);
  }
  *DAT_060121e0 = iVar3;
  piVar2 = DAT_060121e4;
  piVar1[1] = *DAT_060121e4;
  *piVar2 = 0;
  return 0;
}
