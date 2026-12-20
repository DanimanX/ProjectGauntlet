/* ROM 0x06010D68  FUN_06010d68  size=0x18 */
// @func 0x06010D68 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_06010d68(void)

{
  if (*DAT_06010d9c == 0) {
    FUN_06010c28();
  }
  return *(undefined4 *)(*DAT_06010d9c + 4);
}
