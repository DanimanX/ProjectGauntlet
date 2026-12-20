/* ROM 0x06011654  FUN_06011654  size=0x1A */
// @func 0x06011654 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

u32 FUN_06011654(void)

{
  if ((code *)*DAT_06011688 != (code *)0x0) {
    (*(code *)*DAT_06011688)();
  }
                    /* WARNING: Could not recover jumptable at 0x0601166a. Too many branches */
                    /* WARNING: Treating indirect jump as call */
  (*(code *)*DAT_0601168c)();
  return 0;
  return 0;
}
