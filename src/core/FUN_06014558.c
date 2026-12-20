/* ROM 0x06014558  FUN_06014558  size=0x82 */
// @func 0x06014558 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_06014558(int *param_1)

{
  undefined *puVar1;
  int iVar2;
  int local_28;
  int iStack_24;
  
  puVar1 = PTR_FUN_06014634;
  iVar2 = 0;
  while( true ) {
    (*(code *)puVar1)(param_1);
    (*(code *)puVar1)(&local_28);
    if ((*param_1 == local_28) && (param_1[1] == iStack_24)) break;
    iVar2 = iVar2 + 1;
    if (99 < iVar2) {
      return 0xfffffffd;
    }
  }
  return 0;
}
