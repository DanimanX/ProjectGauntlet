/* ROM 0x060107A4  FUN_060107a4  size=0x1A */
// @func 0x060107A4 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

uint FUN_060107a4(char *param_1, int param_2)

{
  char cVar1;
  uint uVar2;
  
  uVar2 = 0;
  for (; param_2 != 0; param_2 = param_2 + -1) {
    cVar1 = *param_1;
    param_1 = param_1 + 1;
    uVar2 = uVar2 ^ (int)cVar1;
  }
  return uVar2;
}
