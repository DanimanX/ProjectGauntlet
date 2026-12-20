/* ROM 0x06017C3A  FUN_06017c3a  size=0x26 */
// @func 0x06017C3A DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

uint FUN_06017c3a(void)

{
  uint local_8 [2];
  
  (*(code *)PTR_FUN_06017d0c)(0,local_8);
  (*(code *)PTR_FUN_06017d0c)(local_8[0],local_8);
  return local_8[0] & DAT_06017d10;
}
