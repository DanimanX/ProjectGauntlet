/* ROM 0x0601902C  FUN_0601902c  size=0x2A */
// @func 0x0601902C DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_0601902c(void)

{
  int iVar1;
  int iVar2;
  int iVar3;
  
  iVar3 = 0;
  iVar2 = (int)DAT_060190a4;
  do {
    iVar1 = FUN_06019008();
    if (iVar1 == 1) {
      FUN_06019024();
      return 0;
    }
    iVar3 = iVar3 + 1;
  } while (iVar3 < iVar2);
  return 1;
}
