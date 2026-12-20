/* ROM 0x0601113E  FUN_0601113e  size=0x88 */
// @func 0x0601113E DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_0601113e(undefined4 param_1, undefined4 param_2, int param_3)

{
  int *piVar1;
  int iVar2;
  int iVar3;
  undefined1 auStack_30 [28];
  int iStack_14;
  
  piVar1 = DAT_060112c8;
  iVar3 = *DAT_060112c0;
  if (*(short *)(iVar3 * 4 + DAT_060112c4) == 0) {
    iVar2 = 1;
  }
  else {
    iVar2 = (**(code **)(*DAT_060112c8 + 0xc))(iVar3,0,(char)((char)iVar3 * '\x18') + DAT_060112cc);
    if (iVar2 == 0) {
      iVar2 = (**(code **)(*piVar1 + 0x1c))(iVar3,param_1,1,auStack_30);
      if (iVar2 == 1) {
        if (iStack_14 == param_3) {
          iVar2 = (**(code **)(*piVar1 + 0x14))(iVar3,param_1,param_2);
        }
        else {
          iVar2 = -1;
        }
      }
      else {
        iVar2 = 5;
      }
    }
  }
  return iVar2;
}
