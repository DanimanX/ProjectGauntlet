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

// HD PBR Texture Tier presets (controls atlas dimensions, max tile budget, and tier folder lookup)
enum RfTexTier : int {
    RF_TEX_1080P = 0,        // 2048x2048 4-layer PBR atlas (max 256px/sprite), textures_1080p/ -> textures/
    RF_TEX_2K    = 1,        // 4096x4096 4-layer PBR atlas (max 384px/sprite), textures_2k/    -> textures/
    RF_TEX_4K    = 2,        // 4096x4096 4-layer PBR atlas (max 512px/sprite), textures_4k/    -> textures/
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

// Dynamic 2D shelf-packed RGBA8 PBR texture atlas (2048x2048 for 1080p, 4096x4096 for 2K/4K).
struct PbrAtlas {
    int dim = 2048;
    int max_tile = 256;
    std::vector<uint32_t> albedo;
    std::vector<uint32_t> normal;
    std::vector<uint32_t> orm;
    std::vector<uint32_t> emissive;
    int cur_x = 1, cur_y = 1, row_h = 0;
    uint64_t generation = 0;
    bool initialized = false;

    void configure_tier(int tier);
    void init();
    void clear();
    bool pack(TexEntry& ent);
};

// HD PBR texture pack manager & per-primitive VDP1/VDP2 sprite dumper.
class TexPack {
public:
    bool enabled = false;
    bool auto_pbr = true;
    int tex_tier = RF_TEX_1080P;      // RF_TEX_1080P | RF_TEX_2K | RF_TEX_4K
    std::string pack_dir = "textures";
    std::string dump_dir;             // non-empty = dump unique VDP1 sprites as RGBA PNG + manifest.csv

    void set_tier(int tier);
    std::string active_pack_dir() const;

    static uint64_t hash_rgba(const uint32_t* px, int w, int h);
    static uint64_t hash_vdp1_sprite(const v1_cmd_t& cmd, const uint32_t* rgba, int w, int h);

    static bool decode_vdp1_sprite(const v1_cmd_t& cmd, const uint8_t* vram, const uint8_t* cram,
                                   uint16_t cram_mode, std::vector<uint32_t>& out_rgba, int& out_w, int& out_h);

    static PbrMaterial classify_vdp1_material(const v1_cmd_t& cmd, const uint32_t* rgba, int w, int h);

    static void synthesize_procedural_pbr(const uint32_t* albedo, int w, int h, const PbrMaterial& mat,
                                          std::vector<uint32_t>& out_normal,
                                          std::vector<uint32_t>& out_orm,
                                          std::vector<uint32_t>& out_emissive);

    void load_manifest();
    // Preload all HD PBR textures in active_pack_dir() into cache & GPU atlas once up front
    // (eliminates mid-gameplay 4K atlas re-uploads for locked 60+ FPS).
    void preload_pack();
    const TexEntry* lookup(uint64_t hash);

    // Begin a new frame (clears per-frame VRAM-address fast-cache to stay <0.2 ms/frame).
    void begin_frame();

    const TexEntry* resolve_vdp1(const v1_cmd_t& cmd, const uint8_t* vram, const uint8_t* cram,
                                 uint16_t cram_mode, uint32_t stage, bool pack_to_atlas,
                                 PbrMaterial& out_mat, uint64_t& out_hash);

    void maybe_dump(uint64_t hash, const uint32_t* px, int w, int h,
                    uint32_t color_mode = 0, uint32_t srca = 0, uint32_t lut = 0,
                    uint32_t stage = 0, uint32_t surface = RF_SURF_DEFAULT);

    const PbrAtlas& atlas() const { return atlas_; }
    PbrAtlas& atlas() { return atlas_; }

    void clear();
    size_t loaded_count() const { return loaded_; }
    size_t dumped_count() const { return dumped_.size(); }

    static const char* surface_name(uint32_t s);
    static const char* tier_name(int tier);

private:
    bool try_load_pbr_files(uint64_t hash, TexEntry& ent);

    struct FrameFastHit {
        uint64_t hash = 0;
        PbrMaterial mat;
        const TexEntry* ent = nullptr;
    };

    std::unordered_map<uint64_t, TexEntry> cache_;
    std::unordered_map<uint64_t, PbrMaterial> manifest_;
    std::unordered_map<uint64_t, bool> dumped_;
    std::unordered_map<uint64_t, FrameFastHit> frame_cache_;
    std::vector<uint32_t> decode_scratch_;
    bool manifest_loaded_ = false;
    bool manifest_csv_header_ = false;
    size_t loaded_ = 0;
    PbrAtlas atlas_;
};
