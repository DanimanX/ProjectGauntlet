/* ROM 0x06011F54  FUN_06011f54  size=0x56 */
// @func 0x06011F54 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

uint FUN_06011f54(void)

{
  uint in_sr;
  uint uVar1;
  
  *DAT_06011ff4 = 0;
  uVar1 = in_sr & (int)DAT_06011fe8 & 0xfff0fff | 0xf0;
  (*(code *)*DAT_06011ff8)(0xffffffff,(int)DAT_06011fea);
  (*(code *)PTR_FUN_06012000)(0x4a,PTR_LAB_06011ffc);
  (*(code *)*DAT_06011ff8)((int)DAT_06011fec,0);
  return (uint)((ushort)(in_sr >> 4) & 0xf) << 4 | uVar1 & (int)DAT_06011fe8;
}
