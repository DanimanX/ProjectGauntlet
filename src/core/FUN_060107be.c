/* ROM 0x060107BE  FUN_060107be  size=0x78 */
// @func 0x060107BE DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_060107be(void)

{
  int *piVar1;
  int iVar2;
  char cVar3;
  int iVar4;
  int iVar5;
  
  if (0 < *DAT_06010848) {
    iVar2 = (*(code *)PTR_FUN_06010854)(PTR_s_T_FORCEV_00_06010850,DAT_0601084c,(int)DAT_0601083c);
    piVar1 = DAT_0601084c;
    if (((iVar2 == 0) && (*DAT_0601084c == DAT_06010858)) &&
       (cVar3 = FUN_060107a4(DAT_0601084c,(int)DAT_0601083c), cVar3 == '\0')) {
      (*(code *)PTR_FUN_06010860)(DAT_0601085c,piVar1 + 1,(int)DAT_0601083e);
      (*(code *)PTR_FUN_06010860)(DAT_06010864,(int)DAT_06010842 + (int)piVar1,(int)DAT_06010840);
      iVar2 = DAT_0601085c;
      iVar4 = 1;
      iVar5 = 0;
      do {
        *(short *)(iVar2 + 0x26 + iVar5) = (short)iVar4;
        iVar4 = iVar4 + 1;
        iVar5 = iVar5 + 2;
      } while (iVar4 < 8);
      return;
    }
    *DAT_06010848 = -3;
  }
  return;
}
