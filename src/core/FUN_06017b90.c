/* ROM 0x06017B90  FUN_06017b90  size=0x2A */
// @func 0x06017B90 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_06017b90(int *param_1)

{
  int iVar1;
  
  iVar1 = 0;
  do {
    if (*(char *)(iVar1 + *DAT_06017d00) == '\0') {
      *(undefined1 *)(iVar1 + *DAT_06017d00) = 1;
      *param_1 = iVar1;
      return 0;
    }
    iVar1 = iVar1 + 1;
  } while (iVar1 < 0x18);
  *param_1 = -1;
  return 0xfffffffc;
}
