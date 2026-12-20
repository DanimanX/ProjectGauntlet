/* ROM 0x060191B4  FUN_060191b4  size=0x26 */
// @func 0x060191B4 DECOMPILED
#include "sh2.h"

struct Pkt_060191b4 {
    u32 w0;
    u32 w1;
};

extern void FUN_060190c0(s32 cmd, void *pkt);

void FUN_060191b4(u8 val)
{
    struct Pkt_060191b4 pkt;

    pkt.w0 = 0;
    pkt.w1 = 0;
    *(u8 *)&pkt.w0 = 0x30;
    *(u8 *)&pkt.w1 = val;
    FUN_060190c0(0x40, &pkt);
}
