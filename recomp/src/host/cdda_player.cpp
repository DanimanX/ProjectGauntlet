#include "cdda_player.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>

#ifdef FH_HAVE_FLAC
#include <FLAC/stream_decoder.h>
#endif

#ifdef FH_HAVE_VORBIS
#include <vorbis/vorbisfile.h>
#endif

namespace fs = std::filesystem;

void CddaPlayer::clear() {
    cached_track_ = -1;
    cached_missing_ = false;
    pcm_.clear();
}

void CddaPlayer::resample_to_44100(const std::vector<int16_t>& in, int channels, int sample_rate,
                                   std::vector<int16_t>& out) {
    if (in.empty() || channels <= 0 || sample_rate <= 0) { out.clear(); return; }
    const size_t in_frames = in.size() / (size_t)channels;
    if (sample_rate == 44100 && channels == 2) {
        out = in;
        return;
    }
    const size_t out_frames = (size_t)std::llround((double)in_frames * 44100.0 / (double)sample_rate);
    out.resize(out_frames * 2);
    const double step = (double)sample_rate / 44100.0;
    for (size_t i = 0; i < out_frames; i++) {
        const double pos = (double)i * step;
        const size_t i0 = std::min((size_t)pos, in_frames - 1);
        const size_t i1 = std::min(i0 + 1, in_frames - 1);
        const double frac = pos - (double)i0;
        const int16_t l0 = in[i0 * (size_t)channels];
        const int16_t r0 = channels > 1 ? in[i0 * (size_t)channels + 1] : l0;
        const int16_t l1 = in[i1 * (size_t)channels];
        const int16_t r1 = channels > 1 ? in[i1 * (size_t)channels + 1] : l1;
        out[i * 2] = (int16_t)std::lrint(l0 + (l1 - l0) * frac);
        out[i * 2 + 1] = (int16_t)std::lrint(r0 + (r1 - r0) * frac);
    }
}

static uint16_t rd16le(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32le(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

bool CddaPlayer::decode_wav(const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    uint8_t hdr[12];
    if (std::fread(hdr, 1, 12, f) != 12 || std::memcmp(hdr, "RIFF", 4) != 0 || std::memcmp(hdr + 8, "WAVE", 4) != 0) {
        std::fclose(f);
        return false;
    }
    int channels = 0, sample_rate = 0, bits = 0, fmt = 0;
    std::vector<int16_t> raw;
    uint8_t ch[8];
    while (std::fread(ch, 1, 8, f) == 8) {
        const uint32_t sz = rd32le(ch + 4);
        if (std::memcmp(ch, "fmt ", 4) == 0 && sz >= 16) {
            std::vector<uint8_t> b(sz);
            if (std::fread(b.data(), 1, sz, f) != sz) break;
            fmt = rd16le(b.data());
            channels = rd16le(b.data() + 2);
            sample_rate = (int)rd32le(b.data() + 4);
            bits = rd16le(b.data() + 14);
        } else if (std::memcmp(ch, "data", 4) == 0 && fmt == 1 && (bits == 16 || bits == 8) && channels >= 1) {
            if (bits == 16) {
                raw.resize(sz / 2);
                const size_t got = std::fread(raw.data(), 2, raw.size(), f);
                raw.resize(got);
            } else {
                std::vector<uint8_t> b(sz);
                const size_t got = std::fread(b.data(), 1, sz, f);
                raw.resize(got);
                for (size_t i = 0; i < got; i++) raw[i] = (int16_t)(((int)b[i] - 128) << 8);
            }
            break;
        } else {
            std::fseek(f, (long)(sz + (sz & 1u)), SEEK_CUR);
        }
    }
    std::fclose(f);
    if (raw.empty() || channels <= 0 || sample_rate <= 0) return false;
    resample_to_44100(raw, channels, sample_rate, pcm_);
    return !pcm_.empty();
}

#ifdef FH_HAVE_FLAC
struct FlacCtx {
    std::vector<int16_t> raw;
    int channels = 0;
    int sample_rate = 0;
};

static FLAC__StreamDecoderWriteStatus flac_write_cb(const FLAC__StreamDecoder*, const FLAC__Frame* frame,
                                                    const FLAC__int32* const buf[], void* client_data) {
    FlacCtx* ctx = (FlacCtx*)client_data;
    const unsigned ch = frame->header.channels;
    const unsigned n = frame->header.blocksize;
    const unsigned bps = frame->header.bits_per_sample;
    ctx->channels = (int)ch;
    ctx->sample_rate = (int)frame->header.sample_rate;
    const size_t base = ctx->raw.size();
    ctx->raw.resize(base + (size_t)n * ch);
    const int shift = (int)bps - 16;
    for (unsigned i = 0; i < n; i++) {
        for (unsigned c = 0; c < ch; c++) {
            int32_t v = buf[c][i];
            if (shift > 0) v >>= shift;
            else if (shift < 0) v <<= -shift;
            ctx->raw[base + (size_t)i * ch + c] = (int16_t)std::clamp(v, -32768, 32767);
        }
    }
    return FLAC__STREAM_DECODER_WRITE_STATUS_CONTINUE;
}

static void flac_err_cb(const FLAC__StreamDecoder*, FLAC__StreamDecoderErrorStatus, void*) {}

bool CddaPlayer::decode_flac(const std::string& path) {
    FLAC__StreamDecoder* dec = FLAC__stream_decoder_new();
    if (!dec) return false;
    FlacCtx ctx;
    bool ok = FLAC__stream_decoder_init_file(dec, path.c_str(), flac_write_cb, nullptr, flac_err_cb, &ctx) ==
                  FLAC__STREAM_DECODER_INIT_STATUS_OK &&
              FLAC__stream_decoder_process_until_end_of_stream(dec);
    FLAC__stream_decoder_finish(dec);
    FLAC__stream_decoder_delete(dec);
    if (!ok || ctx.raw.empty()) return false;
    resample_to_44100(ctx.raw, ctx.channels, ctx.sample_rate, pcm_);
    return !pcm_.empty();
}
#else
bool CddaPlayer::decode_flac(const std::string&) { return false; }
#endif

#ifdef FH_HAVE_VORBIS
bool CddaPlayer::decode_ogg(const std::string& path) {
    OggVorbis_File vf;
    if (ov_fopen(path.c_str(), &vf) != 0) return false;
    vorbis_info* vi = ov_info(&vf, -1);
    const int channels = vi ? vi->channels : 2;
    const int rate = vi ? (int)vi->rate : 44100;
    std::vector<int16_t> raw;
    char buf[4096];
    int sec = 0;
    long n = 0;
    while ((n = ov_read(&vf, buf, sizeof buf, 0, 2, 1, &sec)) > 0) {
        const size_t base = raw.size();
        raw.resize(base + (size_t)n / 2);
        std::memcpy(raw.data() + base, buf, (size_t)n);
    }
    ov_clear(&vf);
    if (raw.empty()) return false;
    resample_to_44100(raw, channels, rate, pcm_);
    return !pcm_.empty();
}
#else
bool CddaPlayer::decode_ogg(const std::string&) { return false; }
#endif

bool CddaPlayer::load_track(int track_no) {
    cached_track_ = track_no;
    cached_missing_ = true;
    pcm_.clear();

    char names[2][32];
    std::snprintf(names[0], sizeof names[0], "track%02d", track_no);
    std::snprintf(names[1], sizeof names[1], "track%d", track_no);
    static const char* const kExts[] = {".flac", ".ogg", ".wav"};

    std::error_code ec;
    for (const std::string& dir : search_dirs) {
        for (const char* base : names) {
            for (const char* ext : kExts) {
                const fs::path p = fs::path(dir) / (std::string(base) + ext);
                if (!fs::is_regular_file(p, ec)) continue;
                bool ok = false;
                if (std::strcmp(ext, ".flac") == 0) ok = decode_flac(p.string());
                else if (std::strcmp(ext, ".ogg") == 0) ok = decode_ogg(p.string());
                else if (std::strcmp(ext, ".wav") == 0) ok = decode_wav(p.string());
                if (ok) {
                    cached_missing_ = false;
                    std::fprintf(stderr, "cdda: using replacement %s (%zu frames)\n", p.string().c_str(), pcm_.size() / 2);
                    return true;
                }
            }
        }
    }
    return false;
}

bool CddaPlayer::read_sector(int track_no, uint32_t sector_offset, int16_t* out) {
    if (!enabled || track_no < 1) return false;
    if (cached_track_ != track_no) load_track(track_no);
    if (cached_missing_ || pcm_.empty()) return false;

    const size_t total_frames = pcm_.size() / 2;
    const size_t start = (size_t)sector_offset * 588u;
    if (start >= total_frames) {
        std::memset(out, 0, 588u * 2u * sizeof(int16_t));
        return true;
    }
    const size_t avail = std::min<size_t>(588u, total_frames - start);
    std::memcpy(out, pcm_.data() + start * 2u, avail * 2u * sizeof(int16_t));
    if (avail < 588u) std::memset(out + avail * 2u, 0, (588u - avail) * 2u * sizeof(int16_t));
    return true;
}
