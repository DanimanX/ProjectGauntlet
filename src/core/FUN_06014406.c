/* ROM 0x06014406  FUN_06014406  size=0x8 */
// @func 0x06014406 MATCHING
#include "sh2.h"

struct inner_4406 {
    u32 a[20];
};

struct outer_4406 {
    u32 h[3];
    struct inner_4406 i;
};

u32 FUN_06014406(struct outer_4406 *o)
{
    struct inner_4406 *p = &o->i;
    return p->a[19];
}
