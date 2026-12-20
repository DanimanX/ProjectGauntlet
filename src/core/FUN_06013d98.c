/* ROM 0x06013D98  FUN_06013d98  size=0x32 */
// @func 0x06013D98 DECOMPILED
#include "sh2.h"

struct entry_13d98 {
    s32 used;
    u8 pad[164];
};

struct st_13d98 {
    s32 count;
    u8 pad[0x0C5C];
    struct entry_13d98 entries[1];
};

#define G_0601E428 (*(struct st_13d98 **)0x0601E428)

struct entry_13d98 *FUN_06013d98(void)
{
    struct st_13d98 *st = G_0601E428;
    struct entry_13d98 *e = st->entries;
    s32 i;

    for (i = 0; i < st->count; i++, e++) {
        if (e->used == 0) {
            break;
        }
    }
    if (i == st->count) {
        return 0;
    }
    e->used = 1;
    return e;
}
