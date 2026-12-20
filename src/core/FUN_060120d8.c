/* ROM 0x060120D8  FUN_060120d8  size=0x54 */
// @func 0x060120D8 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

uint FUN_060120d8(void)

{
  uint in_sr;
  uint uVar1;
  
  FUN_06012196();
  uVar1 = in_sr & (int)DAT_060121c2 & 0xfff0fff | 0xf0;
  (*(code *)*DAT_060121c8)(0xffffffff,0x20);
  (*(code *)PTR_FUN_060121d0)(0x45,PTR_LAB_060121cc);
  (*(code *)*DAT_060121c8)(0xffffffdf,0);
  return (uint)((ushort)(in_sr >> 4) & 0xf) << 4 | uVar1 & (int)DAT_060121c2;
}
