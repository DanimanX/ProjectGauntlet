/* ROM 0x06014AA8  FUN_06014aa8  size=0x30 */
// @func 0x06014AA8 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_06014aa8(uint param_1, uint *param_2)

{
  int iVar1;
  
  iVar1 = 0;
  do {
    if ((*DAT_06014b14 & param_1) != 0) {
      *param_2 = (uint)*DAT_06014b14;
      return 0;
    }
    iVar1 = iVar1 + 1;
  } while (iVar1 < (int)PTR_DAT_06014b18);
  return 0xfffffffd;
}
