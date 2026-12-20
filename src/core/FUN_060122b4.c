/* ROM 0x060122B4  FUN_060122b4  size=0xA8 */
// @func 0x060122B4 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

uint FUN_060122b4(void)

{
  undefined2 *puVar1;
  ushort *puVar2;
  ushort *puVar3;
  undefined4 *puVar4;
  uint uVar5;
  uint in_sr;
  
  puVar3 = DAT_06012370;
  puVar2 = DAT_0601236c;
  puVar1 = DAT_06012368;
  *DAT_06012364 = *DAT_06012364 & 0xf7;
  *puVar1 = 0;
  puVar1 = DAT_06012374;
  uVar5 = (uint)DAT_0601235c;
  *puVar3 = *puVar2 >> 3 & 0xc | 3;
  *puVar1 = 0;
  puVar4 = DAT_06012378;
  uVar5 = in_sr & 0xfffffffe & uVar5 & 0xfff0fff | 0xf0;
  (*(code *)*DAT_06012378)(0xffffffff,(int)DAT_0601235e);
  (*(code *)PTR_FUN_06012380)(0x41,PTR_LAB_0601237c);
  (*(code *)*puVar4)(0xfffffffd,0);
  uVar5 = uVar5 & (int)DAT_0601235c & 0xfff0fff;
  *DAT_06012360 = '\x01';
  do {
    uVar5 = uVar5 & 0xfffffffe;
  } while (*DAT_06012360 != '\0');
  *DAT_06012360 = '\x01';
  do {
    uVar5 = uVar5 & 0xfffffffe | (uint)(*DAT_06012360 == '\0');
  } while ((*DAT_06012360 == '\0') == 0);
  uVar5 = uVar5 & (int)DAT_0601235c | 0xf0;
  (*(code *)*puVar4)(0xffffffff,2);
  return (uint)((ushort)(in_sr >> 4) & 0xf) << 4 | uVar5 & (int)DAT_0601235c;
}
