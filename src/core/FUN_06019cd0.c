/* ROM 0x06019CD0  FUN_06019cd0  size=0x32 */
// @func 0x06019CD0 DECOMPILED
#include "sh2.h"

#ifdef __HITACHI__
#include <machine.h>
#else
static inline s32 get_imask(void) { return 0; }
static inline void set_imask(s32 mask) { (void)mask; }
#endif

#define G_0601E918 ((volatile u8 *)0x0601E918)

void FUN_06019cd0(u32 *out, s32 idx)
{
    s32 old_mask;

    old_mask = get_imask();
    set_imask(15);
    *out = G_0601E918[idx];
    set_imask(old_mask);
}
