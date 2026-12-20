/* ROM 0x06011E90  FUN_06011e90  size=0x56 */
// @func 0x06011E90 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

uint FUN_06011e90(void)

{
  uint in_sr;
  uint uVar1;
  
  *DAT_06011f30 = 0;
  uVar1 = in_sr & (int)DAT_06011f24 & 0xfff0fff | 0xf0;
  (*(code *)*DAT_06011f34)(0xffffffff,(int)DAT_06011f26);
  (*(code *)PTR_FUN_06011f3c)(0x4b,PTR_LAB_06011f38);
  (*(code *)*DAT_06011f34)((int)DAT_06011f28,0);
  return (uint)((ushort)(in_sr >> 4) & 0xf) << 4 | uVar1 & (int)DAT_06011f24;
}
