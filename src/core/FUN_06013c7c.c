/* ROM 0x06013C7C  FUN_06013c7c  size=0x18 */
// @func 0x06013C7C DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_06013c7c(void)

{
  undefined *puVar1;
  int iVar2;
  
  puVar1 = PTR_LAB_06013cb0;
  iVar2 = *DAT_06013ca4;
  *(undefined **)(iVar2 + 4) = PTR_LAB_06013cac;
  *(undefined **)(iVar2 + 8) = puVar1;
  puVar1 = PTR_LAB_06013cb8;
  *(undefined **)(iVar2 + 0xc) = PTR_LAB_06013cb4;
  *(undefined **)(iVar2 + 0x10) = puVar1;
  return;
}
