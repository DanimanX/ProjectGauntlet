/* ROM 0x060108F4  FUN_060108f4  size=0x5E */
// @func 0x060108F4 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_060108f4(void)

{
  undefined1 uVar1;
  undefined *puVar2;
  undefined *puVar3;
  undefined1 *puVar4;
  undefined1 *puVar5;
  
  puVar2 = PTR_DAT_06010954;
  for (puVar4 = *(undefined1 **)PTR_DAT_06010958; puVar3 = PTR_DAT_0601095c,
      puVar4 < *(undefined1 **)puVar2; puVar4 = puVar4 + 1) {
    *puVar4 = 0;
  }
  puVar5 = *(undefined1 **)PTR_PTR_06010964;
  for (puVar4 = *(undefined1 **)PTR_DAT_06010960; puVar2 = PTR_DAT_06010968,
      puVar4 < *(undefined1 **)puVar3; puVar4 = puVar4 + 1) {
    uVar1 = *puVar5;
    puVar5 = puVar5 + 1;
    *puVar4 = uVar1;
  }
  for (puVar4 = *(undefined1 **)PTR_DAT_0601096c; puVar3 = PTR_DAT_06010970,
      puVar4 < *(undefined1 **)puVar2; puVar4 = puVar4 + 1) {
    *puVar4 = 0;
  }
  puVar5 = *(undefined1 **)PTR_DAT_06010978;
  for (puVar4 = *(undefined1 **)PTR_DAT_06010974; puVar4 < *(undefined1 **)puVar3;
      puVar4 = puVar4 + 1) {
    uVar1 = *puVar5;
    puVar5 = puVar5 + 1;
    *puVar4 = uVar1;
  }
  return;
}
