/* ROM 0x06012018  FUN_06012018  size=0x56 */
// @func 0x06012018 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

uint FUN_06012018(void)

{
  uint in_sr;
  uint uVar1;
  
  *DAT_060120b8 = 0;
  uVar1 = in_sr & (int)DAT_060120ac & 0xfff0fff | 0xf0;
  (*(code *)*DAT_060120bc)(0xffffffff,(int)DAT_060120ae);
  (*(code *)PTR_FUN_060120c4)(0x49,PTR_LAB_060120c0);
  (*(code *)*DAT_060120bc)((int)DAT_060120b0,0);
  return (uint)((ushort)(in_sr >> 4) & 0xf) << 4 | uVar1 & (int)DAT_060120ac;
}
