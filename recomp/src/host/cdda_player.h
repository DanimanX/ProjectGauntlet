#pragma once
#include <cstdint>
#include <string>
#include <vector>

// CD-DA replacement track loader/cache.
// Looks for music/trackNN.flac, music/trackNN.ogg, music/trackNN.wav (and trackN.*)
// in the configured search directories. Decodes to 44.1 kHz stereo 16-bit PCM on demand
// and serves exact 588-frame CD-DA sectors to the CD block.
class CddaPlayer {
public:
    bool enabled = true;
    std::vector<std::string> search_dirs = {"music", "."};

    // Fill `out` with 588 stereo int16 frames (1176 int16_t = 2352 bytes) for track `track_no`
    // (1-based Saturn track number) at `sector_offset` (0-based sector within that track).
    // Returns true if a replacement track was found and decoded; false to fall back to disc CD-DA.
    bool read_sector(int track_no, uint32_t sector_offset, int16_t* out);

    // Clear cached track (e.g. when toggled or reset).
    void clear();

private:
    int cached_track_ = -1;
    bool cached_missing_ = false;
    std::vector<int16_t> pcm_;   // interleaved stereo 44.1 kHz

    bool load_track(int track_no);
    bool decode_wav(const std::string& path);
    bool decode_flac(const std::string& path);
    bool decode_ogg(const std::string& path);
    static void resample_to_44100(const std::vector<int16_t>& in, int channels, int sample_rate,
                                  std::vector<int16_t>& out);
};
