/* ROM 0x06011974  FUN_06011974  size=0x162 */
// @func 0x06011974 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_06011974(undefined4 param_1, code *param_2, undefined4 param_3, undefined4 param_4)

{
  undefined *puVar1;
  undefined4 uVar2;
  undefined4 uVar3;
  undefined4 uVar4;
  
  (*(code *)PTR_FUN_06011ad8)();
  (*(code *)PTR_FUN_06011adc)(param_1,param_2);
  puVar1 = PTR_FUN_06011ae4;
  uVar4 = *DAT_06011ae0;
  uVar2 = (*(code *)PTR_FUN_06011ae4)(0x4d);
  *DAT_06011ae8 = uVar2;
  uVar2 = (*(code *)puVar1)(0x4c);
  *DAT_06011aec = uVar2;
  uVar2 = (*(code *)puVar1)(0x4b);
  *DAT_06011af0 = uVar2;
  uVar2 = (*(code *)puVar1)(0x4a);
  *DAT_06011af4 = uVar2;
  uVar2 = (*(code *)puVar1)(0x49);
  *DAT_06011af8 = uVar2;
  uVar2 = (*(code *)puVar1)(0x48);
  *DAT_06011afc = uVar2;
  uVar2 = (*(code *)puVar1)(0x47);
  *DAT_06011b00 = uVar2;
  uVar2 = (*(code *)puVar1)(0x46);
  *DAT_06011b04 = uVar2;
  uVar2 = (*(code *)puVar1)(0x45);
  *DAT_06011b08 = uVar2;
  uVar2 = (*(code *)puVar1)(0x43);
  *DAT_06011b0c = uVar2;
  uVar2 = (*(code *)puVar1)(0x44);
  *DAT_06011b10 = uVar2;
  uVar2 = (*(code *)puVar1)(0x42);
  *DAT_06011b14 = uVar2;
  uVar2 = (*(code *)puVar1)(0x41);
  *DAT_06011b18 = uVar2;
  uVar2 = (*(code *)puVar1)(0x40);
  puVar1 = PTR_FUN_06011b20;
  *DAT_06011b1c = uVar2;
  uVar2 = (*(code *)puVar1)();
  uVar3 = (*param_2)(param_3,param_4);
  (*(code *)PTR_FUN_06011b24)(uVar2);
  puVar1 = PTR_FUN_06011b28;
  (*(code *)PTR_FUN_06011b28)(0x4d,*DAT_06011ae8);
  (*(code *)puVar1)(0x4c,*DAT_06011aec);
  (*(code *)puVar1)(0x4b,*DAT_06011af0);
  (*(code *)puVar1)(0x4a,*DAT_06011af4);
  (*(code *)puVar1)(0x49,*DAT_06011af8);
  (*(code *)puVar1)(0x48,*DAT_06011afc);
  (*(code *)puVar1)(0x47,*DAT_06011b00);
  (*(code *)puVar1)(0x46,*DAT_06011b04);
  (*(code *)puVar1)(0x45,*DAT_06011b08);
  (*(code *)puVar1)(0x43,*DAT_06011b0c);
  (*(code *)puVar1)(0x44,*DAT_06011b10);
  (*(code *)puVar1)(0x42,*DAT_06011b14);
  (*(code *)puVar1)(0x41,*DAT_06011b18);
  (*(code *)puVar1)(0x40,*DAT_06011b1c);
  (*(code *)*DAT_06011b2c)(uVar4);
  (*(code *)PTR_FUN_06011ad8)();
  return uVar3;
}
