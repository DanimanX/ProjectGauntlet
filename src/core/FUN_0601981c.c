/* ROM 0x0601981C  FUN_0601981c  size=0x28 */
// @func 0x0601981C DECOMPILED
#include "sh2.h"

struct Pkt_0601981c {
    u32 w0;
    u32 w1;
};

extern void FUN_060190c0(s32 cmd, void *pkt);

void FUN_0601981c(u8 id, u32 val)
{
    struct Pkt_0601981c pkt;

    pkt.w0 = 0;
    pkt.w1 = 0;
    *(u8 *)&pkt.w0 = 0x70;
    pkt.w1 = val;
    *(u8 *)&pkt.w1 = id;
    FUN_060190c0(0x200, &pkt);
}
