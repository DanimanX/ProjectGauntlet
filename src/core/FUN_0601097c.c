/* ROM 0x0601097C  FUN_0601097c  size=0x132 */
// @func 0x0601097C DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

uint FUN_0601097c(void)

{
  undefined *puVar1;
  undefined4 *puVar2;
  byte *pbVar3;
  undefined1 *puVar4;
  uint uVar5;
  uint in_sr;
  uint uVar6;
  
  uVar6 = in_sr & (int)DAT_06010aae & 0xfff0fff | 0xf0;
  (*(code *)*DAT_06010ab0)(PTR_DAT_06010ab4);
  puVar1 = PTR_FUN_06010ab8;
  (*(code *)PTR_FUN_06010ab8)(0x4d,0);
  (*(code *)puVar1)(0x4c,0);
  (*(code *)puVar1)(0x4b,0);
  (*(code *)puVar1)(0x4a,0);
  (*(code *)puVar1)(0x49,0);
  (*(code *)puVar1)(0x48,0);
  (*(code *)puVar1)(0x47,0);
  (*(code *)puVar1)(0x46,0);
  (*(code *)puVar1)(0x45,0);
  (*(code *)puVar1)(0x44,0);
  (*(code *)puVar1)(0x43,0);
  (*(code *)puVar1)(0x42,0);
  (*(code *)puVar1)(0x41,0);
  (*(code *)puVar1)(0x40,0);
  puVar2 = DAT_06010abc;
  (*(code *)*DAT_06010abc)(0x60,0);
  (*(code *)*puVar2)(0x61,0);
  (*(code *)*puVar2)(0x62,0);
  (*(code *)*puVar2)(99,0);
  (*(code *)*puVar2)(100,0);
  (*(code *)*puVar2)(0x65,0);
  (*(code *)*puVar2)(0x66,0);
  (*(code *)*puVar2)(0x68,0);
  (*(code *)*puVar2)(0x69,0);
  (*(code *)*puVar2)(0x6c,0);
  (*(code *)*puVar2)(0x6d,0);
  (*(code *)*puVar2)(0x6e,0);
  (*(code *)PTR_FUN_06010ac0)();
  (*(code *)PTR_FUN_06010ac4)();
  (*(code *)PTR_FUN_06010ac8)();
  (*(code *)PTR_FUN_06010acc)();
  puVar4 = DAT_06010ad4;
  pbVar3 = DAT_06010ad0;
  do {
    uVar6 = uVar6 & 0xfffffffe | (uint)((*DAT_06010ad0 & 1) == 1);
  } while (((byte)uVar6 & 1) == 1);
  *DAT_06010ad0 = 1;
  *puVar4 = 7;
  do {
    uVar5 = (uint)((*pbVar3 & 1) == 0);
    uVar6 = uVar6 & 0xfffffffe | uVar5;
  } while (uVar5 == 0);
  (*(code *)PTR_FUN_06010ad8)();
  (*(code *)PTR_FUN_06010adc)();
  (*(code *)PTR_FUN_06010ae0)();
  (*(code *)PTR_FUN_06010ae4)();
  uVar5 = (uint)DAT_06010aae;
  *DAT_06010ae8 = 0;
  return uVar6 & uVar5;
}
