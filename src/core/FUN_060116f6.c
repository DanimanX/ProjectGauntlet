/* ROM 0x060116F6  FUN_060116f6  size=0x1A */
// @func 0x060116F6 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

u32 FUN_060116f6(void)

{
  if ((code *)*DAT_060118d0 != (code *)0x0) {
    (*(code *)*DAT_060118d0)();
  }
                    /* WARNING: Could not recover jumptable at 0x0601170c. Too many branches */
                    /* WARNING: Treating indirect jump as call */
  (*(code *)*DAT_060118e0)();
  return 0;
  return 0;
}
