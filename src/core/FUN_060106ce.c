/* ROM 0x060106CE  FUN_060106ce  size=0x74 */
// @func 0x060106CE DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_060106ce(void)

{
  undefined2 *puVar1;
  int iVar2;
  undefined2 *puVar3;
  int iVar4;
  int iVar5;
  int iVar6;
  
  iVar2 = DAT_06010770;
  puVar1 = DAT_0601076c;
  iVar6 = 0;
  puVar3 = DAT_0601076c + 0x11;
  iVar5 = 0;
  *DAT_0601076c = 1;
  puVar1[1] = *(undefined2 *)(iVar2 + 0x1c);
  puVar1[0x12] = 0;
  puVar1[4] = 0;
  *puVar3 = *(undefined2 *)(iVar2 + 0x1a);
  iVar4 = 0;
  puVar1[0x16] = 0;
  do {
    *(undefined2 *)((int)puVar1 + iVar4 + 0x30) = 0;
    iVar6 = iVar6 + 1;
    *(undefined2 *)((int)puVar1 + iVar4 + 0x32) = *(undefined2 *)(iVar5 + iVar2 + 0x26);
    *(undefined2 *)((int)puVar1 + iVar4 + 0x34) = 0;
    *(undefined4 *)((int)puVar1 + iVar4 + 0x38) = 0;
    iVar5 = iVar5 + 2;
    *(undefined4 *)((int)puVar1 + iVar4 + 0x3c) = 0;
    iVar4 = iVar4 + 0x10;
  } while (iVar6 < 7);
  return;
}
