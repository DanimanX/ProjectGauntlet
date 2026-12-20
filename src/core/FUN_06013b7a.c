/* ROM 0x06013B7A  FUN_06013b7a  size=0x18 */
// @func 0x06013B7A DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_06013b7a(void)

{
  undefined4 uVar1;
  
  uVar1 = *DAT_06013bcc;
  uVar1 = (*(code *)PTR_FUN_06013bd0)();
  return uVar1;
}
