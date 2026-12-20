/* ROM 0x06018BCC  FUN_06018bcc  size=0x1B4 */
// @func 0x06018BCC DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_06018bcc(int *param_1)

{
  undefined *puVar1;
  int *piVar2;
  int iVar3;
  int local_30;
  int iStack_2c;
  undefined1 auStack_28 [4];
  undefined1 auStack_24 [16];
  
  piVar2 = DAT_06018c74;
  puVar1 = PTR_FUN_06018c70;
  if (*(int *)((int)DAT_06018c6c + *DAT_06018c74) == 1) {
    iVar3 = (*(code *)PTR_FUN_06018c70)(&local_30,&iStack_2c,auStack_28);
    if (iVar3 != 0) {
      iVar3 = (int)DAT_06018c6c;
      *(undefined4 *)(*piVar2 + iVar3) = 0;
      **(undefined4 **)(*piVar2 + iVar3 + 8) = 0xffffffff;
      return -0xb;
    }
    *param_1 = *param_1 + 1;
    iVar3 = (int)*(short *)(*piVar2 + (int)DAT_06018c6e);
    if (((iVar3 == 0) || (iVar3 == 1)) || ((local_30 <= iVar3 && (iVar3 < local_30 + iStack_2c)))) {
      *(undefined4 *)(*piVar2 + (int)DAT_06018c6c) = 3;
    }
    else {
      iVar3 = (*(code *)PTR_FUN_06018c78)(0x17,(int)*(short *)(*piVar2 + (int)DAT_06018c6e));
      if (iVar3 != 0) {
        iVar3 = (int)DAT_06018c6c;
        *(undefined4 *)(*piVar2 + iVar3) = 0;
        **(undefined4 **)(*piVar2 + iVar3 + 8) = 0xffffffff;
        return -0xb;
      }
      *param_1 = *param_1 + 1;
      *(undefined4 *)(*piVar2 + (int)DAT_06018d72) = 2;
    }
  }
  if ((*(int *)((int)DAT_06018d72 + *piVar2) == 2) &&
     (iVar3 = FUN_06018f22((int)DAT_06018d74), iVar3 != 0)) {
    iVar3 = (*(code *)puVar1)(&local_30,&iStack_2c,auStack_28);
    if ((iVar3 != 0) ||
       ((*(short *)(*DAT_06018d78 + (int)DAT_06018d76) < local_30 &&
        (local_30 + iStack_2c <= (int)*(short *)((int)DAT_06018d76 + *DAT_06018d78))))) {
      iVar3 = (int)DAT_06018d72;
      *(undefined4 *)(*piVar2 + iVar3) = 0;
      **(undefined4 **)(*piVar2 + iVar3 + 8) = 0xffffffff;
      return -0xb;
    }
    *(undefined4 *)(*piVar2 + (int)DAT_06018d72) = 3;
  }
  if (*(int *)((int)DAT_06018d72 + *piVar2) == 3) {
    FUN_06017fee(auStack_24);
    if (*DAT_06018d7c != 0) {
      return *DAT_06018d7c;
    }
    iVar3 = (*(code *)PTR_FUN_06018d80)
                      ((int)*(short *)(*piVar2 + DAT_06018d76 + 2),
                       (int)*(short *)(*piVar2 + (int)DAT_06018d76));
    if (iVar3 != 0) {
      return 1;
    }
    FUN_06018fc0();
    iVar3 = (int)DAT_06018d72;
    *param_1 = *param_1 + 1;
    *(undefined4 *)(*piVar2 + iVar3) = 4;
  }
  if ((*(int *)((int)DAT_06018d72 + *piVar2) == 4) &&
     (iVar3 = FUN_06018f22((int)DAT_06018d74), iVar3 != 0)) {
    *(undefined4 *)(*piVar2 + (int)DAT_06018d72) = 0;
    iVar3 = (*(code *)puVar1)(&local_30,&iStack_2c,auStack_28);
    if (iVar3 != 0) {
      iVar3 = (int)DAT_06018d72;
      *(undefined4 *)(*piVar2 + iVar3) = 0;
      **(undefined4 **)(*piVar2 + iVar3 + 8) = 0xffffffff;
      return -0xb;
    }
    **(int **)(*piVar2 + (int)DAT_06018e82) = iStack_2c;
  }
  return *(int *)((int)DAT_06018e84 + *piVar2);
}
