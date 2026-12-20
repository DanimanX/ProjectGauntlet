/* ROM 0x06012B28  FUN_06012b28  size=0xC */
// @func 0x06012B28 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_06012b28(void)

{
  int in_r0;
  
                    /* WARNING: Could not recover jumptable at 0x06012b30. Too many branches */
                    /* WARNING: Treating indirect jump as call */
  (**(code **)(PTR_PTR_06012b34 + in_r0))();
  return;
}
