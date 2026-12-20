/* ROM 0x06017FD0  FUN_06017fd0  size=0x1E */
// @func 0x06017FD0 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_06017fd0(int param_1)

{
  if ((*(int *)(*DAT_060180ac + (int)DAT_060180a6) != 0) &&
     (*(int *)(*DAT_060180ac + (int)DAT_060180a8) == param_1)) {
    return 0;
  }
  return 1;
}
