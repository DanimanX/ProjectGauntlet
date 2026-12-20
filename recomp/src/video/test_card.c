#include "saturn_video.h"

void sat_test_card(uint32_t *px)
{
    static const uint32_t bars[7] = { 0xFFC0C0C0u, 0xFFC0C000u, 0xFF00C0C0u, 0xFF00C000u,
                                      0xFFC000C0u, 0xFFC00000u, 0xFF0000C0u };
    int x, y;
    for (y = 0; y < SAT_HEIGHT; y++)
        for (x = 0; x < SAT_WIDTH; x++) {
            uint32_t c;
            if (y < SAT_HEIGHT * 2 / 3)
                c = bars[x * 7 / SAT_WIDTH];
            else if (y < SAT_HEIGHT * 3 / 4)
                c = bars[6 - x * 7 / SAT_WIDTH] & 0xFF3F3F3Fu;
            else {
                uint32_t g = (uint32_t)(x * 255 / (SAT_WIDTH - 1));
                c = 0xFF000000u | g << 16 | g << 8 | g;
            }
            px[y * SAT_WIDTH + x] = c;
        }
}
