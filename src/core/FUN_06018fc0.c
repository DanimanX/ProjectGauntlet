/* ROM 0x06018FC0  FUN_06018fc0  size=0x22 */
// @func 0x06018FC0 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_06018fc0(void)

{
  char local_10 [16];
  
  (*(code *)PTR_thunk_FUN_06019134_06019004)(local_10);
  *(char *)(*DAT_06019000 + 0x40) = local_10[0];
  return (int)local_10[0];
}
