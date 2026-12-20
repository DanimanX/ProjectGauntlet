/* ROM 0x060185B6  FUN_060185b6  size=0x20 */
// @func 0x060185B6 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

int FUN_060185b6(void)

{
  int iVar1;
  
  FUN_060185ae(PTR_DAT_0601873c);
  do {
    iVar1 = FUN_0601840c();
  } while (iVar1 == 1);
  FUN_060185ae(0);
  return iVar1;
}
