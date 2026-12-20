/* ROM 0x06010AEC  FUN_06010aec  size=0x58 */
// @func 0x06010AEC DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_06010aec(void)

{
  byte *pbVar1;
  
  (*(code *)PTR_FUN_06010bd4)();
  (*(code *)PTR_FUN_06010bd8)();
  pbVar1 = DAT_06010bdc;
  do {
  } while ((*DAT_06010bdc & 1) == 1);
  *DAT_06010bdc = 1;
  *DAT_06010be0 = 7;
  do {
  } while ((*pbVar1 & 1) != 0);
  (*(code *)PTR_FUN_06010be4)();
  (*(code *)PTR_FUN_06010be8)();
  (*(code *)PTR_FUN_06010bec)();
  (*(code *)PTR_FUN_06010bf0)();
  (*(code *)PTR_FUN_06010bf4)();
  (*(code *)PTR_FUN_06010bf8)();
  return;
}
