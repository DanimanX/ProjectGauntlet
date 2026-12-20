/* ROM 0x06015AC2  FUN_06015ac2  size=0x68 */
// @func 0x06015AC2 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_06015ac2(undefined4 param_1)

{
  undefined *puVar1;
  undefined *puVar2;
  int iVar3;
  undefined4 local_14;
  undefined4 uStack_10;
  
  uStack_10 = param_1;
  (*(code *)PTR_FUN_06015bdc)(PTR_DAT_06015bd8);
  puVar2 = PTR_FUN_06015be4;
  puVar1 = PTR_FUN_06015be0;
  do {
    iVar3 = (*(code *)puVar1)(uStack_10,0x17,&local_14);
    if (iVar3 == -5) {
      return 0xfffffff9;
    }
    iVar3 = (*(code *)puVar2)(iVar3);
    if (iVar3 == -0xc) {
      return 0xffffffea;
    }
    if (iVar3 == -0x10) {
      return 0xffffffe7;
    }
  } while (iVar3 != 0);
  iVar3 = (*(code *)PTR_FUN_06015be8)();
  if (iVar3 == -0x10) {
    local_14 = 0xffffffe7;
  }
  else if (iVar3 != 0) {
    local_14 = 0xffffffff;
  }
  return local_14;
}
