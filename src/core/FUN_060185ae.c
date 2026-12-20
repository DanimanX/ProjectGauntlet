/* ROM 0x060185AE  FUN_060185ae  size=0x8 */
// @func 0x060185AE DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_060185ae(undefined4 param_1)

{
  *(undefined4 *)(*DAT_06018738 + 0x3c) = param_1;
  return;
}
