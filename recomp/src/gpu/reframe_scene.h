#pragma once
#include <cstdint>
#include <vector>

extern "C" {
#include "video_log.h"
}
#include "tex_pack.h"

// Re:Frame 2.5D/3D scene flags packed into RfPrim::flags (as uint32 bits or float bitmask)
enum RfPrimFlags : uint32_t {
    RF_FLAG_NONE       = 0u,
    RF_FLAG_UI         = 1u << 0,   // HUD / text overlay: keep crisp, unshadowed
    RF_FLAG_HAS_ATLAS  = 1u << 1,   // Has HD PBR texture packed in PbrAtlas
    RF_FLAG_QUAD_3D    = 1u << 2,   // Distorted 3D polygon quad
    RF_FLAG_EMISSIVE   = 1u << 3,   // Emits light into GI / bloom
    RF_FLAG_HALF_TRANS = 1u << 4,   // Half-transparent / additive energy effect
    RF_FLAG_FLAT_POLY  = 1u << 5,   // Untextured shaded polygon
};

// 96 bytes (6 x vec4), std430-compatible with GLSL shaders.
struct alignas(16) RfPrim {
    float v0x, v0y, v1x, v1y;           // A, B in normalized [0..1] screen coords
    float v2x, v2y, v3x, v3y;           // C, D in normalized [0..1] screen coords
    float z_depth, thickness, nx, ny;   // World Z [0.05..0.95] (smaller = nearer), slab thickness, normal XY
    float nz, roughness, metallic, emissive;
    float color_r, color_g, color_b;
    uint32_t flags;                     // RfPrimFlags
    float atlas_u0, atlas_v0, atlas_du, atlas_dv;
};
static_assert(sizeof(RfPrim) == 96, "RfPrim must be 96 bytes for std430 shader layout");

// 32 bytes (2 x vec4), std430-compatible.
struct alignas(16) RfLight {
    float x, y, z, radius;
    float r, g, b, intensity;
};
static_assert(sizeof(RfLight) == 32, "RfLight must be 32 bytes for std430 shader layout");

// Telemetry hints passed from the host into ReFrameScene without coupling to GameTelemetry header.
struct RfTelemetryHints {
    bool valid = false;
    uint32_t stage = 1;
    bool boss_phase = false;
    bool overweapon_active = false;
    float overweapon_energy = 0.0f;
    float weapon_flare = 0.0f;
    float hit_flare = 0.0f;
};

// Builds a per-frame GPU-ready 2.5D/3D scene (primitives, dynamic lights, 32x24 spatial tile grid)
// from Saturn VDP1 command lists, VDP2 state, TexPack PBR materials, and gameplay telemetry.
class ReFrameScene {
public:
    static constexpr int kGridW = 32;
    static constexpr int kGridH = 24;
    static constexpr int kMaxPrims = 2048;
    static constexpr int kMaxLights = 32;

    void extract(const video_log_t* log, int screen_w, int screen_h,
                 TexPack* tex_pack, bool auto_pbr, const RfTelemetryHints& hints);

    const std::vector<RfPrim>& prims() const { return prims_; }
    const std::vector<RfLight>& lights() const { return lights_; }
    const std::vector<uint32_t>& grid_cells() const { return grid_cells_; }   // 2 uints per cell: first, count
    const std::vector<uint32_t>& grid_indices() const { return grid_indices_; }

    // Stage-aware directional key light and ambient sky/ground colors
    float sun_dir[3] = {0.48f, -0.52f, 0.70f};
    float sun_color[3] = {1.0f, 0.94f, 0.86f};
    float sky_color[3] = {0.14f, 0.24f, 0.44f};
    float ground_color[3] = {0.08f, 0.12f, 0.22f};

private:
    std::vector<RfPrim> prims_;
    std::vector<RfLight> lights_;
    std::vector<uint32_t> grid_cells_;
    std::vector<uint32_t> grid_indices_;
    std::vector<uint32_t> cell_counts_;
};
