/* FireHearth recomp: empty native code table, used when the build was configured without a
 * disc (-DFH_DISC=...). The machine then runs everything through the interpreter. */
#include "native.h"

const fh_native_block_t fh_native_blocks[1] = {{0, 0, 0, 0}};
const int fh_native_block_count = 0;
const uint32_t fh_native_image_addr = 0, fh_native_image_size = 0, fh_native_image_crc = 0;
const fh_native_overlay_t fh_native_overlays[1] = {{0, 0, 0, 0, 0, 0}};
const int fh_native_overlay_count = 0;
