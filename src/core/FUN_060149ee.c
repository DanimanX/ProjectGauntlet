/* ROM 0x060149EE  FUN_060149ee  size=0x96 */
// @func 0x060149EE DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_060149ee(uint param_1, undefined4 param_2, byte *param_3)

{
  ushort *puVar1;
  int iVar2;
  undefined1 auStack_18 [4];
  undefined4 uStack_14;
  
  puVar1 = DAT_06014a30;
  *DAT_06014a30 = *DAT_06014a30 | *DAT_06014a2c;
  if ((*puVar1 & param_1) == param_1) {
    if ((*puVar1 & 1) == 0) {
      iVar2 = -2;
    }
    else {
      uStack_14 = param_2;
      FUN_06014928(~(param_1 | 1));
      *puVar1 = *puVar1 & (ushort)PTR_DAT_06014b10;
      FUN_06014ad8(uStack_14);
      iVar2 = FUN_06014aa8(1,auStack_18);
      if (iVar2 == 0) {
        FUN_06014af2(param_3);
        if (*param_3 == DAT_06014b0a) {
          iVar2 = -5;
        }
        else if ((DAT_06014b0c & *param_3) != 0) {
          iVar2 = -6;
        }
        if (iVar2 == 0) {
          *puVar1 = *puVar1 & ~(ushort)param_1;
        }
      }
    }
  }
  else {
    iVar2 = -1;
  }
  return iVar2;
}
