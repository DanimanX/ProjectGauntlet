/* ROM 0x06014B28  FUN_06014b28  size=0x20 */
// @func 0x06014B28 DECOMPILED
#include "sh2.h"

typedef void (*int_set_fn)(s32 num, void *func);
#define G_SYS_SETINT (*(int_set_fn *)0x06000300UL)
#define G_0601E438   ((void **)0x0601E438UL)
#define G_06019F6C   ((void **)0x06019F6CUL)

void FUN_06014b28(s32 idx, void *handler)
{
    G_0601E438[idx] = handler;
    G_SYS_SETINT(idx, G_06019F6C[idx]);
}
