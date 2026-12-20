/* ROM 0x06011D88  FUN_06011d88  size=0x60 */
// @func 0x06011D88 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

uint FUN_06011d88(void)

{
  byte *pbVar1;
  uint in_sr;
  uint uVar2;
  undefined4 local_4;
  
  pbVar1 = DAT_06011dec;
  uVar2 = in_sr & (int)DAT_06011de8 & 0xfff0fff | 0xf0;
  do {
    uVar2 = uVar2 & 0xfffffffe | (uint)((*DAT_06011dec & 1) == 1);
  } while (((byte)uVar2 & 1) == 1);
  *DAT_06011dec = 1;
  *DAT_06011df0 = 3;
  do {
    uVar2 = uVar2 & 0xfffffffe;
  } while ((*pbVar1 & 1) != 0);
  for (local_4 = 0; uVar2 = uVar2 & 0xfffffffe | (uint)((uint)(int)DAT_06011dea <= local_4),
      (uint)(int)DAT_06011dea <= local_4 == 0; local_4 = local_4 + 1) {
  }
  return (in_sr >> 4 & 0xf) << 4 | uVar2 & (int)DAT_06011de8;
}
