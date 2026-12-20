/* FireHearth recomp: Saturn video output shared by the host and the renderers. */
#ifndef FH_SATURN_VIDEO_H
#define FH_SATURN_VIDEO_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* Display mode the game uses for menus, field and battle (VDP2 320x224 NTSC). The renderers
 * produce SAT_WIDTH*scale x SAT_HEIGHT*scale pixels; other modes are scaled into this frame. */
#define SAT_WIDTH 320
#define SAT_HEIGHT 224

/* Phase-1 placeholder until the VDP1/VDP2 renderers exist: SMPTE-style colour bars in
 * 0xAARRGGBB, SAT_WIDTH x SAT_HEIGHT. */
void sat_test_card(uint32_t *px);

#ifdef __cplusplus
}
#endif
#endif
