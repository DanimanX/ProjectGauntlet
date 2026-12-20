/* ROM 0x06010E9C  FUN_06010e9c  size=0x7A */
// @func 0x06010E9C DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_06010e9c(undefined4 param_1)

{
  int iVar1;
  int iVar2;
  
  iVar2 = *DAT_06010f28;
  if (*(short *)(iVar2 * 4 + DAT_06010f24) == 0) {
    return 1;
  }
  iVar1 = (**(code **)(*DAT_06010f2c + 0xc))
                    (iVar2,param_1,(char)((char)iVar2 * '\x18') + DAT_06010f30);
  if (iVar1 == 0) {
    if (*(int *)((char)((char)iVar2 * '\x18') + DAT_06010f34) != 0) {
      return 0;
    }
    return 4;
  }
  return iVar1;
}
