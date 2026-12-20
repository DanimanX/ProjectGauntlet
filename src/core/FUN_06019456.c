/* ROM 0x06019456  FUN_06019456  size=0x2A */
// @func 0x06019456 DECOMPILED
#include "sh2.h"

struct Pkt_06019456 {
    u8 cmd;
    u8 sub;
    u8 pad[2];
    u8 val;
    u8 pad2[3];
};

extern void FUN_060190c0(s32 cmd, void *pkt);

void FUN_06019456(u8 a, u8 b)
{
    struct Pkt_06019456 pkt;

    *(u32 *)&pkt.cmd = 0;
    *(u32 *)&pkt.val = 0;
    pkt.cmd = 0x48;
    pkt.sub = a;
    pkt.val = b;
    FUN_060190c0(0x40, &pkt);
}
