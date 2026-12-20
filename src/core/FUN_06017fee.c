/* ROM 0x06017FEE  FUN_06017fee  size=0x88 */
// @func 0x06017FEE DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

uint FUN_06017fee(byte *param_1)

{
  uint uVar1;
  byte bVar2;
  int iVar3;
  undefined4 local_14 [3];
  
  if (*DAT_060180b0 == 1) {
    iVar3 = -8;
    *DAT_060180b0 = 0;
  }
  else {
    iVar3 = (*(code *)PTR_FUN_060180b4)(param_1);
  }
  if (iVar3 != 0) {
    (*(code *)PTR_FUN_060180b8)(param_1);
  }
  uVar1 = (*(code *)PTR_FUN_060180bc)();
  if (((uVar1 & 0x20) == 0) && (bVar2 = *param_1 & 0xf, bVar2 != 6)) {
    if (bVar2 == 7) {
      *DAT_060180c0 = 0xfffffff2;
    }
    else if (bVar2 == 10) {
      *DAT_060180c0 = 0xfffffff0;
      local_14[0] = 0;
      (*(code *)PTR_FUN_060180c4)(local_14);
      (*(code *)PTR_FUN_060180c8)();
      (*(code *)PTR_FUN_060180c8)();
    }
  }
  else {
    *DAT_060180c0 = 0xfffffff3;
  }
  return uVar1;
}
