/* ROM 0x06017B2E  FUN_06017b2e  size=0x32 */
// @func 0x06017B2E DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_06017b2e(int *param_1)

{
  int iVar1;
  
  iVar1 = 0;
  do {
    if (*(char *)(*DAT_06017d00 + 0x18 + iVar1) == '\0') {
      *(undefined1 *)(*DAT_06017d00 + 0x18 + iVar1) = 1;
      *param_1 = iVar1;
      return 0;
    }
    iVar1 = iVar1 + 1;
  } while (iVar1 < 0x18);
  *param_1 = -1;
  return 0xfffffffd;
}
