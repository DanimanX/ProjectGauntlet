/* ROM 0x0601558A  FUN_0601558a  size=0x48 */
// @func 0x0601558A DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_0601558a(void)

{
  int *piVar1;
  byte *pbVar2;
  byte *pbVar3;
  byte *pbVar4;
  int *piVar5;
  int *piVar6;
  uint uVar7;
  
  piVar6 = (int *)DAT_0601566c;
  piVar5 = (int *)DAT_06015668;
  pbVar4 = (byte *)DAT_06015664;
  pbVar3 = (byte *)DAT_06015660;
  pbVar2 = (byte *)DAT_06015658;
  piVar1 = (int *)DAT_06015650;
  for (uVar7 = 0; uVar7 < *pbVar3; uVar7 = uVar7 + 1) {
    *(undefined1 *)((*pbVar4 + 2) * *piVar5 + *piVar6 + uVar7 + 2) =
         *(undefined1 *)(*piVar1 + *pbVar2 * uVar7);
  }
  return;
}
