/* ROM 0x06015508  FUN_06015508  size=0x20 */
// @func 0x06015508 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_06015508(void)

{
  if ((DAT_0601554c <= (byte *)*DAT_06015550) && ((*DAT_0601554c & 0x20) == 0x20)) {
    *DAT_06015548 = 2;
  }
  return;
}
