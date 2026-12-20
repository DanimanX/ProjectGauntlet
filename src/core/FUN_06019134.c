/* ROM 0x06019134  FUN_06019134  size=0x38 */
// @func 0x06019134 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

longlong FUN_06019134(undefined4 param_1)

{
  uint in_sr;
  uint uVar1;
  
  uVar1 = in_sr & (int)DAT_060191a2 & 0xfff0fff | 0xf0;
  (*(code *)PTR_FUN_060191ac)(param_1,in_sr >> 4 & 0xf);
  return (ulonglong)(uVar1 & (int)DAT_060191a2) << 0x20;
}
