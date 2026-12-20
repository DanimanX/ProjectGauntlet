/* ROM 0x06015D7A  FUN_06015d7a  size=0x48 */
// @func 0x06015D7A DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_06015d7a(undefined4 param_1, int *param_2)

{
  int iVar1;
  short local_14 [2];
  undefined4 uStack_10;
  undefined1 auStack_c [8];
  
  uStack_10 = param_1;
  iVar1 = FUN_06015c6a(param_1,auStack_c,2);
  *param_2 = iVar1;
  if (iVar1 != 0) {
    return 0;
  }
  iVar1 = FUN_06015c6a(uStack_10,local_14,2);
  *param_2 = iVar1;
  if (iVar1 != 0) {
    return 0;
  }
  return (int)local_14[0];
}
