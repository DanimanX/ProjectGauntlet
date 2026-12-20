/* ROM 0x06017BBA  FUN_06017bba  size=0x80 */
// @func 0x06017BBA DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined4 FUN_06017bba(int param_1)

{
  int iVar1;
  
  if (*DAT_06017d04 == -0x10) {
    *DAT_06017d04 = 0;
  }
  if ((-1 < param_1) && (param_1 < 0x18)) {
    if (*(char *)(param_1 + *DAT_06017d00) != '\x01') {
      return 0xfffffff9;
    }
    FUN_06017f60(param_1,0,0xffffffff);
    FUN_060185ae(PTR_DAT_06017d08);
    while( true ) {
      iVar1 = FUN_0601840c();
      if (iVar1 == 3) {
        return 0xfffffff4;
      }
      if (iVar1 == 2) break;
      iVar1 = FUN_06017fd0(param_1);
      if (iVar1 == 1) {
        FUN_060185ae(0);
        *(undefined1 *)(param_1 + *DAT_06017d00) = 0;
        return 0;
      }
    }
    return 0xfffffff0;
  }
  return 0xfffffffa;
}
