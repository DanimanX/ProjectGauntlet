/* ROM 0x06019056  FUN_06019056  size=0x4A */
// @func 0x06019056 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_06019056(void)

{
  undefined *puVar1;
  int iVar2;
  byte local_1c [16];
  
  puVar1 = PTR_DAT_060190b0;
  iVar2 = 0;
  do {
    (*(code *)PTR_FUN_060190b4)(local_1c);
    if ((local_1c[0] & 0xf) == 1) {
      return;
    }
    if ((local_1c[0] & 0xf) == 2) {
      return;
    }
    if (*DAT_060190b8 != 0) {
      return;
    }
    iVar2 = iVar2 + 1;
  } while (iVar2 < (int)puVar1);
  return;
}
