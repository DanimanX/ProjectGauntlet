/* ROM 0x060183DC  FUN_060183dc  size=0x30 */
// @func 0x060183DC DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_060183dc(void)

{
  int iVar1;
  undefined4 local_10;
  undefined1 auStack_c [4];
  undefined1 auStack_8 [8];
  
  iVar1 = (*(code *)PTR_FUN_0601849c)(auStack_c,auStack_8,&local_10);
  if (iVar1 != 0) {
    return 0xfffffff6;
  }
  FUN_06018fc0();
  return local_10;
}
