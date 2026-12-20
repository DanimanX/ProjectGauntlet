/* ROM 0x060155D2  FUN_060155d2  size=0x54 */
// @func 0x060155D2 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_060155d2(void)

{
  undefined2 uVar1;
  undefined1 *puVar2;
  undefined4 *puVar3;
  int *piVar4;
  
  puVar2 = DAT_06015678;
  *DAT_06015670 = 1;
  *DAT_06015674 = 0;
  *puVar2 = 0;
  puVar2 = DAT_06015680;
  *DAT_0601567c = 0;
  *puVar2 = 0;
  puVar2 = DAT_06015688;
  *DAT_06015684 = 0;
  *puVar2 = 0;
  puVar3 = DAT_0601568c;
  *DAT_06015668 = 0;
  *puVar3 = 0;
  puVar3 = DAT_06015694;
  *DAT_06015690 = 0;
  *puVar3 = 0;
  uVar1 = DAT_0601564a;
  *DAT_06015698 = 0;
  piVar4 = DAT_0601569c;
  *(char *)*DAT_0601569c = (char)uVar1;
  *(undefined1 *)(*piVar4 + 1) = 0;
  *(char *)(*piVar4 + 2) = (char)uVar1;
  *(undefined1 *)(*piVar4 + 3) = 0;
  return;
}
