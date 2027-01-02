#include "tex_pack.h"
#include "image.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>

namespace fs = std::filesystem;

namespace {

inline uint8_t rd_vram_u8(const uint8_t* vram, uint32_t a) {
    return vram[a & 0x7FFFFu];
}

inline uint16_t rd_vram_be16(const uint8_t* vram, uint32_t a) {
    a &= 0x7FFFEu;
    return (uint16_t)((uint16_t)vram[a] << 8 | vram[a + 1u]);
}

inline uint32_t rgb555_to_rgba(uint16_t c) {
    const uint32_t r = (c & 31u) * 255u / 31u;
    const uint32_t g = ((c >> 5) & 31u) * 255u / 31u;
    const uint32_t b = ((c >> 10) & 31u) * 255u / 31u;
    return 0xFF000000u | (b << 16) | (g << 8) | r;
}

inline uint32_t cram_to_rgba(const uint8_t* cram, uint16_t cram_mode, uint32_t idx) {
    if (!cram) return 0xFF808080u;
    if (cram_mode == 2) {
        const uint32_t a = (idx * 4u) & 0xFFCu;
        const uint32_t r = cram[a + 3u];
        const uint32_t g = cram[a + 2u];
        const uint32_t b = cram[a + 1u];
        return 0xFF000000u | (b << 16) | (g << 8) | r;
    }
    const uint32_t a = (idx * 2u) & 0xFFEu;
    const uint16_t w = (uint16_t)((uint16_t)cram[a] << 8 | cram[a + 1u]);
    return rgb555_to_rgba(w);
}

inline float luma_rgba(uint32_t px) {
    const float r = (float)(px & 0xFFu) * (1.0f / 255.0f);
    const float g = (float)((px >> 8) & 0xFFu) * (1.0f / 255.0f);
    const float b = (float)((px >> 16) & 0xFFu) * (1.0f / 255.0f);
    return 0.2126f * r + 0.7152f * g + 0.0722f * b;
}

inline uint32_t pack_rgba(float r, float g, float b, float a) {
    const uint32_t R = (uint32_t)std::clamp((int)(r * 255.0f + 0.5f), 0, 255);
    const uint32_t G = (uint32_t)std::clamp((int)(g * 255.0f + 0.5f), 0, 255);
    const uint32_t B = (uint32_t)std::clamp((int)(b * 255.0f + 0.5f), 0, 255);
    const uint32_t A = (uint32_t)std::clamp((int)(a * 255.0f + 0.5f), 0, 255);
    return (A << 24) | (B << 16) | (G << 8) | R;
}

void resample_rgba(const uint32_t* src, int sw, int sh, uint32_t* dst, int dw, int dh) {
    for (int y = 0; y < dh; y++) {
        const float fy = ((float)y + 0.5f) * (float)sh / (float)dh - 0.5f;
        const int y0 = std::clamp((int)std::floor(fy), 0, sh - 1);
        const int y1 = std::min(y0 + 1, sh - 1);
        const float ty = std::clamp(fy - (float)y0, 0.0f, 1.0f);
        for (int x = 0; x < dw; x++) {
            const float fx = ((float)x + 0.5f) * (float)sw / (float)dw - 0.5f;
            const int x0 = std::clamp((int)std::floor(fx), 0, sw - 1);
            const int x1 = std::min(x0 + 1, sw - 1);
            const float tx = std::clamp(fx - (float)x0, 0.0f, 1.0f);
            const uint32_t c00 = src[(size_t)y0 * sw + x0];
            const uint32_t c10 = src[(size_t)y0 * sw + x1];
            const uint32_t c01 = src[(size_t)y1 * sw + x0];
            const uint32_t c11 = src[(size_t)y1 * sw + x1];
            uint32_t out = 0;
            for (int ch = 0; ch < 4; ch++) {
                const float v00 = (float)((c00 >> (ch * 8)) & 0xFFu);
                const float v10 = (float)((c10 >> (ch * 8)) & 0xFFu);
                const float v01 = (float)((c01 >> (ch * 8)) & 0xFFu);
                const float v11 = (float)((c11 >> (ch * 8)) & 0xFFu);
                const float v = (v00 * (1.0f - tx) + v10 * tx) * (1.0f - ty) +
                                (v01 * (1.0f - tx) + v11 * tx) * ty;
                out |= ((uint32_t)std::clamp((int)(v + 0.5f), 0, 255)) << (ch * 8);
            }
            dst[(size_t)y * dw + x] = out;
        }
    }
}

uint32_t parse_surface_name(const char* s) {
    if (!s) return RF_SURF_DEFAULT;
    if (!std::strcmp(s, "hull")) return RF_SURF_HULL;
    if (!std::strcmp(s, "energy")) return RF_SURF_ENERGY;
    if (!std::strcmp(s, "explosion")) return RF_SURF_EXPLOSION;
    if (!std::strcmp(s, "water")) return RF_SURF_WATER;
    if (!std::strcmp(s, "ground")) return RF_SURF_GROUND;
    if (!std::strcmp(s, "ui")) return RF_SURF_UI;
    return RF_SURF_DEFAULT;
}

} // namespace

// -----------------------------------------------------------------------------
// PbrAtlas (2048x2048 for 1080p, 4096x4096 for 2K & 4K)
// -----------------------------------------------------------------------------

void PbrAtlas::configure_tier(int tier) {
    int new_dim = 2048;
    int new_tile = 256;
    if (tier == RF_TEX_2K) { new_dim = 4096; new_tile = 384; }
    else if (tier >= RF_TEX_4K) { new_dim = 4096; new_tile = 512; }
    if (new_dim != dim || new_tile != max_tile) {
        dim = new_dim;
        max_tile = new_tile;
        clear();
    }
}

void PbrAtlas::init() {
    if (initialized) return;
    const size_t n = (size_t)dim * (size_t)dim;
    albedo.assign(n, 0xFF808080u);
    normal.assign(n, 0xFFFF8080u);    // (0.5, 0.5, 1.0, 1.0)
    orm.assign(n, 0xFF2673FFu);       // AO=1, Rough=0.45, Metal=0.15
    emissive.assign(n, 0x00000000u);
    cur_x = 1;
    cur_y = 1;
    row_h = 0;
    initialized = true;
    generation++;
}

void PbrAtlas::clear() {
    initialized = false;
    albedo.clear();
    normal.clear();
    orm.clear();
    emissive.clear();
    cur_x = 1;
    cur_y = 1;
    row_h = 0;
    generation++;
}

bool PbrAtlas::pack(TexEntry& ent) {
    if (ent.w <= 0 || ent.h <= 0 || ent.rgba.empty()) return false;
    init();
    if (ent.atlas_w > 0 && ent.atlas_h > 0) return true;

    int pw = ent.w, ph = ent.h;
    if (pw > max_tile || ph > max_tile) {
        const float s = (float)max_tile / (float)std::max(pw, ph);
        pw = std::max(1, (int)(pw * s));
        ph = std::max(1, (int)(ph * s));
    }

    if (cur_x + pw + 2 >= dim) {
        cur_x = 1;
        cur_y += row_h + 2;
        row_h = 0;
    }
    if (cur_y + ph + 2 >= dim) {
        // Atlas full: skip packing additional tiles rather than corrupting active tiles
        return false;
    }

    const int ax = cur_x, ay = cur_y;
    cur_x += pw + 2;
    row_h = std::max(row_h, ph);

    auto blit_layer = [&](const std::vector<uint32_t>& src, std::vector<uint32_t>& dst, uint32_t fallback) {
        if (src.empty()) {
            for (int y = 0; y < ph; y++)
                for (int x = 0; x < pw; x++)
                    dst[(size_t)(ay + y) * dim + (ax + x)] = fallback;
            return;
        }
        if (pw == ent.w && ph == ent.h && src.size() == (size_t)ent.w * ent.h) {
            for (int y = 0; y < ph; y++)
                std::memcpy(&dst[(size_t)(ay + y) * dim + ax], &src[(size_t)y * pw], (size_t)pw * 4u);
        } else {
            std::vector<uint32_t> tmp((size_t)pw * ph);
            resample_rgba(src.data(), ent.w, ent.h, tmp.data(), pw, ph);
            for (int y = 0; y < ph; y++)
                std::memcpy(&dst[(size_t)(ay + y) * dim + ax], &tmp[(size_t)y * pw], (size_t)pw * 4u);
        }
    };

    blit_layer(ent.rgba, albedo, 0xFF808080u);
    blit_layer(ent.normal, normal, 0xFFFF8080u);
    blit_layer(ent.orm, orm, pack_rgba(1.0f, ent.mat.roughness, ent.mat.metallic, 1.0f));
    blit_layer(ent.emissive, emissive, 0x00000000u);

    ent.atlas_x = (uint16_t)ax;
    ent.atlas_y = (uint16_t)ay;
    ent.atlas_w = (uint16_t)pw;
    ent.atlas_h = (uint16_t)ph;
    generation++;
    return true;
}

// -----------------------------------------------------------------------------
// TexPack
// -----------------------------------------------------------------------------

const char* TexPack::surface_name(uint32_t s) {
    switch (s) {
    case RF_SURF_HULL:      return "hull";
    case RF_SURF_ENERGY:    return "energy";
    case RF_SURF_EXPLOSION: return "explosion";
    case RF_SURF_WATER:     return "water";
    case RF_SURF_GROUND:    return "ground";
    case RF_SURF_UI:        return "ui";
    default:                return "default";
    }
}

const char* TexPack::tier_name(int tier) {
    switch (tier) {
    case RF_TEX_2K: return "2K";
    case RF_TEX_4K: return "4K";
    default:        return "1080p";
    }
}

void TexPack::set_tier(int tier) {
    tier = std::clamp(tier, (int)RF_TEX_1080P, (int)RF_TEX_4K);
    if (tier != tex_tier) {
        tex_tier = tier;
        clear();
        atlas_.configure_tier(tier);
    } else {
        atlas_.configure_tier(tier);
    }
}

static bool dir_has_pack_files(const fs::path& dir) {
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) return false;
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        std::string ext = entry.path().extension().string();
        for (char& c : ext) c = (char)std::tolower((unsigned char)c);
        if (ext == ".png" || ext == ".ini" || ext == ".json") return true;
    }
    return false;
}

std::string TexPack::active_pack_dir() const {
    std::error_code ec;
    const char* suffix = (tex_tier == RF_TEX_4K) ? "4k" : ((tex_tier == RF_TEX_2K) ? "2k" : "1080p");
    // Prefer populated pack_dir/<tier> (e.g. textures/4k) and pack_dir_<tier> (e.g. textures_4k),
    // then root pack_dir (textures/), then any populated sibling tier (important on Android where
    // textures/{1080p,2k,4k}/ are pre-created in external storage).
    const fs::path sub = fs::path(pack_dir) / suffix;
    if (dir_has_pack_files(sub)) return sub.string();
    const fs::path sib = pack_dir + "_" + suffix;
    if (dir_has_pack_files(sib)) return sib.string();
    if (dir_has_pack_files(pack_dir)) return pack_dir;
    for (const char* alt : {"4k", "2k", "1080p"}) {
        const fs::path p = fs::path(pack_dir) / alt;
        if (dir_has_pack_files(p)) return p.string();
    }
    if (fs::is_directory(sub, ec)) return sub.string();
    if (fs::is_directory(sib, ec)) return sib.string();
    return pack_dir;
}

void TexPack::begin_frame() {
    frame_cache_.clear();
}

uint64_t TexPack::hash_rgba(const uint32_t* px, int w, int h) {
    uint64_t hval = 14695981039346656037ull;
    auto mix = [&](uint64_t v) { hval ^= v; hval *= 1099511628211ull; };
    mix((uint64_t)(uint32_t)w);
    mix((uint64_t)(uint32_t)h);
    const size_t n = (size_t)w * (size_t)h;
    for (size_t i = 0; i < n; i++) mix(px[i]);
    return hval;
}

uint64_t TexPack::hash_vdp1_sprite(const v1_cmd_t& cmd, const uint32_t* rgba, int w, int h) {
    uint64_t hval = 14695981039346656037ull;
    auto mix = [&](uint64_t v) { hval ^= v; hval *= 1099511628211ull; };
    mix(0x56445031ull); // 'VDP1'
    mix((uint64_t)cmd.color_mode);
    mix((uint64_t)(uint32_t)w);
    mix((uint64_t)(uint32_t)h);
    const size_t n = (size_t)w * (size_t)h;
    for (size_t i = 0; i < n; i++) mix(rgba[i]);
    return hval;
}

bool TexPack::decode_vdp1_sprite(const v1_cmd_t& cmd, const uint8_t* vram, const uint8_t* cram,
                                 uint16_t cram_mode, std::vector<uint32_t>& out_rgba, int& out_w, int& out_h) {
    if (!cmd.textured || !vram || cmd.w == 0 || cmd.h == 0 || cmd.w > 512 || cmd.h > 256)
        return false;
    out_w = (int)cmd.w;
    out_h = (int)cmd.h;
    out_rgba.assign((size_t)out_w * out_h, 0u);
    const bool ecd = (cmd.cmd_mode & 0x80u) != 0;
    const bool spd = (cmd.cmd_mode & 0x40u) != 0;
    const uint32_t base = cmd.srca;

    for (int y = 0; y < out_h; y++) {
        int ends = 0;
        for (int x = 0; x < out_w; x++) {
            uint16_t col = 0;
            bool opaque = false;
            if (cmd.color_mode <= 1) {
                const uint8_t b = rd_vram_u8(vram, base + (uint32_t)(y * out_w + x) / 2u);
                const uint32_t px = (x & 1) ? (b & 0xFu) : (b >> 4);
                if (!ecd && px == 0xFu) { if (++ends >= 2) break; continue; }
                if (!spd && px == 0u) continue;
                col = (cmd.color_mode == 0) ? (uint16_t)((cmd.colr & 0xFFF0u) | px)
                                            : rd_vram_be16(vram, cmd.lut + px * 2u);
                opaque = true;
            } else if (cmd.color_mode <= 4) {
                const uint32_t px = rd_vram_u8(vram, base + (uint32_t)(y * out_w + x));
                if (!ecd && px == 0xFFu) { if (++ends >= 2) break; continue; }
                if (!spd && px == 0u) continue;
                if (cmd.color_mode == 2) col = (uint16_t)((cmd.colr & 0xFFC0u) | (px & 0x3Fu));
                else if (cmd.color_mode == 3) col = (uint16_t)((cmd.colr & 0xFF80u) | (px & 0x7Fu));
                else col = (uint16_t)((cmd.colr & 0xFF00u) | px);
                opaque = true;
            } else {
                const uint16_t px = rd_vram_be16(vram, base + (uint32_t)(y * out_w + x) * 2u);
                if (!ecd && px == 0x7FFFu) { if (++ends >= 2) break; continue; }
                if (!spd && (px & 0x8000u) == 0u) continue;
                col = px;
                opaque = true;
            }
            if (!opaque) continue;
            uint32_t rgba;
            if (col & 0x8000u) {
                rgba = rgb555_to_rgba(col);
            } else {
                rgba = cram_to_rgba(cram, cram_mode, col & 0x7FFu);
            }
            out_rgba[(size_t)y * out_w + x] = rgba;
        }
    }
    return true;
}

PbrMaterial TexPack::classify_vdp1_material(const v1_cmd_t& cmd, const uint32_t* rgba, int w, int h) {
    PbrMaterial m;
    if (!rgba || w <= 0 || h <= 0) {
        if (cmd.kind == V1K_QUAD) {
            m.surface = RF_SURF_HULL;
            m.metallic = 0.72f;
            m.roughness = 0.26f;
        }
        return m;
    }

    int opaque = 0, hot = 0, fiery = 0, cyan_energy = 0, metallic_px = 0;
    float sum_luma = 0.0f, sum_sat = 0.0f;
    float er = 0.0f, eg = 0.0f, eb = 0.0f;
    const size_t n = (size_t)w * h;
    for (size_t i = 0; i < n; i++) {
        const uint32_t px = rgba[i];
        if ((px >> 24) < 128u) continue;
        opaque++;
        const float r = (float)(px & 0xFFu) * (1.0f / 255.0f);
        const float g = (float)((px >> 8) & 0xFFu) * (1.0f / 255.0f);
        const float b = (float)((px >> 16) & 0xFFu) * (1.0f / 255.0f);
        const float mx = std::max({r, g, b});
        const float mn = std::min({r, g, b});
        const float lum = 0.2126f * r + 0.7152f * g + 0.0722f * b;
        const float sat = mx > 1e-4f ? (mx - mn) / mx : 0.0f;
        sum_luma += lum;
        sum_sat += sat;
        if (lum > 0.76f) {
            hot++;
            er += r; eg += g; eb += b;
        }
        if (r > 0.75f && g > 0.35f && b < 0.35f) fiery++;
        if ((b > 0.72f && g > 0.58f && r < 0.45f) || (r > 0.75f && b > 0.68f && g < 0.45f)) cyan_energy++;
        if (sat < 0.38f && lum > 0.14f && lum < 0.82f) metallic_px++;
    }

    if (opaque == 0) return m;
    const float inv = 1.0f / (float)opaque;
    const float avg_lum = sum_luma * inv;
    const float avg_sat = sum_sat * inv;
    const float hot_ratio = (float)hot * inv;
    const float fiery_ratio = (float)fiery * inv;
    const float energy_ratio = (float)cyan_energy * inv;
    const float metal_ratio = (float)metallic_px * inv;
    const bool half_trans = ((cmd.ccalc & 3u) == 3u);

    if (hot > 0) {
        const float ih = 1.0f / (float)hot;
        m.emissive_r = std::clamp(er * ih, 0.0f, 1.0f);
        m.emissive_g = std::clamp(eg * ih, 0.0f, 1.0f);
        m.emissive_b = std::clamp(eb * ih, 0.0f, 1.0f);
    }

    if (fiery_ratio > 0.28f && avg_lum > 0.42f) {
        m.surface = RF_SURF_EXPLOSION;
        m.roughness = 0.48f;
        m.metallic = 0.0f;
        m.emissive_strength = half_trans ? 3.2f : 2.4f;
    } else if (half_trans || (energy_ratio > 0.32f && avg_lum > 0.46f) || (hot_ratio > 0.52f && avg_sat > 0.42f)) {
        m.surface = RF_SURF_ENERGY;
        m.roughness = 0.18f;
        m.metallic = 0.05f;
        m.emissive_strength = half_trans ? 2.6f : 1.9f;
    } else if (cmd.kind == V1K_QUAD || metal_ratio > 0.42f) {
        m.surface = RF_SURF_HULL;
        m.metallic = std::clamp(0.58f + 0.30f * metal_ratio, 0.52f, 0.88f);
        m.roughness = std::clamp(0.34f - 0.12f * metal_ratio, 0.16f, 0.38f);
        m.emissive_strength = 0.0f;
    } else {
        m.surface = RF_SURF_DEFAULT;
        m.metallic = 0.22f;
        m.roughness = 0.48f;
        m.emissive_strength = 0.0f;
    }
    return m;
}

void TexPack::synthesize_procedural_pbr(const uint32_t* albedo, int w, int h, const PbrMaterial& mat,
                                        std::vector<uint32_t>& out_normal,
                                        std::vector<uint32_t>& out_orm,
                                        std::vector<uint32_t>& out_emissive) {
    const size_t n = (size_t)w * h;
    out_normal.resize(n);
    out_orm.resize(n);
    out_emissive.resize(n);

    auto sample_h = [&](int x, int y) -> float {
        x = std::clamp(x, 0, w - 1);
        y = std::clamp(y, 0, h - 1);
        const uint32_t px = albedo[(size_t)y * w + x];
        return ((px >> 24) < 128u) ? 0.0f : luma_rgba(px);
    };

    const float normal_strength = (mat.surface == RF_SURF_HULL) ? 2.6f : 1.5f;

    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            const size_t idx = (size_t)y * w + x;
            const uint32_t px = albedo[idx];
            const float a = (float)(px >> 24) * (1.0f / 255.0f);
            if (a < 0.5f) {
                out_normal[idx] = 0xFFFF8080u;
                out_orm[idx] = pack_rgba(1.0f, mat.roughness, mat.metallic, 1.0f);
                out_emissive[idx] = 0u;
                continue;
            }
            const float tl = sample_h(x - 1, y - 1), t = sample_h(x, y - 1), tr = sample_h(x + 1, y - 1);
            const float l  = sample_h(x - 1, y),     c = sample_h(x, y),     r  = sample_h(x + 1, y);
            const float bl = sample_h(x - 1, y + 1), b = sample_h(x, y + 1), br = sample_h(x + 1, y + 1);
            const float dx = (tr + 2.0f * r + br) - (tl + 2.0f * l + bl);
            const float dy = (bl + 2.0f * b + br) - (tl + 2.0f * t + tr);
            float nx = -dx * normal_strength;
            float ny = -dy * normal_strength;
            float nz = 1.0f;
            const float inv_len = 1.0f / std::sqrt(nx * nx + ny * ny + nz * nz);
            nx *= inv_len; ny *= inv_len; nz *= inv_len;
            out_normal[idx] = pack_rgba(nx * 0.5f + 0.5f, ny * 0.5f + 0.5f, nz * 0.5f + 0.5f, 1.0f);

            const float avg_nb = (tl + t + tr + l + r + bl + b + br) * 0.125f;
            const float ao = std::clamp(0.86f + (c - avg_nb) * 0.6f, 0.45f, 1.0f);
            const float rough = std::clamp(mat.roughness + (0.5f - c) * 0.18f, 0.08f, 0.95f);
            out_orm[idx] = pack_rgba(ao, rough, mat.metallic, 1.0f);

            const float cr = (float)(px & 0xFFu) * (1.0f / 255.0f);
            const float cg = (float)((px >> 8) & 0xFFu) * (1.0f / 255.0f);
            const float cb = (float)((px >> 16) & 0xFFu) * (1.0f / 255.0f);
            float em = 0.0f;
            if (mat.surface == RF_SURF_ENERGY || mat.surface == RF_SURF_EXPLOSION) {
                em = std::clamp(c * 1.15f, 0.0f, 1.0f);
            } else if (c > 0.85f && mat.emissive_strength > 0.1f) {
                em = (c - 0.82f) / 0.18f;
            }
            out_emissive[idx] = pack_rgba(cr * em, cg * em, cb * em, em);
        }
    }
}

void TexPack::load_manifest() {
    if (manifest_loaded_) return;
    manifest_loaded_ = true;
    const std::string dir = active_pack_dir();
    fs::path p = fs::path(dir) / "materials.ini";
    std::error_code ec;
    if (!fs::is_regular_file(p, ec)) p = fs::path(pack_dir) / "materials.ini";
    FILE* f = std::fopen(p.string().c_str(), "r");
    if (!f) return;

    uint64_t cur_hash = 0;
    bool have_section = false;
    PbrMaterial cur{};
    auto commit = [&]() {
        if (have_section) {
            cur.has_override = true;
            manifest_[cur_hash] = cur;
        }
    };

    char line[512];
    while (std::fgets(line, sizeof line, f)) {
        char* s = line;
        while (*s == ' ' || *s == '\t') s++;
        s[std::strcspn(s, "\r\n")] = 0;
        if (*s == 0 || *s == '#' || *s == ';') continue;
        if (*s == '[') {
            commit();
            have_section = false;
            cur = PbrMaterial{};
            char* end = std::strchr(s + 1, ']');
            if (end) {
                *end = 0;
                char* ep = nullptr;
                const uint64_t h = std::strtoull(s + 1, &ep, 16);
                if (ep && ep != s + 1) {
                    cur_hash = h;
                    have_section = true;
                }
            }
            continue;
        }
        if (!have_section) continue;
        char* eq = std::strchr(s, '=');
        if (!eq) continue;
        *eq = 0;
        const char* k = s;
        const char* v = eq + 1;
        if (!std::strcmp(k, "roughness")) cur.roughness = std::clamp((float)std::atof(v), 0.04f, 1.0f);
        else if (!std::strcmp(k, "metallic")) cur.metallic = std::clamp((float)std::atof(v), 0.0f, 1.0f);
        else if (!std::strcmp(k, "emissive_strength")) cur.emissive_strength = std::clamp((float)std::atof(v), 0.0f, 16.0f);
        else if (!std::strcmp(k, "surface")) cur.surface = parse_surface_name(v);
        else if (!std::strcmp(k, "emissive_color")) {
            unsigned r = 255, g = 255, b = 255;
            if (std::sscanf(v, "%2x%2x%2x", &r, &g, &b) == 3) {
                cur.emissive_r = (float)r / 255.0f;
                cur.emissive_g = (float)g / 255.0f;
                cur.emissive_b = (float)b / 255.0f;
            }
        }
    }
    commit();
    std::fclose(f);
}

void TexPack::preload_pack() {
    if (!enabled) return;
    load_manifest();
    const std::string dir = active_pack_dir();
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) return;
    atlas_.configure_tier(tex_tier);

    // Preload all <16-hex-hash>.png files in active tier folder once at startup!
    std::vector<uint64_t> hashes;
    for (const auto& de : fs::directory_iterator(dir, ec)) {
        if (!de.is_regular_file(ec)) continue;
        const std::string stem = de.path().stem().string();
        if (stem.size() != 16 || de.path().extension() != ".png") continue;
        char* ep = nullptr;
        const uint64_t h = std::strtoull(stem.c_str(), &ep, 16);
        if (ep && (size_t)(ep - stem.c_str()) == 16) hashes.push_back(h);
    }
    std::sort(hashes.begin(), hashes.end());
    for (uint64_t hash : hashes) {
        if (cache_.count(hash)) continue;
        TexEntry ent;
        auto mit = manifest_.find(hash);
        if (mit != manifest_.end()) ent.mat = mit->second;
        if (try_load_pbr_files(hash, ent)) {
            if (!ent.has_custom_normal || !ent.has_custom_orm || !ent.has_custom_emissive) {
                std::vector<uint32_t> sn, sorm, sem;
                synthesize_procedural_pbr(ent.rgba.data(), ent.w, ent.h, ent.mat, sn, sorm, sem);
                if (!ent.has_custom_normal) ent.normal.swap(sn);
                if (!ent.has_custom_orm) ent.orm.swap(sorm);
                if (!ent.has_custom_emissive) ent.emissive.swap(sem);
            }
            atlas_.pack(ent);
            loaded_++;
            cache_.emplace(hash, std::move(ent));
        }
    }
}

bool TexPack::try_load_pbr_files(uint64_t hash, TexEntry& ent) {
    char base[32];
    std::snprintf(base, sizeof base, "%016llx", (unsigned long long)hash);
    std::error_code ec;
    const std::string dir = active_pack_dir();

    auto load_png = [&](const std::string& fname, std::vector<uint32_t>& out, int& w, int& h) -> bool {
        fs::path p = fs::path(dir) / fname;
        if (!fs::is_regular_file(p, ec) && dir != pack_dir) p = fs::path(pack_dir) / fname;
        if (!fs::is_regular_file(p, ec)) return false;
        int iw = 0, ih = 0;
        uint8_t* raw = fh_image_load(p.string().c_str(), &iw, &ih);
        if (!raw) return false;
        w = iw; h = ih;
        out.resize((size_t)iw * ih);
        std::memcpy(out.data(), raw, (size_t)iw * ih * 4u);
        fh_image_free(raw);
        return true;
    };

    int aw = 0, ah = 0;
    if (load_png(std::string(base) + ".png", ent.rgba, aw, ah) ||
        load_png(std::string(base) + "_albedo.png", ent.rgba, aw, ah)) {
        ent.w = aw;
        ent.h = ah;
        ent.has_custom_albedo = true;
    } else {
        return false;
    }

    int nw = 0, nh = 0;
    if (load_png(std::string(base) + "_normal.png", ent.normal, nw, nh)) {
        if (nw != aw || nh != ah) {
            std::vector<uint32_t> tmp((size_t)aw * ah);
            resample_rgba(ent.normal.data(), nw, nh, tmp.data(), aw, ah);
            ent.normal.swap(tmp);
        }
        ent.has_custom_normal = true;
    }

    std::vector<uint32_t> r_map, m_map;
    int rw = 0, rh = 0, mw = 0, mh = 0;
    const bool has_r = load_png(std::string(base) + "_roughness.png", r_map, rw, rh);
    const bool has_m = load_png(std::string(base) + "_metallic.png", m_map, mw, mh);
    if (has_r || has_m) {
        if (has_r && (rw != aw || rh != ah)) {
            std::vector<uint32_t> tmp((size_t)aw * ah);
            resample_rgba(r_map.data(), rw, rh, tmp.data(), aw, ah);
            r_map.swap(tmp);
        }
        if (has_m && (mw != aw || mh != ah)) {
            std::vector<uint32_t> tmp((size_t)aw * ah);
            resample_rgba(m_map.data(), mw, mh, tmp.data(), aw, ah);
            m_map.swap(tmp);
        }
        ent.orm.resize((size_t)aw * ah);
        for (size_t i = 0; i < ent.orm.size(); i++) {
            const float rough = has_r ? (float)(r_map[i] & 0xFFu) / 255.0f : ent.mat.roughness;
            const float metal = has_m ? (float)(m_map[i] & 0xFFu) / 255.0f : ent.mat.metallic;
            ent.orm[i] = pack_rgba(1.0f, rough, metal, 1.0f);
        }
        ent.has_custom_orm = true;
    }

    int ew = 0, eh = 0;
    if (load_png(std::string(base) + "_emissive.png", ent.emissive, ew, eh)) {
        if (ew != aw || eh != ah) {
            std::vector<uint32_t> tmp((size_t)aw * ah);
            resample_rgba(ent.emissive.data(), ew, eh, tmp.data(), aw, ah);
            ent.emissive.swap(tmp);
        }
        ent.has_custom_emissive = true;
    }
    return true;
}

const TexEntry* TexPack::lookup(uint64_t hash) {
    if (!enabled) return nullptr;
    load_manifest();
    auto it = cache_.find(hash);
    if (it != cache_.end()) return it->second.missing ? nullptr : &it->second;

    TexEntry ent;
    auto mit = manifest_.find(hash);
    if (mit != manifest_.end()) ent.mat = mit->second;

    if (try_load_pbr_files(hash, ent)) {
        if (!ent.has_custom_normal || !ent.has_custom_orm || !ent.has_custom_emissive) {
            std::vector<uint32_t> sn, sorm, sem;
            synthesize_procedural_pbr(ent.rgba.data(), ent.w, ent.h, ent.mat, sn, sorm, sem);
            if (!ent.has_custom_normal) ent.normal.swap(sn);
            if (!ent.has_custom_orm) ent.orm.swap(sorm);
            if (!ent.has_custom_emissive) ent.emissive.swap(sem);
        }
        loaded_++;
        auto [ins, _] = cache_.emplace(hash, std::move(ent));
        return &ins->second;
    }
    ent.missing = true;
    cache_.emplace(hash, std::move(ent));
    return nullptr;
}

const TexEntry* TexPack::resolve_vdp1(const v1_cmd_t& cmd, const uint8_t* vram, const uint8_t* cram,
                                      uint16_t cram_mode, uint32_t stage, bool pack_to_atlas,
                                      PbrMaterial& out_mat, uint64_t& out_hash) {
    out_hash = 0;
    out_mat = PbrMaterial{};

    // Per-frame fast cache keyed by (srca, lut/colr, w, h, color_mode) so repeated sprites
    // in the same frame skip redundant VRAM decoding!
    const uint64_t fkey = ((uint64_t)(cmd.srca & 0x7FFFFu)) |
                          ((uint64_t)((cmd.color_mode == 1 ? cmd.lut : cmd.colr) & 0x7FFFFu) << 19) |
                          ((uint64_t)(cmd.w & 0x3FFu) << 38) |
                          ((uint64_t)(cmd.h & 0x1FFu) << 48) |
                          ((uint64_t)(cmd.color_mode & 0x7u) << 57);
    auto fit = frame_cache_.find(fkey);
    if (fit != frame_cache_.end()) {
        out_hash = fit->second.hash;
        out_mat = fit->second.mat;
        return fit->second.ent;
    }

    int w = 0, h = 0;
    if (!decode_vdp1_sprite(cmd, vram, cram, cram_mode, decode_scratch_, w, h)) {
        out_mat = classify_vdp1_material(cmd, nullptr, 0, 0);
        frame_cache_.emplace(fkey, FrameFastHit{0, out_mat, nullptr});
        return nullptr;
    }

    load_manifest();
    const uint64_t hash = hash_vdp1_sprite(cmd, decode_scratch_.data(), w, h);
    out_hash = hash;

    auto it = cache_.find(hash);
    if (it != cache_.end()) {
        out_mat = it->second.mat;
        if (!dump_dir.empty()) {
            maybe_dump(hash, decode_scratch_.data(), w, h, cmd.color_mode, cmd.srca, cmd.lut, stage, out_mat.surface);
        }
        if (pack_to_atlas && !it->second.missing && it->second.atlas_w == 0) {
            atlas_.configure_tier(tex_tier);
            atlas_.pack(it->second);
        }
        const TexEntry* res = it->second.missing ? nullptr : &it->second;
        frame_cache_.emplace(fkey, FrameFastHit{hash, out_mat, res});
        return res;
    }

    PbrMaterial mat = auto_pbr ? classify_vdp1_material(cmd, decode_scratch_.data(), w, h) : PbrMaterial{};
    auto mit = manifest_.find(hash);
    if (mit != manifest_.end()) mat = mit->second;
    out_mat = mat;

    if (!dump_dir.empty()) {
        maybe_dump(hash, decode_scratch_.data(), w, h, cmd.color_mode, cmd.srca, cmd.lut, stage, mat.surface);
    }

    TexEntry ent;
    ent.mat = mat;
    if (enabled && try_load_pbr_files(hash, ent)) {
        if (!ent.has_custom_normal || !ent.has_custom_orm || !ent.has_custom_emissive) {
            std::vector<uint32_t> sn, sorm, sem;
            synthesize_procedural_pbr(ent.rgba.data(), ent.w, ent.h, ent.mat, sn, sorm, sem);
            if (!ent.has_custom_normal) ent.normal.swap(sn);
            if (!ent.has_custom_orm) ent.orm.swap(sorm);
            if (!ent.has_custom_emissive) ent.emissive.swap(sem);
        }
        loaded_++;
        if (pack_to_atlas) {
            atlas_.configure_tier(tex_tier);
            atlas_.pack(ent);
        }
        auto [ins, _] = cache_.emplace(hash, std::move(ent));
        frame_cache_.emplace(fkey, FrameFastHit{hash, out_mat, &ins->second});
        return &ins->second;
    }

    ent.missing = true;
    cache_.emplace(hash, std::move(ent));
    frame_cache_.emplace(fkey, FrameFastHit{hash, out_mat, nullptr});
    return nullptr;
}

void TexPack::maybe_dump(uint64_t hash, const uint32_t* px, int w, int h,
                         uint32_t color_mode, uint32_t srca, uint32_t lut,
                         uint32_t stage, uint32_t surface) {
    if (dump_dir.empty() || !px || w <= 0 || h <= 0) return;
    if (dumped_.count(hash)) return;
    dumped_[hash] = true;

    std::error_code ec;
    fs::create_directories(dump_dir, ec);
    char name[32];
    std::snprintf(name, sizeof name, "%016llx.png", (unsigned long long)hash);
    const fs::path p = fs::path(dump_dir) / name;
    fh_image_save_png(p.string().c_str(), (const uint8_t*)px, w, h);

    const fs::path mp = fs::path(dump_dir) / "manifest.csv";
    const bool need_hdr = !manifest_csv_header_ && !fs::exists(mp, ec);
    if (FILE* f = std::fopen(mp.string().c_str(), "a")) {
        if (need_hdr) {
            std::fprintf(f, "hash,width,height,color_mode,srca_hex,lut_hex,stage,surface\n");
            manifest_csv_header_ = true;
        }
        std::fprintf(f, "%016llx,%d,%d,%u,0x%05x,0x%05x,%u,%s\n",
                     (unsigned long long)hash, w, h, color_mode, srca, lut, stage, surface_name(surface));
        std::fclose(f);
    }
}

void TexPack::clear() {
    cache_.clear();
    manifest_.clear();
    dumped_.clear();
    frame_cache_.clear();
    manifest_loaded_ = false;
    manifest_csv_header_ = false;
    loaded_ = 0;
    atlas_.clear();
}
