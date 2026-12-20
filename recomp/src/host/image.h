#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Decode a JPEG/PNG file to tightly packed RGBA8. Free with fh_image_free. NULL on error. */
uint8_t *fh_image_load(const char *path, int *w, int *h);
void fh_image_free(uint8_t *px);
#ifdef __cplusplus
}
#endif
