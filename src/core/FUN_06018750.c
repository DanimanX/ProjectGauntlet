/* ROM 0x06018750  FUN_06018750  size=0x62 */
// @func 0x06018750 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_06018750(int *param_1)

{
  int *piVar1;
  int iVar2;
  
  piVar1 = DAT_06018868;
  if (*(int *)(*DAT_06018868 + (int)DAT_06018856) == 1) {
    iVar2 = (*(code *)PTR_FUN_0601886c)(*(undefined4 *)(*DAT_06018868 + (int)DAT_06018858));
    *param_1 = *param_1 + 1;
    if (iVar2 == 0) {
      *(undefined4 *)(*piVar1 + (int)DAT_06018856) = 2;
    }
    FUN_06018fc0();
  }
  if ((*(int *)((int)DAT_06018856 + *piVar1) == 2) && (iVar2 = FUN_06018f22(0x40), iVar2 != 0)) {
    *(undefined4 *)(*piVar1 + (int)DAT_06018856) = 0;
  }
  return *(undefined4 *)((int)DAT_06018856 + *piVar1);
}
