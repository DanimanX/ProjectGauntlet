/* ROM 0x06010774  FUN_06010774  size=0x30 */
// @func 0x06010774 DECOMPILED
#include "sh2.h"

struct st_10774 {
    u16 f00;
    u16 f02;
    u16 f04;
    u16 f06;
    u16 f08;
    u16 f0a;
    u16 f0c;
    u16 f0e;
    u16 f10;
    u16 f12;
    u16 f14;
    u16 f16;
    u16 f18;
    u16 f1a;
    u16 f1c;
    u16 f1e;
    u16 f20;
};

#define G_0601AB6C (*(volatile struct st_10774 *)0x0601AB6C)

void FUN_06010774(void)
{
    volatile struct st_10774 *p = &G_0601AB6C;
    p->f06 = 0;
    p->f0a = 256;
    p->f0c = 512;
    p->f0e = 0;
    p->f10 = 0;
    p->f12 = 0;
    p->f14 = 0;
    p->f16 = 0;
    p->f18 = 0;
    p->f1a = 1024;
    p->f1c = 32;
    p->f1e = 8;
    p->f20 = 0;
}
