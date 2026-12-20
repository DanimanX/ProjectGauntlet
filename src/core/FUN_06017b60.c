/* ROM 0x06017B60  FUN_06017b60  size=0x30 */
// @func 0x06017B60 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_06017b60(int param_1)

{
  if ((-1 < param_1) && (param_1 < 0x18)) {
    if (*(char *)(param_1 + *DAT_06017d00 + 0x18) != '\x01') {
      return 0xfffffff9;
    }
    *(undefined1 *)(param_1 + *DAT_06017d00 + 0x18) = 0;
    return 0;
  }
  return 0xfffffffa;
}
