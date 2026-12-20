/* ROM 0x06010B44  FUN_06010b44  size=0x72 */
// @func 0x06010B44 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined8 FUN_06010b44(undefined4 param_1, undefined4 param_2)

{
  undefined *puVar1;
  undefined4 uVar2;
  int iVar3;
  uint in_sr;
  uint uVar4;
  uint uVar5;
  
  FUN_060108f4();
  puVar1 = PTR_FUN_06010c00;
  *DAT_06010bfc = in_sr >> 4 & 0xf;
  uVar2 = (*(code *)puVar1)();
  *DAT_06010c04 = uVar2;
  FUN_0601097c();
  iVar3 = (*(code *)PTR_FUN_06010c0c)(DAT_06010c08);
  uVar4 = in_sr & 0xfffffffe | (uint)(iVar3 == 0);
  if ((iVar3 == 0) != 0) {
    uVar2 = (*(code *)PTR_FUN_06010c10)(param_1,param_2);
    *DAT_06010c14 = uVar2;
  }
  FUN_06010aec();
  uVar5 = uVar4 & (int)DAT_06010bd2 & 0xfff0fff | 0xf0;
  (*(code *)PTR_FUN_06010c18)(*DAT_06010c04);
  uVar4 = *DAT_06010bfc;
  return CONCAT44(uVar5 & (int)DAT_06010bd2,*DAT_06010c14);
}
