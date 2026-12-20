/* ROM 0x06010E5A  FUN_06010e5a  size=0x42 */
// @func 0x06010E5A DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_06010e5a(int param_1)

{
  int iVar1;
  undefined4 uVar2;
  
  iVar1 = DAT_06010f24;
  *DAT_06010f28 = param_1;
  if (*(short *)(param_1 * 4 + iVar1) != 0) {
    uVar2 = (**(code **)(*DAT_06010f2c + 0xc))
                      (param_1,0,(char)((char)param_1 * '\x18') + DAT_06010f30);
    return uVar2;
  }
  return 1;
}
