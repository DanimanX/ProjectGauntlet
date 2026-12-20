/* ROM 0x060143D4  FUN_060143d4  size=0x32 */
// @func 0x060143D4 DECOMPILED
#include "sh2.h"

extern void FUN_06013f24(void *p);
extern void FUN_06013dca(void *p);
extern void FUN_0601746c(void *sub);

struct obj_143d4 {
    u8 pad[12];
    u8 sub[28];
    u8 data[1];
};

void FUN_060143d4(struct obj_143d4 *p)
{
    if (p != 0) {
        void *d = p->data;
        FUN_06013f24(p);
        FUN_06013dca(p);
        FUN_0601746c(d);
    }
}
