/* FireHearth recomp: read-only access to a Saturn disc image (.cue/.bin or .iso).
 *
 * The recompiled game never talks to a CD drive: the CD block is replaced by a
 * high-level layer that serves GFS/CDC requests straight from this image.
 * Data tracks are exposed as 2048-byte logical sectors, audio tracks as raw
 * 2352-byte frames. LBAs are absolute disc positions (track 1 starts at 0),
 * the same numbering the game's FAD values use minus the 150-sector lead-in. */
#ifndef FH_DISC_H
#define FH_DISC_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DISC_MAX_TRACKS 99
#define DISC_SECTOR 2048
#define DISC_RAW_SECTOR 2352

typedef struct {
    char path[1024];
    FILE *fh;
    int audio;              /* 1 = CD-DA */
    int raw_size;           /* bytes per sector in the file: 2048 or 2352 */
    int data_offset;        /* user data offset inside a raw sector: 0, 16 or 24 */
    uint32_t file_lba;      /* sector inside the file where INDEX 01 is */
    uint32_t start_lba;     /* absolute disc LBA of INDEX 01 */
    uint32_t sectors;       /* sectors from INDEX 01 to the end of the track */
} disc_track_t;

typedef struct {
    char product[11];       /* IP.BIN 0x20, e.g. "MK-81089" */
    char version[7];        /* IP.BIN 0x2A */
    char date[9];           /* IP.BIN 0x30, YYYYMMDD */
    char area[11];          /* IP.BIN 0x40, e.g. "U" / "J" */
    char title[113];        /* IP.BIN 0x60 */
} disc_ipbin_t;

typedef struct {
    disc_track_t track[DISC_MAX_TRACKS];
    int ntracks;
    disc_ipbin_t ip;
    uint32_t root_lba, root_size;     /* ISO9660 root directory extent */
} disc_t;

/* Open a .cue sheet or a bare .iso/.bin data image. Returns 0 on success; on
 * failure writes a readable reason to err. */
int disc_open(disc_t *d, const char *path, char *err, size_t errlen);
void disc_close(disc_t *d);

/* Read one 2048-byte logical sector of the data track. Returns 0 on success. */
int disc_read(disc_t *d, uint32_t lba, void *out);

/* Read one raw 2352-byte sector from whichever track holds lba (CD-DA). */
int disc_read_raw(disc_t *d, uint32_t lba, void *out);

/* Track that contains lba, or NULL. */
const disc_track_t *disc_track_at(const disc_t *d, uint32_t lba);

/* Look up a file by ISO9660 path ("0", "CINEPAK/GAME_00.CPK"); case-insensitive,
 * version suffix ";1" ignored. Returns 0 and fills lba/size when found. */
int disc_find(disc_t *d, const char *path, uint32_t *lba, uint32_t *size);

/* The boot executable: Saturn titles boot the first file of the root
 * directory (here a file named "0"). Returns 0 and fills name/lba/size. */
int disc_boot_file(disc_t *d, char *name, size_t namelen, uint32_t *lba, uint32_t *size);

/* Read a whole file into a malloc'd buffer (caller frees). NULL on error. */
uint8_t *disc_load(disc_t *d, uint32_t lba, uint32_t size);

uint32_t disc_crc32(const void *data, size_t len);

/* CRC32 of the Thunder Force V (Japan, T-1811G) boot executable (0KERNEL.BIN). */
#define DISC_BOOT_CRC32_JP  0x381d7eceu
#define DISC_BOOT_CRC32_USA DISC_BOOT_CRC32_JP

#ifdef __cplusplus
}
#endif

#endif
