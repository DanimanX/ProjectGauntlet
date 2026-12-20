/* ROM 0x060194DA  FUN_060194da  size=0x44 */
// @func 0x060194DA DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_060194da(u32 param_1, uint *param_2)

{
  undefined4 uVar1;
  undefined1 auStack_20 [6];
  ushort uStack_1a;
  undefined4 local_18;
  int iStack_14;
  
  local_18 = 0x51000000;
  iStack_14 = (uint)param_1 << 0x18;
  uVar1 = (*(code *)PTR_FUN_06019680)(0,&local_18,auStack_20);
  *param_2 = (uint)uStack_1a;
  return uVar1;
}
