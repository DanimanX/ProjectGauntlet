/* ROM 0x06011DF4  FUN_06011df4  size=0x70 */
// @func 0x06011DF4 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

uint FUN_06011df4(void)

{
  uint uVar1;
  undefined4 *puVar2;
  undefined4 *puVar3;
  uint in_sr;
  uint uVar4;
  
  puVar2 = DAT_06011e68;
  uVar4 = in_sr & (int)DAT_06011e64 & 0xfff0fff | 0xf0;
  (*(code *)*DAT_06011e68)(0xffffffff,0x18);
  *DAT_06011e6c = 0;
  (*(code *)*puVar2)(0xffffffff,(int)DAT_06011e66);
  puVar3 = DAT_06011e74;
  *DAT_06011e70 = 0;
  *puVar3 = 0;
  *DAT_06011e78 = 0;
  (*(code *)*puVar2)(0xffffffff,0x20);
  do {
    uVar1 = (uint)((DAT_06011e7c & *DAT_06011e80) == 0);
    uVar4 = uVar4 & 0xfffffffe | uVar1;
  } while (uVar1 == 0);
  return (uint)((ushort)(in_sr >> 4) & 0xf) << 4 | uVar4 & (int)DAT_06011e64;
}
