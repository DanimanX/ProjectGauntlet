/* ROM 0x06013056  FUN_06013056  size=0x90 */
// @func 0x06013056 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_06013056(int param_1)

{
  int iVar1;
  int iVar2;
  undefined4 uVar3;
  int *piVar4;
  
  piVar4 = (int *)(*DAT_060130ec + (int)DAT_060130ea);
  if ((piVar4[2] == 0) || ((-1 < param_1 && (param_1 < piVar4[3])))) {
    iVar1 = (int)FUN_06013d98();
    if (iVar1 == 0) {
      FUN_06013e5c(0xffffffed);
      iVar1 = 0;
    }
    else {
      if (piVar4[2] == 0) {
        uVar3 = 0;
      }
      else if (*piVar4 == 0) {
        uVar3 = (*(code *)PTR_FUN_060130f8)(param_1,piVar4[2]);
      }
      else {
        uVar3 = (*(code *)PTR_FUN_060130fc)(param_1,piVar4[2]);
      }
      iVar1 = FUN_06013f70(iVar1,uVar3,param_1);
      if (iVar1 == 0) {
        FUN_06013e5c(0xfffffff6);
      }
      else {
        iVar2 = FUN_06013e5c(0);
        if (iVar2 < 0) {
          iVar1 = 0;
        }
      }
    }
  }
  else {
    FUN_06013e5c(0xfffffff6);
    iVar1 = 0;
  }
  return iVar1;
}
