/* ROM 0x06014AD8  FUN_06014ad8  size=0x1A */
// @func 0x06014AD8 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_06014ad8(undefined2 *param_1)

{
  undefined2 *puVar1;
  undefined2 *puVar2;
  undefined2 *puVar3;
  
  puVar2 = DAT_06014b20;
  puVar1 = DAT_06014b1c;
  *DAT_06014b1c = *param_1;
  puVar3 = DAT_06014b24;
  *puVar2 = param_1[1];
  *puVar3 = param_1[2];
  puVar1[6] = param_1[3];
  return;
}
