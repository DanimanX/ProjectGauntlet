/* FireHearth recomp: CD block, high level.
 *
 * Implements the CD block command interface (CR1-CR4, HIRQ, data transfer port) the way the
 * SBL CDC/GFS libraries use it, but sectors come straight from the disc image: no CD-block
 * firmware, no drive timing beyond the sector rate. 200 sector buffers, 24 partitions, 24
 * filters, ISO9660 file system commands (0x70-0x75), TOC, sessions, authentication. */
#include "saturn.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

enum { HIRQ_CMOK = 0x0001, HIRQ_DRDY = 0x0002, HIRQ_CSCT = 0x0004, HIRQ_BFUL = 0x0008, HIRQ_PEND = 0x0010,
       HIRQ_DCHG = 0x0020, HIRQ_ESEL = 0x0040, HIRQ_EHST = 0x0080, HIRQ_ECPY = 0x0100, HIRQ_EFLS = 0x0200,
       HIRQ_SCDQ = 0x0400 };
enum { ST_BUSY = 0x00, ST_PAUSE = 0x01, ST_STANDBY = 0x02, ST_PLAY = 0x03, ST_SEEK = 0x04, ST_OPEN = 0x06,
       ST_NODISC = 0x07, ST_ERROR = 0x09, ST_REJECT = 0xFF };
enum { XF_NONE = 0, XF_SECTORS, XF_BUFFER };

#define FLAG_PERI 0x20
#define LEAD 150

#define result_unread (s->cdb.result_unread)

/* ---------------------------------------------------------------- helpers */

static uint32_t disc_end_fad(saturn_t *s)
{
    const disc_t *d = s->disc;
    const disc_track_t *t = &d->track[d->ntracks - 1];
    return t->start_lba + t->sectors + LEAD;
}

static int track_of_fad(saturn_t *s, uint32_t fad)
{
    for (int i = 0; i < s->disc->ntracks; i++) {
        const disc_track_t *t = &s->disc->track[i];
        if (fad >= t->start_lba + LEAD && fad < t->start_lba + t->sectors + LEAD) return i + 1;
    }
    return 0xFF;
}

static void report(saturn_t *s, uint8_t status)
{
    cdb_t *c = &s->cdb;
    int tr = track_of_fad(s, c->fad);
    uint8_t ctrl = (tr != 0xFF && tr <= s->disc->ntracks && s->disc->track[tr - 1].audio) ? 0x01 : 0x41;
    c->rr[0] = (uint16_t)(status << 8 | (c->play_repeat & 0xF));
    c->rr[1] = (uint16_t)(ctrl << 8 | (tr & 0xFF));
    c->rr[2] = (uint16_t)(0x01 << 8 | ((c->fad >> 16) & 0xFF));
    c->rr[3] = (uint16_t)(c->fad & 0xFFFF);
}

static uint8_t cur_status(saturn_t *s) { return s->cdb.status; }

static void part_clear(saturn_t *s, int p)
{
    cdb_t *c = &s->cdb;
    for (int i = 0; i < c->part[p].count; i++) {
        int idx = c->part[p].sec[i];
        if (idx >= 0 && c->pool_used[idx]) { c->pool_used[idx] = 0; c->free_count++; }
    }
    c->part[p].count = 0;
}

static void part_delete(saturn_t *s, int p, int off, int n)
{
    cdb_t *c = &s->cdb;
    cdb_part_t *pt = &c->part[p];
    if (off < 0) off = 0;
    if (off >= pt->count) return;
    if (n < 0 || off + n > pt->count) n = pt->count - off;
    for (int i = off; i < off + n; i++) {
        int idx = pt->sec[i];
        if (idx >= 0 && c->pool_used[idx]) { c->pool_used[idx] = 0; c->free_count++; }
    }
    memmove(&pt->sec[off], &pt->sec[off + n], (size_t)(pt->count - off - n) * sizeof pt->sec[0]);
    pt->count -= n;
}

static void reset_filters(saturn_t *s)
{
    cdb_t *c = &s->cdb;
    for (int i = 0; i < CDB_FILTERS; i++) {
        cdb_filter_t *f = &c->filter[i];
        memset(f, 0, sizeof *f);
        f->true_conn = (uint8_t)i;
        f->false_conn = 0xFF;
    }
}

void cdb_reset(saturn_t *s)
{
    cdb_t *c = &s->cdb;
    memset(c, 0, sizeof *c);
    for (int i = 0; i < CDB_PARTS; i++) c->part[i].count = 0;
    c->free_count = CDB_BUFFERS;
    reset_filters(s);
    c->cd_conn = 0xFF;
    c->last_dest = 0xFF;
    c->status = ST_PAUSE;
    c->fad = LEAD;
    c->sector_len_get = c->sector_len_put = 2048;
    c->auth = 4;
    c->speed = 2;
    c->hirq = HIRQ_CMOK | HIRQ_ESEL | HIRQ_EHST | HIRQ_ECPY | HIRQ_EFLS;   /* the BIOS already acknowledged DCHG */
    c->dir_lba = s->disc->root_lba;
    c->dir_size = s->disc->root_size;
    report(s, c->status | FLAG_PERI);
}

/* ----------------------------------------------------------- file system */

static void load_dir(saturn_t *s, uint32_t lba, uint32_t size)
{
    cdb_t *c = &s->cdb;
    uint8_t sec[2048];
    c->fs_count = 0;
    c->dir_lba = lba;
    c->dir_size = size;
    for (uint32_t off = 0; off < size && c->fs_count < 256; off += 2048) {
        if (disc_read(s->disc, lba + off / 2048, sec)) break;
        for (uint32_t i = 0; i < 2048 && c->fs_count < 256;) {
            uint8_t len = sec[i];
            if (!len) break;
            uint32_t elba = sec[i + 2] | sec[i + 3] << 8 | sec[i + 4] << 16 | (uint32_t)sec[i + 5] << 24;
            uint32_t esz = sec[i + 10] | sec[i + 11] << 8 | sec[i + 12] << 16 | (uint32_t)sec[i + 13] << 24;
            c->fs_entry[c->fs_count].lba = elba;
            c->fs_entry[c->fs_count].size = esz;
            c->fs_entry[c->fs_count].flags = sec[i + 25];
            {
                uint8_t nlen = sec[i + 32];
                char *dst = c->fs_entry[c->fs_count].name;
                size_t k = 0;
                for (uint8_t j = 0; j < nlen && k + 1 < 32; j++) {
                    char ch = (char)sec[i + 33 + j];
                    if (ch == ';') break;
                    dst[k++] = ch;
                }
                dst[k] = '\0';
            }
            /* file number: from the CD-XA system use area when present (mode 2 files), else 0 */
            {
                uint8_t fn = 0;
                uint32_t su = i + 33 + sec[i + 32] + ((sec[i + 32] & 1) ? 0 : 1);
                if (su + 8 <= (uint32_t)i + len && su + 8 <= 2048 && sec[su + 6] == 'X' && sec[su + 7] == 'A') fn = sec[su + 8];
                c->fs_entry[c->fs_count].fn = fn;
            }
            c->fs_count++;
            i += len;
        }
    }
    c->fs_first = c->fs_count > 2 ? 2 : 0;           /* the scope starts after "." and ".." */
    c->fs_valid = 1;
}

static int is_audio_asset_name(const char *name)
{
    const char *dot = strrchr(name, '.');
    if (!dot) return 0;
    char ext[8];
    size_t i = 0;
    for (const char *p = dot; *p && i + 1 < sizeof ext; p++) ext[i++] = (char)toupper((unsigned char)*p);
    ext[i] = '\0';
    return strcmp(ext, ".ADP") == 0 || strcmp(ext, ".CPK") == 0 || strcmp(ext, ".SND") == 0;
}

static void begin_file_play(saturn_t *s, const char *name, uint32_t start_fad)
{
    cdb_t *c = &s->cdb;
    c->overlay_lba = 0;
    c->overlay_sectors = 0;
    if (!name || !*name) {
        c->playing_file[0] = '\0';
        c->playing_start_fad = start_fad;
        return;
    }
    if (c->dir_path[0]) snprintf(c->playing_file, sizeof c->playing_file, "%.31s/%.31s", c->dir_path, name);
    else snprintf(c->playing_file, sizeof c->playing_file, "%.63s", name);
    c->playing_start_fad = start_fad;
    if (s->audio_disc && is_audio_asset_name(c->playing_file)) {
        uint32_t olba = 0, osz = 0;
        if (disc_find(s->audio_disc, c->playing_file, &olba, &osz) == 0) {
            c->overlay_lba = olba;
            c->overlay_sectors = (osz + 2047u) / 2048u;
        }
    }
}

static void match_play_file_by_fad(saturn_t *s, uint32_t fad)
{
    cdb_t *c = &s->cdb;
    if (!c->fs_valid || fad < LEAD) return;
    uint32_t lba = fad - LEAD;
    for (int i = 0; i < c->fs_count; i++) {
        if (c->fs_entry[i].flags & 2) continue;
        uint32_t secs = (c->fs_entry[i].size + 2047u) / 2048u;
        if (lba >= c->fs_entry[i].lba && lba < c->fs_entry[i].lba + secs) {
            begin_file_play(s, c->fs_entry[i].name, c->fs_entry[i].lba + LEAD);
            return;
        }
    }
}

/* ------------------------------------------------------------- playback */

static void deliver_sector(saturn_t *s, uint32_t fad)
{
    cdb_t *c = &s->cdb;
    int f = c->cd_conn;
    if (f == 0xFF || f >= CDB_FILTERS) return;
    int idx = -1;
    for (int i = 0; i < CDB_BUFFERS; i++) if (!c->pool_used[i]) { idx = i; break; }
    if (idx < 0) return;
    cdb_sector_t *sec = &c->pool[idx];
    memset(sec, 0, sizeof *sec);
    disc_t *src_disc = s->disc;
    uint32_t read_lba = fad - LEAD;
    if (s->audio_disc && s->audio_overlay_on && c->overlay_lba > 0 && fad >= c->playing_start_fad) {
        uint32_t off = fad - c->playing_start_fad;
        if (off < c->overlay_sectors) {
            src_disc = s->audio_disc;
            read_lba = c->overlay_lba + off;
        }
    }
    if (disc_read_raw(src_disc, read_lba, sec->data)) {
        /* 2048-byte image: synthesise sync + header around the user data */
        static const uint8_t sync[12] = {0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0};
        memcpy(sec->data, sync, 12);
        uint32_t m = fad / 4500, sct = (fad / 75) % 60, fr = fad % 75;
        sec->data[12] = (uint8_t)((m / 10) << 4 | m % 10);
        sec->data[13] = (uint8_t)((sct / 10) << 4 | sct % 10);
        sec->data[14] = (uint8_t)((fr / 10) << 4 | fr % 10);
        sec->data[15] = 1;
        if (disc_read(src_disc, read_lba, sec->data + 16)) return;
    }
    sec->fad = fad;
    sec->size = 2048;
    if (sec->data[15] == 2) {           /* mode 2: subheader */
        sec->fn = sec->data[16]; sec->cn = sec->data[17]; sec->sm = sec->data[18]; sec->ci = sec->data[19];
    }
    for (int hop = 0; hop < CDB_FILTERS && f != 0xFF; hop++) {
        cdb_filter_t *fl = &c->filter[f];
        int ok = 1;
        if ((fl->mode & 0x40) && !(fad >= fl->fad && fad < fl->fad + fl->range)) ok = 0;
        if (ok && (fl->mode & 0x0F)) {
            int sub = 1;
            if ((fl->mode & 1) && sec->fn != fl->fn) sub = 0;
            if ((fl->mode & 2) && sec->cn != fl->cn) sub = 0;
            if ((fl->mode & 4) && (sec->sm & fl->smmask) != fl->smval) sub = 0;
            if ((fl->mode & 8) && (sec->ci & fl->cimask) != fl->cival) sub = 0;
            if (fl->mode & 0x10) sub = !sub;
            ok = sub;
        }
        if (ok) {
            int p = fl->true_conn;
            if (p == 0xFF || p >= CDB_PARTS) return;
            c->pool_used[idx] = 1;
            c->free_count--;
            c->part[p].sec[c->part[p].count++] = (int16_t)idx;
            c->last_dest = (uint8_t)p;
            c->hirq |= HIRQ_CSCT;
            return;
        }
        f = fl->false_conn;
    }
}

static void play_stop(saturn_t *s, int ended)
{
    cdb_t *c = &s->cdb;
    c->play_type = 0;
    c->status = ST_PAUSE;
    if (ended) c->hirq |= HIRQ_PEND | HIRQ_EFLS;
}

void cdb_line(saturn_t *s)
{
    cdb_t *c = &s->cdb;
    if (c->play_type) {
        /* 75 sectors/s per speed unit; 15734 lines/s */
        c->next_sector_cycles += 75 * c->speed;
        int budget = 0;
        while (c->next_sector_cycles >= 15734) { c->next_sector_cycles -= 15734; budget++; }
        if (c->fast) budget += 8;
        for (; budget > 0 && c->play_type; budget--) {
            if (c->fad >= c->play_end) {
                if (c->play_repeat < c->play_max_repeat || c->play_max_repeat == 0xF) {
                    c->play_repeat++;
                    c->fad = c->play_start;
                    continue;
                }
                play_stop(s, 1);
                break;
            }
            int tr = track_of_fad(s, c->fad);
            if (tr != 0xFF && !s->disc->track[tr - 1].audio) {
                if (c->free_count <= 0) {          /* buffer full: wait */
                    c->hirq |= HIRQ_BFUL;
                    break;
                }
                deliver_sector(s, c->fad);
            } else {
                /* CD-DA plays at 1x whatever the data speed: keep a tight 2-sector (~26 ms)
                 * buffer ahead of SCSP so c->fad stays accurate and track switches don't bleed. */
                if (((c->cdda_wr - c->cdda_rd) & 0xFFFFFFFFu) >= 588u * 2u) break;
                int16_t rep[588 * 2];
                uint32_t tr_start = (tr != 0xFF && tr <= s->disc->ntracks) ? (s->disc->track[tr - 1].start_lba + LEAD) : LEAD;
                uint32_t sec_off = c->fad >= tr_start ? c->fad - tr_start : 0;
                if (s->cdda_read && tr != 0xFF && s->cdda_read(s->cdda_ctx, tr, sec_off, rep)) {
                    for (int i = 0; i < 588; i++, c->cdda_wr++) {
                        c->cdda_ring[(c->cdda_wr & 8191) * 2] = rep[i * 2];
                        c->cdda_ring[(c->cdda_wr & 8191) * 2 + 1] = rep[i * 2 + 1];
                    }
                } else {
                    uint8_t raw[2352];
                    int ok_raw = -1;
                    if (s->audio_disc && s->audio_overlay_on && tr != 0xFF && tr <= s->audio_disc->ntracks &&
                        s->audio_disc->track[tr - 1].audio) {
                        uint32_t alt_lba = s->audio_disc->track[tr - 1].start_lba + sec_off;
                        ok_raw = disc_read_raw(s->audio_disc, alt_lba, raw);
                    }
                    if (ok_raw != 0) ok_raw = disc_read_raw(s->disc, c->fad - LEAD, raw);
                    if (ok_raw == 0) {
                        for (int i = 0; i < 588; i++, c->cdda_wr++) {
                            c->cdda_ring[(c->cdda_wr & 8191) * 2] = (int16_t)(raw[i * 4] | raw[i * 4 + 1] << 8);
                            c->cdda_ring[(c->cdda_wr & 8191) * 2 + 1] = (int16_t)(raw[i * 4 + 2] | raw[i * 4 + 3] << 8);
                        }
                    }
                }
                c->cdda_fad = c->fad;
            }
            c->fad++;
            c->hirq |= HIRQ_SCDQ;
        }
    }
    if (++c->periodic_lines >= 210) {             /* periodic status, about every 1/75 s */
        c->periodic_lines = 0;
        c->hirq |= HIRQ_SCDQ;                     /* subcode Q refreshes even when paused */
        if (!result_unread && !c->cmd_pending) report(s, cur_status(s) | FLAG_PERI);
    }
}

static uint32_t parse_pos(uint32_t v, int *is_fad)
{
    *is_fad = (v & 0x800000u) != 0;
    return v & 0x7FFFFFu;
}

static uint32_t track_start_fad(saturn_t *s, int track)
{
    if (track < 1) track = 1;
    if (track > s->disc->ntracks) track = s->disc->ntracks;
    return s->disc->track[track - 1].start_lba + LEAD;
}

static uint32_t track_end_fad(saturn_t *s, int track)
{
    if (track < 1 || track > s->disc->ntracks) return disc_end_fad(s);
    const disc_track_t *t = &s->disc->track[track - 1];
    return t->start_lba + t->sectors + LEAD;
}

/* -------------------------------------------------------- data transfer */

static int sector_bytes(int len, int *off)
{
    switch (len) {
    case 2336: *off = 16; return 2336;
    case 2340: *off = 12; return 2340;
    case 2352: *off = 0; return 2352;
    default: *off = 16; return 2048;
    }
}

static uint32_t xfer_next_byte(saturn_t *s, int *ok)
{
    cdb_t *c = &s->cdb;
    *ok = 0;
    if (c->xfer_type == XF_BUFFER) {
        if (c->xfer_pos >= c->xfer_len) return 0;
        *ok = 1;
        return c->xfer_buf[c->xfer_pos++];
    }
    if (c->xfer_type == XF_SECTORS) {
        cdb_part_t *pt = &c->part[c->xfer_part];
        int off, n = sector_bytes(c->sector_len_get, &off);
        while (c->xfer_sec_left > 0) {
            if (c->xfer_cur_sec >= pt->count) { c->xfer_sec_left = 0; break; }
            if (c->xfer_pos < (uint32_t)n) {
                cdb_sector_t *sec = &c->pool[pt->sec[c->xfer_cur_sec]];
                *ok = 1;
                return sec->data[off + c->xfer_pos++];
            }
            /* sector finished */
            c->xfer_pos = 0;
            c->xfer_sec_left--;
            if (c->xfer_delete) part_delete(s, c->xfer_part, c->xfer_cur_sec, 1);
            else c->xfer_cur_sec++;
        }
    }
    return 0;
}

static uint32_t xfer_read(saturn_t *s, int bytes)
{
    uint32_t v = 0;
    int ok;
    for (int i = 0; i < bytes; i++) v = v << 8 | (xfer_next_byte(s, &ok) & 0xFF);
    s->cdb.xfer_total_words += (uint32_t)bytes / 2;
    return v;
}

static void xfer_end(saturn_t *s)
{
    cdb_t *c = &s->cdb;
    if (c->xfer_type == XF_SECTORS && c->xfer_delete) {
        /* sectors partly read are deleted too, as "get then delete" promised */
        if (c->xfer_pos > 0 && c->xfer_sec_left > 0) part_delete(s, c->xfer_part, c->xfer_cur_sec, 1);
        c->hirq |= HIRQ_EHST;
    } else if (c->xfer_type == XF_SECTORS) {
        c->hirq |= HIRQ_EHST;
    }
    c->xfer_type = XF_NONE;
    c->xfer_pos = c->xfer_len = 0;
}

static void xfer_words(saturn_t *s, const uint8_t *buf, uint32_t bytes)
{
    cdb_t *c = &s->cdb;
    if (bytes > sizeof c->xfer_buf) bytes = sizeof c->xfer_buf;
    memcpy(c->xfer_buf, buf, bytes);
    c->xfer_type = XF_BUFFER;
    c->xfer_pos = 0;
    c->xfer_len = bytes;
    c->xfer_total_words = 0;
    c->hirq |= HIRQ_DRDY;
}

static void put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }

/* ------------------------------------------------------------- commands */

static void execute(saturn_t *s)
{
    cdb_t *c = &s->cdb;
    const uint16_t *cr = c->cr;
    const uint8_t cmd = (uint8_t)(cr[0] >> 8);
    const uint32_t p24 = (uint32_t)(cr[0] & 0xFF) << 16 | cr[1];      /* CR1 low + CR2 */
    const uint32_t q24 = (uint32_t)(cr[2] & 0xFF) << 16 | cr[3];      /* CR3 low + CR4 */
    const int fsel = cr[2] >> 8;                                        /* CR3 high */
    uint16_t set_hirq = HIRQ_CMOK;

    if (s->verbose > 1) fprintf(stderr, "CDB cmd %02x %04x %04x %04x %04x f=%lld fad=%u st=%02x parts0=%d free=%d\n", cmd, cr[0], cr[1], cr[2], cr[3], (long long)s->frame_count, c->fad, c->status, c->part[0].count, c->free_count);

    switch (cmd) {
    case 0x00: report(s, cur_status(s)); break;
    case 0x01:
        c->rr[0] = (uint16_t)(cur_status(s) << 8);
        c->rr[1] = 0x0002;
        c->rr[2] = 0x0000;
        c->rr[3] = 0x0600;
        break;
    case 0x02: {                                                        /* TOC */
        uint8_t toc[102 * 4];
        memset(toc, 0xFF, sizeof toc);
        for (int i = 0; i < s->disc->ntracks; i++) {
            const disc_track_t *t = &s->disc->track[i];
            put32(toc + 4 * i, (uint32_t)(t->audio ? 0x01 : 0x41) << 24 | (t->start_lba + LEAD));
        }
        put32(toc + 4 * 99, (uint32_t)(s->disc->track[0].audio ? 0x01 : 0x41) << 24 | 1u << 16);
        put32(toc + 4 * 100, (uint32_t)(s->disc->track[s->disc->ntracks - 1].audio ? 0x01 : 0x41) << 24 |
                             (uint32_t)s->disc->ntracks << 16);
        put32(toc + 4 * 101, 0x41u << 24 | disc_end_fad(s));
        xfer_words(s, toc, sizeof toc);
        c->rr[0] = (uint16_t)(cur_status(s) << 8);
        c->rr[1] = 0xCC;
        c->rr[2] = c->rr[3] = 0;
        set_hirq |= HIRQ_DRDY;
        break;
    }
    case 0x03: {                                                        /* session info */
        uint32_t end = disc_end_fad(s);
        c->rr[0] = (uint16_t)(cur_status(s) << 8);
        c->rr[1] = 0;
        if ((cr[0] & 0xFF) == 0) { c->rr[2] = (uint16_t)(0x0100 | ((end >> 16) & 0xFF)); c->rr[3] = (uint16_t)end; }
        else { c->rr[2] = 0x0100; c->rr[3] = 0; }
        break;
    }
    case 0x04:                                                          /* initialise */
        if (cr[0] & 1) {
            for (int p = 0; p < CDB_PARTS; p++) part_clear(s, p);
            reset_filters(s);
            c->cd_conn = 0xFF;
        }
        c->play_type = 0;
        c->cdda_rd = c->cdda_wr = 0;
        c->speed = (cr[0] & 0x10) ? 1 : 2;
        c->status = ST_PAUSE;
        report(s, cur_status(s));
        set_hirq |= HIRQ_ESEL;
        break;
    case 0x05: c->play_type = 0; c->cdda_rd = c->cdda_wr = 0; c->status = ST_OPEN; report(s, cur_status(s)); break;
    case 0x06: {                                                        /* end data transfer */
        uint32_t words = c->xfer_type != XF_NONE ? c->xfer_total_words : 0xFFFFFF;
        xfer_end(s);
        c->rr[0] = (uint16_t)(cur_status(s) << 8 | ((words >> 16) & 0xFF));
        c->rr[1] = (uint16_t)words;
        c->rr[2] = c->rr[3] = 0;
        break;
    }
    case 0x10: {                                                        /* play */
        int sfad, efad;
        uint32_t st = parse_pos(p24, &sfad), en = parse_pos(q24, &efad);
        int mode = cr[2] >> 8;
        if (p24 != 0xFFFFFF) {
            if (sfad) c->play_start = st;
            else c->play_start = track_start_fad(s, (int)(st >> 8) ? (int)(st >> 8) : 1);
            if (!(mode & 0x80)) {
                c->fad = c->play_start;
                c->cdda_rd = c->cdda_wr = 0;
            }
        }
        if (q24 != 0xFFFFFF) {
            if (efad) c->play_end = c->play_start + en;
            else if ((en >> 8) == 0) c->play_end = disc_end_fad(s);
            else c->play_end = track_end_fad(s, (int)(en >> 8));
        }
        if ((mode & 0x7F) != 0x7F) { c->play_max_repeat = mode & 0xF; c->play_repeat = 0; }
        match_play_file_by_fad(s, c->fad);
        c->play_type = 1;
        c->status = ST_PLAY;
        report(s, ST_PLAY);
        break;
    }
    case 0x11: {                                                        /* seek */
        int isfad;
        uint32_t pos = parse_pos(p24, &isfad);
        if (p24 == 0xFFFFFF) { c->play_type = 0; c->status = ST_PAUSE; }
        else if (p24 == 0) { c->play_type = 0; c->status = ST_STANDBY; }
        else {
            c->fad = isfad ? pos : track_start_fad(s, (int)(pos >> 8));
            c->play_type = 0;
            c->status = ST_PAUSE;
        }
        c->cdda_rd = c->cdda_wr = 0;
        report(s, cur_status(s));
        break;
    }
    case 0x20: {                                                        /* subcode */
        uint8_t q[24];
        memset(q, 0, sizeof q);
        xfer_words(s, q, (cr[0] & 0xFF) ? 24 : 10);
        c->rr[0] = (uint16_t)(cur_status(s) << 8);
        c->rr[1] = (cr[0] & 0xFF) ? 12 : 5;
        c->rr[2] = c->rr[3] = 0;
        set_hirq |= HIRQ_DRDY;
        break;
    }
    case 0x30: c->cd_conn = (uint8_t)fsel; report(s, cur_status(s)); set_hirq |= HIRQ_ESEL; break;
    case 0x31: c->rr[0] = (uint16_t)(cur_status(s) << 8); c->rr[1] = 0; c->rr[2] = (uint16_t)(c->cd_conn << 8); c->rr[3] = 0; break;
    case 0x32: c->rr[0] = (uint16_t)(cur_status(s) << 8); c->rr[1] = 0; c->rr[2] = (uint16_t)(c->last_dest << 8); c->rr[3] = 0; break;
    case 0x40:
        if (fsel < CDB_FILTERS) { c->filter[fsel].fad = p24; c->filter[fsel].range = q24; }
        report(s, cur_status(s)); set_hirq |= HIRQ_ESEL; break;
    case 0x41:
        if (fsel < CDB_FILTERS) {
            cdb_filter_t *f = &c->filter[fsel];
            c->rr[0] = (uint16_t)(cur_status(s) << 8 | ((f->fad >> 16) & 0xFF));
            c->rr[1] = (uint16_t)f->fad;
            c->rr[2] = (uint16_t)(fsel << 8 | ((f->range >> 16) & 0xFF));
            c->rr[3] = (uint16_t)f->range;
        }
        break;
    case 0x42:
        if (fsel < CDB_FILTERS) {
            cdb_filter_t *f = &c->filter[fsel];
            f->cn = (uint8_t)cr[0]; f->smmask = (uint8_t)(cr[1] >> 8); f->cimask = (uint8_t)cr[1];
            f->fn = (uint8_t)cr[2]; f->smval = (uint8_t)(cr[3] >> 8); f->cival = (uint8_t)cr[3];
        }
        report(s, cur_status(s)); set_hirq |= HIRQ_ESEL; break;
    case 0x43:
        if (fsel < CDB_FILTERS) {
            cdb_filter_t *f = &c->filter[fsel];
            c->rr[0] = (uint16_t)(cur_status(s) << 8 | f->cn);
            c->rr[1] = (uint16_t)(f->smmask << 8 | f->cimask);
            c->rr[2] = (uint16_t)(fsel << 8 | f->fn);
            c->rr[3] = (uint16_t)(f->smval << 8 | f->cival);
        }
        break;
    case 0x44:
        if (fsel < CDB_FILTERS) {
            uint8_t m = (uint8_t)cr[0];
            if (m & 0x80) {                                             /* reset conditions */
                cdb_filter_t *f = &c->filter[fsel];
                uint8_t t = f->true_conn, fl = f->false_conn;
                memset(f, 0, sizeof *f);
                f->true_conn = t; f->false_conn = fl;
            } else c->filter[fsel].mode = m;
        }
        report(s, cur_status(s)); set_hirq |= HIRQ_ESEL; break;
    case 0x45:
        c->rr[0] = (uint16_t)(cur_status(s) << 8 | (fsel < CDB_FILTERS ? c->filter[fsel].mode : 0));
        c->rr[1] = 0; c->rr[2] = (uint16_t)(fsel << 8); c->rr[3] = 0;
        break;
    case 0x46:
        if (fsel < CDB_FILTERS) {
            if (cr[0] & 1) c->filter[fsel].true_conn = (uint8_t)(cr[1] >> 8);
            if (cr[0] & 2) c->filter[fsel].false_conn = (uint8_t)cr[1];
        }
        report(s, cur_status(s)); set_hirq |= HIRQ_ESEL; break;
    case 0x47:
        c->rr[0] = (uint16_t)(cur_status(s) << 8);
        c->rr[1] = fsel < CDB_FILTERS ? (uint16_t)(c->filter[fsel].true_conn << 8 | c->filter[fsel].false_conn) : 0;
        c->rr[2] = (uint16_t)(fsel << 8); c->rr[3] = 0;
        break;
    case 0x48: {                                                        /* reset selector */
        uint8_t fl = (uint8_t)cr[0];
        if (fl == 0) { if (fsel < CDB_PARTS) part_clear(s, fsel); }
        else {
            if (fl & 0x04) for (int p = 0; p < CDB_PARTS; p++) part_clear(s, p);
            if (fl & 0x08) for (int i = 0; i < CDB_FILTERS; i++) {
                uint8_t t = c->filter[i].true_conn, f2 = c->filter[i].false_conn;
                memset(&c->filter[i], 0, sizeof c->filter[i]);
                c->filter[i].true_conn = t; c->filter[i].false_conn = f2;
            }
            if (fl & 0x10) c->cd_conn = 0xFF;
            if (fl & 0x20) for (int i = 0; i < CDB_FILTERS; i++) c->filter[i].true_conn = (uint8_t)i;
            if (fl & 0x40) for (int i = 0; i < CDB_FILTERS; i++) c->filter[i].false_conn = 0xFF;
        }
        report(s, cur_status(s)); set_hirq |= HIRQ_ESEL;
        break;
    }
    case 0x50:
        c->rr[0] = (uint16_t)(cur_status(s) << 8);
        c->rr[1] = (uint16_t)c->free_count;
        c->rr[2] = CDB_PARTS << 8;
        c->rr[3] = CDB_BUFFERS;
        break;
    case 0x51:
        c->rr[0] = (uint16_t)(cur_status(s) << 8);
        c->rr[1] = 0; c->rr[2] = 0;
        c->rr[3] = fsel < CDB_PARTS ? (uint16_t)c->part[fsel].count : 0;
        break;
    case 0x52: {                                                        /* calculate actual size */
        int p = fsel, off = cr[1], n = cr[3];
        uint32_t words = 0;
        if (p < CDB_PARTS) {
            cdb_part_t *pt = &c->part[p];
            if (off == 0xFFFF) off = pt->count - 1;
            if (n == 0xFFFF) n = pt->count - off;
            for (int i = off; i < off + n && i < pt->count; i++) words += (uint32_t)c->pool[pt->sec[i]].size / 2;
        }
        c->actual_size = words;
        report(s, cur_status(s)); set_hirq |= HIRQ_ESEL;
        break;
    }
    case 0x53:
        c->rr[0] = (uint16_t)(cur_status(s) << 8 | ((c->actual_size >> 16) & 0xFF));
        c->rr[1] = (uint16_t)c->actual_size;
        c->rr[2] = c->rr[3] = 0;
        break;
    case 0x54: {                                                        /* sector info */
        int p = fsel, off = cr[1] & 0xFF;
        if (p < CDB_PARTS && off < c->part[p].count) {
            cdb_sector_t *sec = &c->pool[c->part[p].sec[off]];
            c->rr[0] = (uint16_t)(cur_status(s) << 8 | ((sec->fad >> 16) & 0xFF));
            c->rr[1] = (uint16_t)sec->fad;
            c->rr[2] = (uint16_t)(sec->fn << 8 | sec->cn);
            c->rr[3] = (uint16_t)(sec->sm << 8 | sec->ci);
        } else {
            c->rr[0] = (uint16_t)(ST_REJECT << 8); c->rr[1] = c->rr[2] = c->rr[3] = 0;
        }
        break;
    }
    case 0x60: {
        static const int lens[4] = {2048, 2336, 2340, 2352};
        if ((cr[0] & 0xFF) < 4) c->sector_len_get = lens[cr[0] & 0xFF];
        if ((cr[1] >> 8) < 4) c->sector_len_put = lens[cr[1] >> 8];
        report(s, cur_status(s)); set_hirq |= HIRQ_ESEL;
        break;
    }
    case 0x61: case 0x63: {                                             /* get (then delete) sector data */
        int p = fsel, off = cr[1], n = cr[3];
        if (p >= CDB_PARTS) { c->rr[0] = (uint16_t)(ST_REJECT << 8); break; }
        cdb_part_t *pt = &c->part[p];
        if (off == 0xFFFF) off = pt->count - 1;
        if (n == 0xFFFF) n = pt->count - off;
        c->xfer_type = XF_SECTORS;
        c->xfer_part = p;
        c->xfer_cur_sec = off;
        c->xfer_sec_left = n;
        c->xfer_pos = 0;
        c->xfer_delete = cmd == 0x63;
        c->xfer_total_words = 0;
        report(s, cur_status(s));
        set_hirq |= HIRQ_DRDY;
        break;
    }
    case 0x62: {                                                        /* delete sector data */
        int p = fsel, off = cr[1], n = cr[3];
        if (p < CDB_PARTS) {
            if (off == 0xFFFF) off = c->part[p].count - 1;
            part_delete(s, p, off, n == 0xFFFF ? -1 : n);
        }
        report(s, cur_status(s)); set_hirq |= HIRQ_EHST;
        break;
    }
    case 0x65: case 0x66: {                                             /* copy / move sectors */
        int dst = cr[0] & 0xFF, src = fsel, off = cr[1], n = cr[3];
        if (src < CDB_PARTS && dst < CDB_PARTS) {
            cdb_part_t *ps = &c->part[src];
            if (off == 0xFFFF) off = ps->count - 1;
            if (n == 0xFFFF) n = ps->count - off;
            for (int i = 0; i < n && off + i < ps->count; i++) {
                int from = ps->sec[off + i];
                if (cmd == 0x66) { c->part[dst].sec[c->part[dst].count++] = (int16_t)from; continue; }
                for (int j = 0; j < CDB_BUFFERS; j++) if (!c->pool_used[j]) {
                    c->pool[j] = c->pool[from];
                    c->pool_used[j] = 1; c->free_count--;
                    c->part[dst].sec[c->part[dst].count++] = (int16_t)j;
                    break;
                }
            }
            if (cmd == 0x66) {                                          /* moved: drop from source without freeing */
                int cnt = n < ps->count - off ? n : ps->count - off;
                memmove(&ps->sec[off], &ps->sec[off + cnt], (size_t)(ps->count - off - cnt) * sizeof ps->sec[0]);
                ps->count -= cnt;
            }
        }
        report(s, cur_status(s)); set_hirq |= HIRQ_ECPY;
        break;
    }
    case 0x67: c->rr[0] = (uint16_t)(cur_status(s) << 8); c->rr[1] = c->rr[2] = c->rr[3] = 0; break;
    case 0x70: {                                                        /* change directory */
        if (q24 == 0xFFFFFF) {
            c->dir_path[0] = '\0';
            load_dir(s, s->disc->root_lba, s->disc->root_size);
        } else if ((int)q24 < c->fs_count && (c->fs_entry[q24].flags & 2)) {
            if (q24 == 0 || (c->fs_entry[q24].lba == s->disc->root_lba)) {
                c->dir_path[0] = '\0';
            } else if (q24 == 1) {
                char *sl = strrchr(c->dir_path, '/');
                if (sl) *sl = '\0'; else c->dir_path[0] = '\0';
            } else if (c->fs_entry[q24].name[0]) {
                if (c->dir_path[0]) {
                    char tmp[64];
                    snprintf(tmp, sizeof tmp, "%s/%s", c->dir_path, c->fs_entry[q24].name);
                    snprintf(c->dir_path, sizeof c->dir_path, "%s", tmp);
                } else {
                    snprintf(c->dir_path, sizeof c->dir_path, "%s", c->fs_entry[q24].name);
                }
            }
            load_dir(s, c->fs_entry[q24].lba, c->fs_entry[q24].size);
        }
        report(s, cur_status(s)); set_hirq |= HIRQ_EFLS;
        break;
    }
    case 0x71: {                                                        /* read directory */
        if (!c->fs_valid) load_dir(s, s->disc->root_lba, s->disc->root_size);
        c->fs_first = (int)q24 < c->fs_count ? (int)q24 : 0;
        report(s, cur_status(s)); set_hirq |= HIRQ_EFLS;
        break;
    }
    case 0x72: {                                                        /* file system scope */
        if (!c->fs_valid) load_dir(s, s->disc->root_lba, s->disc->root_size);
        int n = c->fs_count - c->fs_first;
        if (n > 254) n = 254;
        c->rr[0] = (uint16_t)(cur_status(s) << 8);
        c->rr[1] = (uint16_t)n;
        c->rr[2] = (uint16_t)((c->fs_first + n >= c->fs_count ? 1 : 0) << 8 | ((c->fs_first >> 16) & 0xFF));
        c->rr[3] = (uint16_t)c->fs_first;
        break;
    }
    case 0x73: {                                                        /* file info */
        uint8_t buf[254 * 12];
        int first = (int)q24, n = 1;
        if (!c->fs_valid) load_dir(s, s->disc->root_lba, s->disc->root_size);
        if (q24 == 0xFFFFFF) { first = c->fs_first; n = c->fs_count - first; if (n > 254) n = 254; }
        for (int i = 0; i < n; i++) {
            int id = first + i;
            uint8_t *e = buf + 12 * i;
            if (id >= c->fs_count) { memset(e, 0, 12); continue; }
            put32(e, c->fs_entry[id].lba + LEAD);
            put32(e + 4, c->fs_entry[id].size);
            e[8] = 0; e[9] = 0;
            e[10] = (uint8_t)id;                    /* the file's ID in the directory (the BIOS checks it) */
            e[11] = c->fs_entry[id].flags;
        }
        xfer_words(s, buf, (uint32_t)n * 12);
        c->rr[0] = (uint16_t)(cur_status(s) << 8);
        c->rr[1] = (uint16_t)(n * 6);
        c->rr[2] = c->rr[3] = 0;
        set_hirq |= HIRQ_DRDY;
        break;
    }
    case 0x74: {                                                        /* read file */
        int id = (int)q24;
        if (!c->fs_valid) load_dir(s, s->disc->root_lba, s->disc->root_size);
        if (id < c->fs_count) {
            uint32_t start = c->fs_entry[id].lba + LEAD + p24;
            uint32_t secs = (c->fs_entry[id].size + 2047) / 2048;
            begin_file_play(s, c->fs_entry[id].name, c->fs_entry[id].lba + LEAD);
            c->cd_conn = (uint8_t)fsel;
            c->play_start = c->fad = start;
            c->play_end = c->fs_entry[id].lba + LEAD + secs;
            c->play_max_repeat = 0; c->play_repeat = 0;
            c->play_type = 1;
            c->cdda_rd = c->cdda_wr = 0;
            c->status = ST_PLAY;
        }
        report(s, cur_status(s));
        break;
    }
    case 0x75:
        c->play_type = 0; c->cdda_rd = c->cdda_wr = 0; c->status = ST_PAUSE;
        report(s, cur_status(s)); set_hirq |= HIRQ_EFLS;
        break;
    case 0xE0:
        c->auth = 4;
        report(s, cur_status(s)); set_hirq |= HIRQ_EFLS | HIRQ_CSCT;
        break;
    case 0xE1:
        c->rr[0] = (uint16_t)(cur_status(s) << 8);
        c->rr[1] = c->auth;
        c->rr[2] = c->rr[3] = 0;
        break;
    default:
        fprintf(stderr, "CD block: unimplemented command %02x (%04x %04x %04x %04x)\n", cmd, cr[0], cr[1], cr[2], cr[3]);
        report(s, cur_status(s));
        break;
    }
    c->hirq |= set_hirq;
    result_unread = 1;
}

/* --------------------------------------------------------------- MMIO */

uint32_t cdb_read(saturn_t *s, uint32_t a, int size)
{
    cdb_t *c = &s->cdb;
    if (s->verbose > 2) fprintf(stderr, "CDB rd%d %08x pc=%08x hirq=%04x\n", size * 8, a, s->msh2.last_pc, c->hirq);
    if ((a & 0xFFFF) == 0x8000) {          /* data transfer port: 0x05818000 (32-bit), 0x05898000 (16-bit) */
        if (size == 4) return xfer_read(s, 4);
        if (size == 2) return xfer_read(s, 2);
        return xfer_read(s, 1);
    }
    switch (a & 0xFF) {
    case 0x08: return c->hirq;
    case 0x0C: return c->hirq_mask;
    case 0x18: return c->rr[0];
    case 0x1C: return c->rr[1];
    case 0x20: return c->rr[2];
    case 0x24: result_unread = 0; return c->rr[3];
    default: return 0;
    }
}

void cdb_write(saturn_t *s, uint32_t a, uint32_t v, int size)
{
    cdb_t *c = &s->cdb;
    if (s->verbose > 2) fprintf(stderr, "CDB wr%d %08x=%x pc=%08x\n", size * 8, a, v, s->msh2.last_pc);
    (void)size;
    switch (a & 0xFF) {
    case 0x08: c->hirq &= (uint16_t)v; return;
    case 0x0C: c->hirq_mask = (uint16_t)v; return;
    case 0x18: c->cr[0] = (uint16_t)v; return;
    case 0x1C: c->cr[1] = (uint16_t)v; return;
    case 0x20: c->cr[2] = (uint16_t)v; return;
    case 0x24: c->cr[3] = (uint16_t)v; execute(s); return;
    default: return;
    }
}
