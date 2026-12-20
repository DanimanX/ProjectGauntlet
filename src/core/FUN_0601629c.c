/* ROM 0x0601629C  FUN_0601629c  size=0x36 */
// @func 0x0601629C DECOMPILED
#include "sh2.h"

struct obj_1629c {
    s32 f00;
    s32 f04;
    s32 f08;
    s32 f0c;
    s32 f10;
    s32 f14;
    s32 f18;
    s32 f1c;
    s32 f20;
    s32 f24;
    s32 f28;
    s32 f2c;
    s32 f30;
    s32 f34;
};

extern void FUN_060162de(struct obj_1629c *p, s32 v);
extern void FUN_060162d2(struct obj_1629c *p, s32 v);

struct obj_1629c *FUN_0601629c(struct obj_1629c *p)
{
    p->f00 = 0;
    p->f04 = 0;
    p->f08 = 0;
    p->f0c = 0;
    p->f10 = 0;
    p->f14 = 1;
    p->f18 = 0;
    p->f1c = 0;
    p->f20 = 0;
    FUN_060162de(p, 1);
    p->f34 = 0;
    FUN_060162d2(p, 3);
    return p;
}
