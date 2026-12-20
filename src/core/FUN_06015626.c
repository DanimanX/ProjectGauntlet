/* ROM 0x06015626  FUN_06015626  size=0x4A */
// @func 0x06015626 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_06015626(void)

{
  char *pcVar1;
  byte *pbVar2;
  undefined1 *puVar3;
  undefined1 *puVar4;
  undefined1 *puVar5;
  
  pbVar2 = (byte *)DAT_060156a4;
  pcVar1 = (char *)DAT_060156a0;
  if (*DAT_060156a0 == '\x04') {
    return 1;
  }
  *DAT_060156a0 = '\x03';
  if ((*pbVar2 & 1) == 1) {
    return 1;
  }
  *pbVar2 = 1;
  puVar4 = (undefined1 *)DAT_060157c4;
  puVar3 = (undefined1 *)DAT_060157bc;
  *DAT_060157c0 = *DAT_060157bc;
  puVar5 = (undefined1 *)DAT_060157c8;
  *puVar4 = puVar3[1];
  *puVar5 = puVar3[2];
  *DAT_060157cc = 0x10;
  *pcVar1 = '\x02';
  return 0;
}
