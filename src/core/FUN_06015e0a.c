/* ROM 0x06015E0A  FUN_06015e0a  size=0x1C */
// @func 0x06015E0A DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_06015e0a(undefined4 param_1, undefined4 *param_2)

{
  undefined4 uVar1;
  undefined4 local_10;
  undefined4 *puStack_c;
  
  puStack_c = param_2;
  uVar1 = FUN_06015c6a(param_1,&local_10,4);
  *param_2 = uVar1;
  return local_10;
}
