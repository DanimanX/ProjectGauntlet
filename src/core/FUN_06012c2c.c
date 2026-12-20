/* ROM 0x06012C2C  FUN_06012c2c  size=0x4A */
// @func 0x06012C2C DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_06012c2c(void)

{
  char *in_r0;
  char cVar1;
  char *in_r1;
  
  if (((uint)in_r1 & 3) == 0 && ((uint)in_r0 & 3) == 0) {
    (*(code *)PTR_FUN_06012c78)();
    return;
  }
  cVar1 = *in_r1;
  while( true ) {
    *in_r0 = cVar1;
    if (cVar1 == '\0') {
      return;
    }
    cVar1 = in_r1[1];
    in_r0[1] = cVar1;
    if (cVar1 == '\0') {
      return;
    }
    cVar1 = in_r1[2];
    in_r0[2] = cVar1;
    if (cVar1 == '\0') {
      return;
    }
    cVar1 = in_r1[3];
    in_r1 = in_r1 + 4;
    in_r0[3] = cVar1;
    if (cVar1 == '\0') break;
    cVar1 = *in_r1;
    in_r0 = in_r0 + 4;
  }
  return;
}
