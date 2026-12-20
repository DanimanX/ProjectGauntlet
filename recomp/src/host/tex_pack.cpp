#include "tex_pack.h"
#include "image.h"

#include <cstdio>
#include <cstring>
#include <filesystem>

namespace fs = std::filesystem;

uint64_t TexPack::hash_rgba(const uint32_t* px, int w, int h) {
    uint64_t hval = 14695981039346656037ull;
    auto mix = [&](uint64_t v) { hval ^= v; hval *= 1099511628211ull; };
    mix((uint64_t)(uint32_t)w);
    mix((uint64_t)(uint32_t)h);
    const size_t n = (size_t)w * (size_t)h;
    for (size_t i = 0; i < n; i++) mix(px[i]);
    return hval;
}

const TexEntry* TexPack::lookup(uint64_t hash) {
    if (!enabled) return nullptr;
    auto it = cache_.find(hash);
    if (it != cache_.end()) return it->second.missing ? nullptr : &it->second;

    TexEntry ent;
    char name[32];
    std::snprintf(name, sizeof name, "%016llx.png", (unsigned long long)hash);
    const fs::path p = fs::path(pack_dir) / name;
    std::error_code ec;
    if (fs::is_regular_file(p, ec)) {
        int w = 0, h = 0;
        if (uint8_t* raw = fh_image_load(p.string().c_str(), &w, &h)) {
            ent.w = w;
            ent.h = h;
            ent.rgba.resize((size_t)w * (size_t)h);
            std::memcpy(ent.rgba.data(), raw, (size_t)w * (size_t)h * 4u);
            fh_image_free(raw);
            loaded_++;
            auto [ins, _] = cache_.emplace(hash, std::move(ent));
            return &ins->second;
        }
    }
    ent.missing = true;
    cache_.emplace(hash, std::move(ent));
    return nullptr;
}

void TexPack::maybe_dump(uint64_t hash, const uint32_t* px, int w, int h) {
    if (dump_dir.empty() || !px || w <= 0 || h <= 0) return;
    if (dumped_.count(hash)) return;
    dumped_[hash] = true;

    std::error_code ec;
    fs::create_directories(dump_dir, ec);
    char name[32];
    std::snprintf(name, sizeof name, "%016llx.bmp", (unsigned long long)hash);
    const fs::path p = fs::path(dump_dir) / name;
    FILE* f = std::fopen(p.string().c_str(), "wb");
    if (!f) return;

    const uint32_t row_bytes = (uint32_t)w * 4u;
    const uint32_t img_bytes = row_bytes * (uint32_t)h;
    const uint32_t file_size = 54u + img_bytes;
    uint8_t hdr[54] = {0};
    hdr[0] = 'B'; hdr[1] = 'M';
    std::memcpy(hdr + 2, &file_size, 4);
    const uint32_t off = 54;
    std::memcpy(hdr + 10, &off, 4);
    const uint32_t dib = 40;
    std::memcpy(hdr + 14, &dib, 4);
    std::memcpy(hdr + 18, &w, 4);
    const int32_t neg_h = -h;
    std::memcpy(hdr + 22, &neg_h, 4);
    const uint16_t planes = 1, bpp = 32;
    std::memcpy(hdr + 26, &planes, 2);
    std::memcpy(hdr + 28, &bpp, 2);
    std::memcpy(hdr + 34, &img_bytes, 4);
    std::fwrite(hdr, 1, 54, f);
    std::fwrite(px, 4, (size_t)w * (size_t)h, f);
    std::fclose(f);
}

void TexPack::clear() {
    cache_.clear();
    dumped_.clear();
    loaded_ = 0;
}
