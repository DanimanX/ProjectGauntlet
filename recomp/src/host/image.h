#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Decode a JPEG/PNG file to tightly packed RGBA8. Free with fh_image_free. NULL on error. */
uint8_t *fh_image_load(const char *path, int *w, int *h);
void fh_image_free(uint8_t *px);
/* Save tightly packed RGBA8 pixels as a standard PNG file. Returns 0 on success, -1 on error. */
int fh_image_save_png(const char *path, const uint8_t *rgba, int w, int h);
#ifdef __cplusplus
}
#endif
