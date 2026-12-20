/* ROM 0x060192D2  FUN_060192d2  size=0x3E */
// @func 0x060192D2 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_060192d2(u32 param_1, undefined1 *param_2)

{
  undefined3 local_10;
  undefined1 uStack_d;
  undefined3 uStack_c;
  undefined1 uStack_9;
  
  local_10 = CONCAT31(CONCAT21(CONCAT11(0x42,param_2[1]),param_2[2]),param_2[4]);
  uStack_c = CONCAT31(CONCAT21(CONCAT11(param_1,*param_2),param_2[3]),param_2[5]);
  (*(code *)PTR_FUN_06019480)(0x40,&local_10);
  return;
}
