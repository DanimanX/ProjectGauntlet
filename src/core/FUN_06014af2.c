/* ROM 0x06014AF2  FUN_06014af2  size=0x18 */
// @func 0x06014AF2 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_06014af2(undefined2 *param_1)

{
  undefined2 *puVar1;
  undefined2 *puVar2;
  undefined2 *puVar3;
  
  puVar2 = DAT_06014b20;
  puVar1 = DAT_06014b1c;
  *param_1 = *DAT_06014b1c;
  puVar3 = DAT_06014b24;
  param_1[1] = *puVar2;
  param_1[2] = *puVar3;
  param_1[3] = puVar1[6];
  return;
}
