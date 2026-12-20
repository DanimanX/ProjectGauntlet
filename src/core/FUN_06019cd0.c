/* ROM 0x06019CD0  FUN_06019cd0  size=0x32 */
// @func 0x06019CD0 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

uint FUN_06019cd0(uint *param_1, int param_2)

{
  uint uVar1;
  uint uVar2;
  uint in_sr;
  
  uVar2 = (uint)DAT_06019d02;
  uVar1 = (uint)DAT_06019d02;
  *param_1 = (uint)*(byte *)(param_2 + DAT_06019d30);
  return (in_sr >> 4 & 0xf) << 4 | (in_sr & uVar2 & 0xfff0fff | 0xf0) & uVar1;
}
