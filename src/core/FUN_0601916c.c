/* ROM 0x0601916C  FUN_0601916c  size=0x1E */
// @func 0x0601916C DECOMPILED
#include "sh2.h"

struct Src_0601916c {
    u8 a;
    u8 b;
    u8 c;
    u8 d;
    u32 e;
};

struct Dst_0601916c {
    u8 a;
    u8 pad[3];
    u8 b;
    u8 c;
    u8 d;
    u8 e;
    u32 f;
};

void FUN_0601916c(struct Src_0601916c *src, struct Dst_0601916c *dst)
{
    dst->a = src->a;
    dst->b = src->b;
    dst->c = src->c;
    dst->d = src->d;
    dst->e = *(u8 *)&src->e;
    dst->f = src->e & 0x00FFFFFFUL;
}
