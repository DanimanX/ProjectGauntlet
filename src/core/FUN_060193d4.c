/* ROM 0x060193D4  FUN_060193d4  size=0x34 */
// @func 0x060193D4 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_060193d4(u32 param_1, u32 param_2, u32 param_3, u32 param_4)

{
  undefined3 local_10;
  undefined1 uStack_d;
  int iStack_c;
  
  local_10 = CONCAT31(CONCAT21(CONCAT11(0x46,param_2),param_3),param_4);
  iStack_c = (uint)param_1 << 0x18;
  (*(code *)PTR_FUN_06019480)(0x40,&local_10);
  return;
}
