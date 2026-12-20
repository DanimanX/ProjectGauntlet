/* disc_info: print what disc.c sees on an image (manual check / CI smoke test). */
#include "disc.h"
#include <stdio.h>
#include <stdlib.h>
int main(int argc, char **argv)
{
    disc_t d; char err[256], name[64]; uint32_t lba, size; int i;
    if (argc < 2) { fprintf(stderr, "usage: disc_info <disc.cue|iso>\n"); return 2; }
    if (disc_open(&d, argv[1], err, sizeof err)) { fprintf(stderr, "error: %s\n", err); return 1; }
    printf("product=%s version=%s date=%s area=%s\ntitle=%s\n", d.ip.product, d.ip.version, d.ip.date, d.ip.area, d.ip.title);
    for (i = 0; i < d.ntracks; i++)
        printf("track %02d %s start=%u sectors=%u raw=%d\n", i + 1, d.track[i].audio ? "AUDIO" : "DATA ",
               d.track[i].start_lba, d.track[i].sectors, d.track[i].raw_size);
    if (disc_boot_file(&d, name, sizeof name, &lba, &size)) { fprintf(stderr, "no boot file\n"); return 1; }
    uint8_t *buf = disc_load(&d, lba, size);
    uint32_t crc = buf ? disc_crc32(buf, size) : 0;
    printf("boot=%s lba=%u size=%u crc32=%08x %s\n", name, lba, size, crc,
           crc == DISC_BOOT_CRC32_USA ? "(USA, supported)" : "(unknown build)");
    for (i = 2; i < argc; i++) {
        if (disc_find(&d, argv[i], &lba, &size)) printf("%s: not found\n", argv[i]);
        else printf("%s: lba=%u size=%u\n", argv[i], lba, size);
    }
    free(buf); disc_close(&d); return 0;
}
