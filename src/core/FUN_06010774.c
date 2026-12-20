/* ROM 0x06010774  FUN_06010774  size=0x30 */
// @func 0x06010774 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_06010774(void)

{
  int iVar1;
  
  iVar1 = DAT_06010844;
  *(undefined2 *)(DAT_06010844 + 6) = 0;
  *(undefined2 *)(iVar1 + 10) = DAT_06010836;
  *(undefined2 *)(iVar1 + 0xc) = DAT_06010838;
  *(undefined2 *)(iVar1 + 0xe) = 0;
  *(undefined2 *)(iVar1 + 0x10) = 0;
  *(undefined2 *)(iVar1 + 0x12) = 0;
  *(undefined2 *)(iVar1 + 0x14) = 0;
  *(undefined2 *)(iVar1 + 0x16) = 0;
  *(undefined2 *)(iVar1 + 0x18) = 0;
  *(undefined2 *)(iVar1 + 0x1a) = DAT_0601083a;
  *(undefined2 *)(iVar1 + 0x1c) = 0x20;
  *(undefined2 *)(iVar1 + 0x1e) = 8;
  *(undefined2 *)(iVar1 + 0x20) = 0;
  return;
}
