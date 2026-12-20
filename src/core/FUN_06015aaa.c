/* ROM 0x06015AAA  FUN_06015aaa  size=0x14 */
// @func 0x06015AAA DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

undefined1 FUN_06015aaa(int param_1, int param_2)

{
  return *(undefined1 *)(param_1 * 0x18 + param_2 + 0xb);
}
