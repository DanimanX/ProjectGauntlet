/* Bezel artwork decoding (stb_image, public domain). */
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO_WARNINGS
#include "stb_image.h"
#include "image.h"

uint8_t *fh_image_load(const char *path, int *w, int *h)
{
    int n;
    return stbi_load(path, w, h, &n, 4);
}

void fh_image_free(uint8_t *px)
{
    stbi_image_free(px);
}
