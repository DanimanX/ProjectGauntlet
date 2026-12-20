/* ROM 0x06010DA0  FUN_06010da0  size=0x56 */
// @func 0x06010DA0 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_06010da0(undefined4 param_1, undefined4 param_2)

{
  byte *pbVar1;
  
  pbVar1 = DAT_06010f18;
  do {
  } while ((*DAT_06010f18 & 1) == 1);
  *DAT_06010f18 = 1;
  *DAT_06010f1c = 0x1a;
  do {
  } while ((*pbVar1 & 1) != 0);
  (*(code *)*DAT_06010f20)(param_1,param_2,DAT_06010f24);
  do {
  } while ((*pbVar1 & 1) == 1);
  *pbVar1 = 1;
  *DAT_06010f1c = 0x19;
  do {
  } while ((*pbVar1 & 1) != 0);
  *DAT_06010f28 = 0;
  return;
}
