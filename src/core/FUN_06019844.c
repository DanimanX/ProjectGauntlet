/* ROM 0x06019844  FUN_06019844  size=0x28 */
// @func 0x06019844 DECOMPILED
#include "sh2.h"

struct Pkt_06019844 {
    u32 w0;
    u32 w1;
};

extern void FUN_060190c0(s32 cmd, void *pkt);

void FUN_06019844(u8 id, u32 val)
{
    struct Pkt_06019844 pkt;

    pkt.w0 = 0;
    pkt.w1 = 0;
    *(u8 *)&pkt.w0 = 0x71;
    pkt.w1 = val;
    *(u8 *)&pkt.w1 = id;
    FUN_060190c0(0x200, &pkt);
}
