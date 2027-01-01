/* Bezel & PBR texture pack artwork decoding/encoding (stb_image + minimal PNG writer). */
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO_WARNINGS
#include "stb_image.h"
#include "image.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint8_t *fh_image_load(const char *path, int *w, int *h)
{
    int n;
    return stbi_load(path, w, h, &n, 4);
}

void fh_image_free(uint8_t *px)
{
    stbi_image_free(px);
}

static uint32_t png_crc32(const uint8_t *data, size_t len)
{
    static uint32_t tab[256];
    static int init = 0;
    if (!init) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            tab[i] = c;
        }
        init = 1;
    }
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) c = tab[(c ^ data[i]) & 0xFFu] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

static void put_be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static int write_chunk(FILE *f, const char type[4], const uint8_t *data, size_t len)
{
    uint8_t hdr[8];
    put_be32(hdr, (uint32_t)len);
    memcpy(hdr + 4, type, 4);
    uint8_t *buf = (uint8_t *)malloc(4 + len);
    if (!buf) return -1;
    memcpy(buf, type, 4);
    if (len) memcpy(buf + 4, data, len);
    uint32_t crc = png_crc32(buf, 4 + len);
    free(buf);
    uint8_t crc_be[4];
    put_be32(crc_be, crc);
    if (fwrite(hdr, 1, 8, f) != 8) return -1;
    if (len && fwrite(data, 1, len, f) != len) return -1;
    if (fwrite(crc_be, 1, 4, f) != 4) return -1;
    return 0;
}

int fh_image_save_png(const char *path, const uint8_t *rgba, int w, int h)
{
    if (!path || !rgba || w <= 0 || h <= 0) return -1;
    FILE *f = fopen(path, "wb");
    if (!f) return -1;

    static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (fwrite(sig, 1, 8, f) != 8) { fclose(f); return -1; }

    uint8_t ihdr[13];
    put_be32(ihdr + 0, (uint32_t)w);
    put_be32(ihdr + 4, (uint32_t)h);
    ihdr[8] = 8;  /* bit depth */
    ihdr[9] = 6;  /* RGBA */
    ihdr[10] = 0; /* deflate */
    ihdr[11] = 0; /* filter */
    ihdr[12] = 0; /* no interlace */
    if (write_chunk(f, "IHDR", ihdr, 13) != 0) { fclose(f); return -1; }

    /* Raw scanlines: 1 filter byte (0=None) + w*4 RGBA bytes per row. */
    const size_t row_len = 1u + (size_t)w * 4u;
    const size_t raw_len = row_len * (size_t)h;
    uint8_t *raw = (uint8_t *)malloc(raw_len);
    if (!raw) { fclose(f); return -1; }
    for (int y = 0; y < h; y++) {
        raw[(size_t)y * row_len] = 0;
        memcpy(raw + (size_t)y * row_len + 1u, rgba + (size_t)y * (size_t)w * 4u, (size_t)w * 4u);
    }

    /* Adler-32 over uncompressed scanlines. */
    uint32_t s1 = 1u, s2 = 0u;
    for (size_t i = 0; i < raw_len; i++) {
        s1 = (s1 + raw[i]) % 65521u;
        s2 = (s2 + s1) % 65521u;
    }
    const uint32_t adler = (s2 << 16) | s1;

    /* Zlib stream using uncompressed stored deflate blocks (max 65535 bytes each). */
    const size_t max_blk = 65535u;
    const size_t nblk = (raw_len + max_blk - 1u) / max_blk;
    const size_t zlen = 2u + raw_len + nblk * 5u + 4u;
    uint8_t *zbuf = (uint8_t *)malloc(zlen);
    if (!zbuf) { free(raw); fclose(f); return -1; }
    size_t zp = 0;
    zbuf[zp++] = 0x78; /* CMF: deflate, 32K window */
    zbuf[zp++] = 0x01; /* FLG: no dict, check bits */
    size_t off = 0;
    while (off < raw_len) {
        size_t chunk = raw_len - off;
        if (chunk > max_blk) chunk = max_blk;
        int last = (off + chunk >= raw_len) ? 1 : 0;
        zbuf[zp++] = (uint8_t)(last ? 0x01 : 0x00);
        uint16_t len16 = (uint16_t)chunk;
        uint16_t nlen16 = (uint16_t)(~len16);
        zbuf[zp++] = (uint8_t)(len16 & 0xFFu);
        zbuf[zp++] = (uint8_t)(len16 >> 8);
        zbuf[zp++] = (uint8_t)(nlen16 & 0xFFu);
        zbuf[zp++] = (uint8_t)(nlen16 >> 8);
        memcpy(zbuf + zp, raw + off, chunk);
        zp += chunk;
        off += chunk;
    }
    put_be32(zbuf + zp, adler);
    zp += 4u;
    free(raw);

    int rc = write_chunk(f, "IDAT", zbuf, zp);
    free(zbuf);
    if (rc == 0) rc = write_chunk(f, "IEND", NULL, 0);
    fclose(f);
    return rc;
}
