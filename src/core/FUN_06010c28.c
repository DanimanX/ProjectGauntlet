/* ROM 0x06010C28  FUN_06010c28  size=0xC2 */
// @func 0x06010C28 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

uint FUN_06010c28(void)

{
  undefined4 *puVar1;
  char *pcVar2;
  int *piVar3;
  undefined4 uVar4;
  undefined4 uVar5;
  int iVar6;
  uint in_sr;
  uint uVar7;
  
  uVar7 = in_sr & (int)DAT_06010d38 & 0xfff0fff | 0xf0;
  uVar5 = *DAT_06010d40;
  uVar4 = (*(code *)PTR_FUN_06010d44)(0x41);
  puVar1 = DAT_06010d48;
  (*(code *)*DAT_06010d48)(0xffffffff,(int)DAT_06010d3a);
  (*(code *)PTR_FUN_06010d50)(0x41,PTR_LAB_06010d4c);
  (*(code *)*puVar1)(0xfffffffd,0);
  uVar7 = uVar7 & (int)DAT_06010d38 & 0xfff0fff;
  *DAT_06010d3c = 1;
  do {
    uVar7 = uVar7 & 0xfffffffe;
  } while (*DAT_06010d3c != 0);
  (*(code *)PTR_FUN_06010d54)(0,0,0,0,0);
  piVar3 = (int *)DAT_06010d5c;
  pcVar2 = (char *)DAT_06010d58;
  do {
    iVar6 = DAT_06010d60;
    if (*pcVar2 == '\0') {
      iVar6 = 0;
    }
    uVar7 = uVar7 & 0xfffffffe | (uint)(iVar6 == 0);
    *piVar3 = iVar6;
  } while (((byte)uVar7 & 1) == 1);
  uVar7 = uVar7 & (int)DAT_06010d38 & 0xfff0fff | 0xf0;
  (*(code *)*puVar1)(0xffffffff,2);
  (*(code *)PTR_FUN_06010d50)(0x41,uVar4);
  (*(code *)*DAT_06010d64)(uVar5);
  return (in_sr >> 4 & 0xf) << 4 | uVar7 & (int)DAT_06010d38;
}
