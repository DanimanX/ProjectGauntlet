/* ROM 0x06016B40  FUN_06016b40  size=0x8A */
// @func 0x06016B40 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_06016b40(undefined4 param_1)

{
  int *piVar1;
  int iVar2;
  int iVar3;
  
  piVar1 = DAT_06016c58;
  *(uint *)(*DAT_06016c58 + (int)DAT_06016c4e) =
       *(uint *)(*DAT_06016c58 + (int)DAT_06016c4e) & 0xfffffffe;
  iVar2 = (*(code *)PTR_FUN_06016c5c)(*piVar1 + (int)DAT_06016c50,param_1);
  if (iVar2 == 0) {
    iVar3 = *piVar1;
    *(uint *)(iVar3 + DAT_06016c4e) = *(uint *)(iVar3 + DAT_06016c4e) | 1;
  }
  if (iVar2 == -0x10) {
    return 0xffffffe7;
  }
  if (iVar2 == -0xf) {
    return 0xfffffffd;
  }
  if (iVar2 != -0xe) {
    if (iVar2 == -0xd) {
      return 0xffffffe9;
    }
    if (iVar2 != 0) {
      return 0xffffffff;
    }
    return 0;
  }
  return 0xfffffffe;
}
