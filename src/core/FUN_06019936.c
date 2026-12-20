/* ROM 0x06019936  FUN_06019936  size=0x28 */
// @func 0x06019936 DECOMPILED
#include "sh2.h"

struct Pkt_06019936 {
    u32 w0;
    u32 w1;
};

extern void FUN_06014940(s32 cmd);
extern void FUN_060190c0(s32 cmd, void *pkt);

void FUN_06019936(void)
{
    struct Pkt_06019936 pkt;

    pkt.w0 = 0;
    pkt.w1 = 0;
    *(u8 *)&pkt.w0 = 0x75;
    FUN_06014940(0x200);
    FUN_060190c0(0x200, &pkt);
}
