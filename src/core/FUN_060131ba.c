/* ROM 0x060131BA  FUN_060131ba  size=0x4C */
// @func 0x060131BA DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_060131ba(int param_1)

{
  int iVar1;
  int iVar2;
  
  if (param_1 == 0) {
    iVar1 = FUN_06013e5c(0xfffffff5);
    return iVar1;
  }
  iVar1 = (**(code **)(*(int *)(param_1 + 0x28) * 0x10 + *DAT_06013318 + 0x10))();
  iVar2 = FUN_06013e5c(0);
  if (iVar2 < 0) {
    return iVar2;
  }
  return iVar1;
}
