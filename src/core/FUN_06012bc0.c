/* ROM 0x06012BC0  FUN_06012bc0  size=0x34 */
// @func 0x06012BC0 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_06012bc0(char *param_1, char *param_2, uint param_3)

{
  char cVar1;
  char cVar2;
  uint uVar3;
  
  if (param_3 == 0) {
    return 0;
  }
  uVar3 = 0;
  if (param_3 != 0) {
    do {
      cVar1 = *param_1;
      param_1 = param_1 + 1;
      cVar2 = *param_2;
      param_2 = param_2 + 1;
      if (cVar1 != cVar2) break;
      uVar3 = uVar3 + 1;
    } while (uVar3 < param_3);
  }
  return (uint)(byte)param_1[-1] - (uint)(byte)param_2[-1];
}
