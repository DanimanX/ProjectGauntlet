#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

extern "C" {
#include "vdp1_raster.h"
}

// Surface classification for Re:Frame PBR & Ray Tracing material response.
enum RfSurfaceType : uint32_t {
    RF_SURF_DEFAULT   = 0,
    RF_SURF_HULL      = 1,   // Metallic ships, bosses, armor plates
    RF_SURF_ENERGY    = 2,   // Lasers, Over Weapon, CRAW beams, thrusters
    RF_SURF_EXPLOSION = 3,   // Fireballs, sparks, impacts
    RF_SURF_WATER     = 4,   // Reflective water / ocean / glass
    RF_SURF_GROUND    = 5,   // Terrain, cityscapes, matte structures
    RF_SURF_UI        = 6,   // HUD, text, score, gauges (unlit / crisp)
};

struct PbrMaterial {
    float roughness = 0.45f;
    float metallic = 0.15f;
    float emissive_strength = 0.0f;
    float emissive_r = 1.0f, emissive_g = 1.0f, emissive_b = 1.0f;
    uint32_t surface = RF_SURF_DEFAULT;
    bool has_override = false;
};

struct TexEntry {
    int w = 0, h = 0;
    std::vector<uint32_t> rgba;       // Albedo RGBA8 (0xAABBGGRR)
    std::vector<uint32_t> normal;     // Tangent-space Normal RGBA8 (optional / synthesized)
    std::vector<uint32_t> orm;        // R=AO, G=Roughness, B=Metallic, A=255
    std::vector<uint32_t> emissive;   // Emissive RGB8 + A=strength scale
    PbrMaterial mat;
    bool has_custom_albedo = false;
    bool has_custom_normal = false;
    bool has_custom_orm = false;
    bool has_custom_emissive = false;
    bool missing = false;
    // GPU atlas placement (in atlas texels; w==0 means not packed)
    uint16_t atlas_x = 0, atlas_y = 0, atlas_w = 0, atlas_h = 0;
};

// 2D shelf-packed RGBA8 PBR texture atlas (albedo, normal, ORM, emissive) for GPU sampling.
struct PbrAtlas {
    static constexpr int kSize = 1024;
    std::vector<uint32_t> albedo;
    std::vector<uint32_t> normal;
    std::vector<uint32_t> orm;
    std::vector<uint32_t> emissive;
    int cur_x = 1, cur_y = 1, row_h = 0;
    uint64_t generation = 0;
    bool initialized = false;

    void init();
    void clear();
    // Packs an entry into the atlas (downsampling if > 256px to preserve atlas budget).
    bool pack(TexEntry& ent);
};

// HD PBR texture pack manager & per-primitive VDP1/VDP2 sprite dumper.
// - Hashes decoded VDP1 sprites / VDP2 tiles by FNV-1a 64-bit over dimensions + RGBA pixels.
// - Loads PBR replacement sets from pack_dir:
//     <hash>.png or <hash>_albedo.png
//     <hash>_normal.png, <hash>_roughness.png, <hash>_metallic.png, <hash>_emissive.png
// - Parses optional pack_dir/materials.ini for per-hash PBR overrides.
// - Synthesizes procedural Sobel normal maps and heuristic PBR materials when custom maps are absent.
class TexPack {
public:
    bool enabled = false;
    bool auto_pbr = true;
    std::string pack_dir = "textures";
    std::string dump_dir;             // non-empty = dump unique VDP1 sprites as RGBA PNG + manifest.csv

    static uint64_t hash_rgba(const uint32_t* px, int w, int h);
    static uint64_t hash_vdp1_sprite(const v1_cmd_t& cmd, const uint32_t* rgba, int w, int h);

    // Decode a textured VDP1 command from VRAM + VDP2 CRAM into RGBA8 (0xAABBGGRR).
    // Returns false if the command is not textured or has invalid dimensions.
    static bool decode_vdp1_sprite(const v1_cmd_t& cmd, const uint8_t* vram, const uint8_t* cram,
                                   uint16_t cram_mode, std::vector<uint32_t>& out_rgba, int& out_w, int& out_h);

    // Heuristic PBR material classifier from VDP1 command + decoded RGBA pixels.
    static PbrMaterial classify_vdp1_material(const v1_cmd_t& cmd, const uint32_t* rgba, int w, int h);

    // Synthesize procedural tangent-space normal map (Sobel), ORM, and emissive mask from albedo.
    static void synthesize_procedural_pbr(const uint32_t* albedo, int w, int h, const PbrMaterial& mat,
                                          std::vector<uint32_t>& out_normal,
                                          std::vector<uint32_t>& out_orm,
                                          std::vector<uint32_t>& out_emissive);

    // Load optional pack_dir/materials.ini (called lazily or on pack_dir change).
    void load_manifest();

    // Legacy / direct full-texture lookup by hash (returns nullptr if no custom albedo PNG).
    const TexEntry* lookup(uint64_t hash);

    // Per-primitive VDP1 PBR lookup: returns cached TexEntry (either custom HD PBR pack or
    // auto-synthesized PBR entry when pack_to_atlas is requested). Also dumps if dump_dir is set.
    const TexEntry* resolve_vdp1(const v1_cmd_t& cmd, const uint8_t* vram, const uint8_t* cram,
                                 uint16_t cram_mode, uint32_t stage, bool pack_to_atlas,
                                 PbrMaterial& out_mat, uint64_t& out_hash);

    // Dump an RGBA8 sprite as PNG (plus CSV manifest entry if metadata provided).
    void maybe_dump(uint64_t hash, const uint32_t* px, int w, int h,
                    uint32_t color_mode = 0, uint32_t srca = 0, uint32_t lut = 0,
                    uint32_t stage = 0, uint32_t surface = RF_SURF_DEFAULT);

    // Access the GPU-ready PBR texture atlas.
    const PbrAtlas& atlas() const { return atlas_; }
    PbrAtlas& atlas() { return atlas_; }

    void clear();
    size_t loaded_count() const { return loaded_; }
    size_t dumped_count() const { return dumped_.size(); }

    static const char* surface_name(uint32_t s);

private:
    bool try_load_pbr_files(uint64_t hash, TexEntry& ent);

    std::unordered_map<uint64_t, TexEntry> cache_;
    std::unordered_map<uint64_t, PbrMaterial> manifest_;
    std::unordered_map<uint64_t, bool> dumped_;
    bool manifest_loaded_ = false;
    bool manifest_csv_header_ = false;
    size_t loaded_ = 0;
    PbrAtlas atlas_;
};
