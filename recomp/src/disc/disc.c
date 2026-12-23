/* FireHearth recomp: Saturn disc image reader. See disc.h. */
#include "disc.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

static void set_err(char *err, size_t errlen, const char *fmt, ...)
{
    va_list ap;
    if (!err || !errlen)
        return;
    va_start(ap, fmt);
    vsnprintf(err, errlen, fmt, ap);
    va_end(ap);
}

static long file_size(FILE *f)
{
    long cur = ftell(f), sz;
    fseek(f, 0, SEEK_END);
    sz = ftell(f);
    fseek(f, cur, SEEK_SET);
    return sz;
}

static void dir_of(const char *path, char *out, size_t n)
{
    const char *s1 = strrchr(path, '/');
    const char *s2 = strrchr(path, '\\');
    const char *s = s1 > s2 ? s1 : s2;
    size_t len = s ? (size_t)(s - path + 1) : 0;
    if (len >= n)
        len = n - 1;
    memcpy(out, path, len);
    out[len] = 0;
}

static int ends_with_ci(const char *s, const char *suffix)
{
    size_t a = strlen(s), b = strlen(suffix), i;
    if (b > a)
        return 0;
    for (i = 0; i < b; i++)
        if (tolower((unsigned char)s[a - b + i]) != tolower((unsigned char)suffix[i]))
            return 0;
    return 1;
}

static int geometry(const char *mode, int *raw, int *off, int *audio)
{
    *audio = 0;
    if (!strncmp(mode, "AUDIO", 5)) { *raw = 2352; *off = 0; *audio = 1; return 0; }
    if (!strcmp(mode, "MODE1/2048") || !strcmp(mode, "MODE2/2048")) { *raw = 2048; *off = 0; return 0; }
    if (!strcmp(mode, "MODE1/2352")) { *raw = 2352; *off = 16; return 0; }
    if (!strcmp(mode, "MODE2/2352")) { *raw = 2352; *off = 24; return 0; }
    return -1;
}

/* ------------------------------------------------------------------ cue */

static int parse_cue(disc_t *d, const char *cue, char *err, size_t errlen)
{
    FILE *f = fopen(cue, "r");
    char line[1200], base[1024], cur_file[1024] = "";
    FILE *cur_fh = NULL;
    uint32_t abs_lba = 0;          /* absolute LBA where the current file starts */
    int ti = -1;

    if (!f) {
        set_err(err, errlen, "cannot open %s", cue);
        return -1;
    }
    dir_of(cue, base, sizeof base);

    while (fgets(line, sizeof line, f)) {
        char *p = line;
        while (*p == ' ' || *p == '\t')
            p++;
        if (!strncmp(p, "FILE", 4)) {
            char *q1 = strchr(p, '"'), *q2 = q1 ? strchr(q1 + 1, '"') : NULL;
            char name[1024];
            if (!q1 || !q2) {
                set_err(err, errlen, "malformed FILE line in %s", cue);
                goto fail;
            }
            /* The previous file's length moves the absolute position on. */
            if (cur_fh) {
                if (ti >= 0) {
                    long sz = file_size(cur_fh);
                    abs_lba += (uint32_t)(sz / d->track[ti].raw_size);
                }
                fclose(cur_fh);
                cur_fh = NULL;
            }
            snprintf(name, sizeof name, "%.*s", (int)(q2 - q1 - 1), q1 + 1);
            {
                const char *prefix = name[0] == '/' ? "" : base;
                size_t lp = strlen(prefix), ln = strlen(name);
                if (lp + ln >= sizeof cur_file) {
                    set_err(err, errlen, "track path too long in %s", cue);
                    goto fail;
                }
                memcpy(cur_file, prefix, lp);
                memcpy(cur_file + lp, name, ln + 1);
            }
            cur_fh = fopen(cur_file, "rb");
            if (!cur_fh) {
                set_err(err, errlen, "cannot open track file %s", cur_file);
                goto fail;
            }
        } else if (!strncmp(p, "TRACK", 5)) {
            char mode[32] = "";
            int num = 0;
            disc_track_t *t;
            if (sscanf(p, "TRACK %d %31s", &num, mode) != 2 || !cur_fh) {
                set_err(err, errlen, "malformed TRACK line in %s", cue);
                goto fail;
            }
            if (++ti >= DISC_MAX_TRACKS)
                goto fail;
            t = &d->track[ti];
            memset(t, 0, sizeof *t);
            if (geometry(mode, &t->raw_size, &t->data_offset, &t->audio)) {
                set_err(err, errlen, "unsupported track mode %s", mode);
                goto fail;
            }
            snprintf(t->path, sizeof t->path, "%s", cur_file);
            /* Each track keeps its own handle so audio and data reads can interleave. */
            t->fh = fopen(cur_file, "rb");
            t->start_lba = abs_lba;
            d->ntracks = ti + 1;
        } else if (!strncmp(p, "INDEX", 5) && ti >= 0) {
            int idx, mm, ss, ff;
            if (sscanf(p, "INDEX %d %d:%d:%d", &idx, &mm, &ss, &ff) == 4 && idx == 1) {
                uint32_t rel = (uint32_t)((mm * 60 + ss) * 75 + ff);
                d->track[ti].file_lba = rel;
                d->track[ti].start_lba = abs_lba + rel;
            }
        }
    }
    fclose(f);
    if (cur_fh)
        fclose(cur_fh);

    /* Track lengths: to the next track in the same file, or to the end of file. */
    for (ti = 0; ti < d->ntracks; ti++) {
        disc_track_t *t = &d->track[ti];
        long sz = t->fh ? file_size(t->fh) : 0;
        uint32_t end = (uint32_t)(sz / t->raw_size);
        if (ti + 1 < d->ntracks && !strcmp(d->track[ti + 1].path, t->path))
            end = d->track[ti + 1].file_lba;
        t->sectors = end > t->file_lba ? end - t->file_lba : 0;
    }
    if (d->ntracks == 0) {
        set_err(err, errlen, "no tracks in %s", cue);
        return -1;
    }
    return 0;
fail:
    fclose(f);
    if (cur_fh)
        fclose(cur_fh);
    if (err && !err[0])
        set_err(err, errlen, "cannot parse %s", cue);
    return -1;
}

/* Bare image: try the three data geometries and keep the one with a PVD. */
static int open_bare(disc_t *d, const char *path, char *err, size_t errlen)
{
    static const int geo[3][2] = { { 2048, 0 }, { 2352, 16 }, { 2352, 24 } };
    FILE *f = fopen(path, "rb");
    long sz;
    int g;

    if (!f) {
        set_err(err, errlen, "cannot open %s", path);
        return -1;
    }
    sz = file_size(f);
    for (g = 0; g < 3; g++) {
        uint8_t pvd[8];
        if (sz % geo[g][0])
            continue;
        fseek(f, 16L * geo[g][0] + geo[g][1], SEEK_SET);
        if (fread(pvd, 1, 8, f) == 8 && pvd[0] == 1 && !memcmp(pvd + 1, "CD001", 5)) {
            disc_track_t *t = &d->track[0];
            memset(t, 0, sizeof *t);
            snprintf(t->path, sizeof t->path, "%s", path);
            t->fh = f;
            t->raw_size = geo[g][0];
            t->data_offset = geo[g][1];
            t->sectors = (uint32_t)(sz / geo[g][0]);
            d->ntracks = 1;
            return 0;
        }
    }
    fclose(f);
    set_err(err, errlen, "%s: no ISO9660 volume found", path);
    return -1;
}

/* --------------------------------------------------------------- access */

const disc_track_t *disc_track_at(const disc_t *d, uint32_t lba)
{
    int i;
    for (i = 0; i < d->ntracks; i++) {
        const disc_track_t *t = &d->track[i];
        if (lba >= t->start_lba && lba < t->start_lba + t->sectors)
            return t;
    }
    return NULL;
}

int disc_read(disc_t *d, uint32_t lba, void *out)
{
    const disc_track_t *t = &d->track[0];
    long pos;
    if (t->audio || lba < t->start_lba || lba >= t->start_lba + t->sectors || !t->fh)
        return -1;
    pos = (long)(t->file_lba + (lba - t->start_lba)) * t->raw_size + t->data_offset;
    if (fseek(t->fh, pos, SEEK_SET))
        return -1;
    return fread(out, 1, DISC_SECTOR, t->fh) == DISC_SECTOR ? 0 : -1;
}

int disc_read_raw(disc_t *d, uint32_t lba, void *out)
{
    const disc_track_t *t = disc_track_at(d, lba);
    long pos;
    if (!t || !t->fh || t->raw_size != DISC_RAW_SECTOR)
        return -1;
    pos = (long)(t->file_lba + (lba - t->start_lba)) * t->raw_size;
    if (fseek(t->fh, pos, SEEK_SET))
        return -1;
    return fread(out, 1, DISC_RAW_SECTOR, t->fh) == DISC_RAW_SECTOR ? 0 : -1;
}

uint8_t *disc_load(disc_t *d, uint32_t lba, uint32_t size)
{
    uint8_t *buf = (uint8_t *)malloc(size ? size : 1), sec[DISC_SECTOR];
    uint32_t done = 0;
    if (!buf)
        return NULL;
    while (done < size) {
        uint32_t n = size - done < DISC_SECTOR ? size - done : DISC_SECTOR;
        if (disc_read(d, lba++, sec)) {
            free(buf);
            return NULL;
        }
        memcpy(buf + done, sec, n);
        done += n;
    }
    return buf;
}

/* -------------------------------------------------------------- ISO9660 */

static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

/* Compare an ISO name (may carry ";1" and a trailing '.') with a wanted name. */
static int iso_name_eq(const uint8_t *iso, int len, const char *want, size_t wlen)
{
    int n = len, i;
    for (i = 0; i < len; i++)
        if (iso[i] == ';') { n = i; break; }
    if (n > 0 && iso[n - 1] == '.')
        n--;
    if ((size_t)n != wlen)
        return 0;
    for (i = 0; i < n; i++)
        if (toupper(iso[i]) != toupper((unsigned char)want[i]))
            return 0;
    return 1;
}

/* Walk one directory extent; cb returns nonzero to stop. */
typedef int (*dir_cb)(const uint8_t *rec, void *ctx);

static int walk_dir(disc_t *d, uint32_t lba, uint32_t size, dir_cb cb, void *ctx)
{
    uint8_t sec[DISC_SECTOR];
    uint32_t off;
    for (off = 0; off < size; off += DISC_SECTOR) {
        uint32_t i = 0;
        if (disc_read(d, lba + off / DISC_SECTOR, sec))
            return -1;
        while (i < DISC_SECTOR) {
            uint8_t len = sec[i];
            if (len == 0)
                break;              /* records never cross sectors: rest is padding */
            if (sec[i + 32] > 1 || (sec[i + 33] > 1))   /* skip "." and ".." */
                if (cb(sec + i, ctx))
                    return 1;
            i += len;
        }
    }
    return 0;
}

struct find_ctx { const char *name; size_t len; uint32_t lba, size; int is_dir, found; };

static int find_cb(const uint8_t *rec, void *vctx)
{
    struct find_ctx *c = (struct find_ctx *)vctx;
    if (!iso_name_eq(rec + 33, rec[32], c->name, c->len))
        return 0;
    c->lba = le32(rec + 2);
    c->size = le32(rec + 10);
    c->is_dir = (rec[25] & 2) != 0;
    c->found = 1;
    return 1;
}

int disc_find(disc_t *d, const char *path, uint32_t *lba, uint32_t *size)
{
    uint32_t dl = d->root_lba, ds = d->root_size;
    const char *p = path;
    while (*p == '/')
        p++;
    while (*p) {
        const char *slash = strchr(p, '/');
        struct find_ctx c;
        memset(&c, 0, sizeof c);
        c.name = p;
        c.len = slash ? (size_t)(slash - p) : strlen(p);
        if (walk_dir(d, dl, ds, find_cb, &c) < 0 || !c.found)
            return -1;
        if (!slash) {
            if (c.is_dir)
                return -1;
            if (lba) *lba = c.lba;
            if (size) *size = c.size;
            return 0;
        }
        if (!c.is_dir)
            return -1;
        dl = c.lba;
        ds = c.size;
        p = slash + 1;
    }
    return -1;
}

struct first_ctx { char *name; size_t namelen; uint32_t lba, size; int found; };

static int first_cb(const uint8_t *rec, void *vctx)
{
    struct first_ctx *c = (struct first_ctx *)vctx;
    int n = rec[32], i;
    if (rec[25] & 2)
        return 0;                   /* directory */
    for (i = 0; i < n; i++)
        if (rec[33 + i] == ';') { n = i; break; }
    if ((size_t)n >= c->namelen)
        n = (int)c->namelen - 1;
    memcpy(c->name, rec + 33, (size_t)n);
    c->name[n] = 0;
    c->lba = le32(rec + 2);
    c->size = le32(rec + 10);
    c->found = 1;
    return 1;
}

int disc_boot_file(disc_t *d, char *name, size_t namelen, uint32_t *lba, uint32_t *size)
{
    struct first_ctx c;
    char dummy[64];
    memset(&c, 0, sizeof c);
    c.name = name ? name : dummy;
    c.namelen = name ? namelen : sizeof dummy;
    if (walk_dir(d, d->root_lba, d->root_size, first_cb, &c) < 0 || !c.found)
        return -1;
    if (lba) *lba = c.lba;
    if (size) *size = c.size;
    return 0;
}

/* ----------------------------------------------------------------- open */

static void copy_field(char *dst, size_t cap, const uint8_t *src, size_t len)
{
    size_t n = len < cap - 1 ? len : cap - 1;
    memcpy(dst, src, n);
    dst[n] = 0;
    while (n > 0 && (dst[n - 1] == ' ' || dst[n - 1] == 0))
        dst[--n] = 0;
}

int disc_open(disc_t *d, const char *path, char *err, size_t errlen)
{
    uint8_t sec[DISC_SECTOR];
    int rc;

    memset(d, 0, sizeof *d);
    if (err && errlen)
        err[0] = 0;
    rc = ends_with_ci(path, ".cue") ? parse_cue(d, path, err, errlen) : open_bare(d, path, err, errlen);
    if (rc) {
        disc_close(d);
        return -1;
    }
    if (d->track[0].audio) {
        set_err(err, errlen, "%s: first track is not a data track", path);
        disc_close(d);
        return -1;
    }
    /* IP.BIN lives in the first 16 sectors (system area). */
    if (disc_read(d, 0, sec) || memcmp(sec, "SEGA SEGASATURN", 15)) {
        set_err(err, errlen, "%s: not a Sega Saturn disc (no IP.BIN)", path);
        disc_close(d);
        return -1;
    }
    copy_field(d->ip.product, sizeof d->ip.product, sec + 0x20, 10);
    copy_field(d->ip.version, sizeof d->ip.version, sec + 0x2A, 6);
    copy_field(d->ip.date, sizeof d->ip.date, sec + 0x30, 8);
    copy_field(d->ip.area, sizeof d->ip.area, sec + 0x40, 10);
    copy_field(d->ip.title, sizeof d->ip.title, sec + 0x60, 112);

    if (disc_read(d, 16, sec) || sec[0] != 1 || memcmp(sec + 1, "CD001", 5)) {
        set_err(err, errlen, "%s: no ISO9660 primary volume descriptor", path);
        disc_close(d);
        return -1;
    }
    d->root_lba = le32(sec + 156 + 2);
    d->root_size = le32(sec + 156 + 10);
    return 0;
}

void disc_close(disc_t *d)
{
    int i, j;
    for (i = 0; i < d->ntracks; i++) {
        FILE *f = d->track[i].fh;
        if (!f)
            continue;
        for (j = i; j < d->ntracks; j++)
            if (d->track[j].fh == f)
                d->track[j].fh = NULL;
        fclose(f);
    }
    d->ntracks = 0;
}

uint32_t disc_crc32(const void *data, size_t len)
{
    const uint8_t *p = (const uint8_t *)data;
    uint32_t c = 0xFFFFFFFFu;
    size_t i;
    int k;
    for (i = 0; i < len; i++) {
        c ^= p[i];
        for (k = 0; k < 8; k++)
            c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}
