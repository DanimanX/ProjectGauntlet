/* ROM 0x06019258  FUN_06019258  size=0x2A */
// @func 0x06019258 DECOMPILED
#include "sh2.h"

struct Pkt_06019258 {
    u32 w0;
    u32 w1;
};

extern void FUN_060190c0(s32 cmd, void *pkt);

void FUN_06019258(u8 a, u32 b, u32 c)
{
    struct Pkt_06019258 pkt;

    pkt.w0 = 0;
    pkt.w1 = 0;
    pkt.w0 = b;
    *(u8 *)&pkt.w0 = 0x40;
    pkt.w1 = c;
    *(u8 *)&pkt.w1 = a;
    FUN_060190c0(0x40, &pkt);
}
