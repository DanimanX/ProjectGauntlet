#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

struct TexEntry {
    int w = 0, h = 0;
    std::vector<uint32_t> rgba;   // 0xAABBGGRR
    bool missing = false;
};

// HD texture pack manager (hash cache + PNG replacement + optional BMP dump).
// Hashes decoded VDP1 sprites / VDP2 tiles by FNV-1a 64-bit over pixel data + dimensions.
// Looks up replacements in textures/<16-hex-hash>.png via stb_image (fh_image_load).
class TexPack {
public:
    bool enabled = false;
    std::string pack_dir = "textures";
    std::string dump_dir;         // non-empty = dump unseen sprites as BMP to this folder

    static uint64_t hash_rgba(const uint32_t* px, int w, int h);

    // Look up a replacement texture for the given hash (cached). Returns nullptr if none.
    const TexEntry* lookup(uint64_t hash);

    // If dump_dir is set and hash has not been dumped yet, write a 24-bit BMP.
    void maybe_dump(uint64_t hash, const uint32_t* px, int w, int h);

    void clear();
    size_t loaded_count() const { return loaded_; }

private:
    std::unordered_map<uint64_t, TexEntry> cache_;
    std::unordered_map<uint64_t, bool> dumped_;
    size_t loaded_ = 0;
};
