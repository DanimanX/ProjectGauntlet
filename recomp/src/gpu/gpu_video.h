// FireHearth / ProjectGauntlet recomp: the GPU renderer (SDL_GPU compute + Re:Frame 1080p/2K/4K PBR/RT/PT).
//
// Replays a frame's video log (src/machine/video_log.h) at scale N: VDP1 erases, CPU
// framebuffer writes and command-list draws go into two N x framebuffers kept on the GPU
// (shaders/vdp1_*.comp), and each picture is composed by the VDP2 shader into an RGBA8
// texture of (width * N) x (height * N). At N = 1 and render_mode = 0 (Original) the
// picture is the software reference's, bit for bit (tools/fhgpu --check).
//
// When render_mode >= 1 (1 = HD PBR, 2 = Ray Tracing, 3 = Path Tracing), the decoupled
// Re:Frame compute pipeline renders a Full-Res (Native / 1080p / 2K / 4K) G-Buffer with
// per-primitive 1080p/2K/4K PBR Atlas textures, traces RT/PT at adaptive resolution for
// locked 60+ FPS, denoises (SVGF-lite), and performs Joint-Bilateral Full-Res PBR Composite,
// Anamorphic Bloom & ACES Filmic Tonemapping.
#pragma once
#include <SDL3/SDL.h>
#include <cstdint>
#include <vector>
extern "C" {
#include "video_log.h"
}
#include "reframe_scene.h"

struct ReFrameConfig {
    int render_mode = 0;       // 0 = Original, 1 = HD PBR, 2 = Ray Tracing, 3 = Path Tracing
    int quality = 1;           // 0 = Low, 1 = Medium, 2 = High
    int tex_tier = 0;          // 0 = 1080p (2K atlas), 1 = 2K (4K atlas), 2 = 4K (4K atlas, 512px tiles)
    int output_res = 0;        // 0 = Native scale, 1 = 1080p, 2 = 2K (1440p), 3 = 4K (2160p)
    bool widescreen = false;   // false = 4:3 (1440x1080 / 1920x1440 / 2880x2160), true = 16:9 (1920x1080 / 2560x1440 / 3840x2160)
    bool auto_pbr = true;      // Heuristic PBR materials + procedural wave/metal normals
    float bloom = 0.50f;       // 0..1 emissive & highlight bloom strength
    float exposure = 1.0f;     // 0.5..2.0 exposure multiplier
    int compare_split = 0;     // 0 = off, >0 = pixel X split (left Original, right Next-Gen)
};

class GpuVideo {
public:
    GpuVideo() = default;
    ~GpuVideo() { shutdown(); }
    GpuVideo(const GpuVideo&) = delete;
    GpuVideo& operator=(const GpuVideo&) = delete;

    bool init(SDL_GPUDevice* dev, int scale);
    void shutdown();
    bool set_scale(int scale);
    int scale() const { return scale_; }
    void set_fmv_smooth(bool on) { fmv_smooth_ = on; }

    void set_reframe(const ReFrameConfig& cfg);
    const ReFrameConfig& reframe() const { return reframe_; }
    void set_tex_pack(TexPack* tp) { tex_pack_ = tp; }
    void set_telemetry(const RfTelemetryHints& hints) { hints_ = hints; }

    bool render(SDL_GPUCommandBuffer* cb, const video_log_t* log);
    bool render_reframe_image(SDL_GPUCommandBuffer* cb, const uint8_t* rgba, int w, int h);

    SDL_GPUTexture* post(SDL_GPUCommandBuffer* cb, int xbr_scale, int crt, int crt_w, int crt_h, int& w, int& h);

    bool reframe_supported() const { return reframe_supported_; }
    SDL_GPUTexture* output() const { return (reframe_active_ && rf_final_) ? rf_final_ : out_; }
    SDL_GPUTexture* original_output() const { return out_; }
    int out_w() const { return (reframe_active_ && rf_final_) ? rf_w_ : out_w_; }
    int out_h() const { return (reframe_active_ && rf_final_) ? rf_h_ : out_h_; }
    int rt_w() const { return rt_w_; }
    int rt_h() const { return rt_h_; }

    bool read_output(std::vector<uint32_t>& px);            // 0x00RRGGBB
    bool read_texture(SDL_GPUTexture* t, int w, int h, std::vector<uint32_t>& px);
    bool read_fb(int which, std::vector<uint16_t>& words);  // (512 N) x (256 N)

    double last_prep_ms = 0;
    size_t last_jobs = 0, last_tile_entries = 0;
    size_t last_rf_prims = 0, last_rf_lights = 0;

private:
    struct Buf { SDL_GPUBuffer* b = nullptr; uint32_t size = 0; };
    bool ensure(Buf& b, uint32_t bytes, SDL_GPUBufferUsageFlags usage);
    bool ensure_output(int w, int h);
    bool ensure_tex(SDL_GPUTexture*& t, int& tw, int& th, int w, int h,
                    SDL_GPUTextureFormat fmt = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
                    SDL_GPUTextureUsageFlags usage = SDL_GPU_TEXTUREUSAGE_SAMPLER |
                                                     SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_READ |
                                                     SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_WRITE);
    void compute_target_dims(int src_w, int src_h, int& dst_w, int& dst_h, int& rt_w, int& rt_h) const;
    bool ensure_reframe_targets(int full_w, int full_h, int rt_w, int rt_h);
    bool ensure_atlas_textures(SDL_GPUCommandBuffer* cb);
    bool run_reframe(SDL_GPUCommandBuffer* cb, const video_log_t* log, const vlog_v2_t* v2);
    SDL_GPUComputePipeline* make_pipeline(const uint8_t* code, size_t size, uint32_t samplers, uint32_t ro_textures,
                                          uint32_t ro_buffers, uint32_t rw_buffers, uint32_t rw_textures,
                                          uint32_t uniforms, uint32_t tx, uint32_t ty);

    SDL_GPUDevice* dev_ = nullptr;
    int scale_ = 1;
    int fb_h_ = V1_FB_H;
    bool fmv_smooth_ = true;
    bool ensure_fb_height(SDL_GPUCommandBuffer* cb, int need_h);
    SDL_GPUComputePipeline *p_prep_ = nullptr, *p_raster_ = nullptr, *p_erase_ = nullptr,
                           *p_cpufb_ = nullptr, *p_compose_ = nullptr, *p_xbr_ = nullptr, *p_crt_ = nullptr;
    SDL_GPUComputePipeline *p_rf_gbuf_ = nullptr, *p_rf_trace_ = nullptr,
                           *p_rf_denoise_ = nullptr, *p_rf_tonemap_ = nullptr;
    Buf fb_[2], vram1_, cmds_, jobs_, stops_, tiles_, tilejobs_, px_, v2vram_, cram_, regs_;
    Buf rf_prims_, rf_cells_, rf_indices_, rf_lights_;
    SDL_GPUTransferBuffer* up_ = nullptr;
    uint32_t up_size_ = 0;
    SDL_GPUTransferBuffer* rf_up_ = nullptr;
    uint32_t rf_up_size_ = 0;
    SDL_GPUTexture* out_ = nullptr;
    int out_w_ = 0, out_h_ = 0, tex_w_ = 0, tex_h_ = 0, lines_ = 224;
    SDL_GPUTexture *xbr_ = nullptr, *crt_ = nullptr;
    int xbr_w_ = 0, xbr_h_ = 0, crt_w_ = 0, crt_h_ = 0;

    // Re:Frame GPU targets: full-res (rf_w_ x rf_h_) + adaptive RT-res (rt_w_ x rt_h_)
    SDL_GPUTexture *gbuf_albedo_ = nullptr, *gbuf_normal_ = nullptr, *gbuf_meta_ = nullptr, *gbuf_emis_ = nullptr;
    SDL_GPUTexture *rf_rad_ = nullptr, *rf_denoised_ = nullptr, *rf_hist_[2] = {nullptr, nullptr};
    SDL_GPUTexture *rf_final_ = nullptr;
    int rf_w_ = 0, rf_h_ = 0;
    int rt_w_ = 0, rt_h_ = 0;
    int rf_hist_idx_ = 0;
    int rf_frame_idx_ = 0;

    // PBR Atlas textures (2048x2048 for 1080p, 4096x4096 for 2K/4K, or 4x4 dummy when empty)
    SDL_GPUTexture *atlas_alb_ = nullptr, *atlas_nrm_ = nullptr, *atlas_orm_ = nullptr, *atlas_emi_ = nullptr;
    SDL_GPUSampler* rf_sampler_ = nullptr;
    int atlas_dim_ = 0;
    uint64_t atlas_gen_ = 0;

    ReFrameConfig reframe_;
    bool reframe_supported_ = false;
    bool reframe_active_ = false;
    TexPack* tex_pack_ = nullptr;
    RfTelemetryHints hints_;
    ReFrameScene scene_;

    // per-frame CPU staging
    std::vector<v1_job_t> jobs_cpu_, scratch_;
    std::vector<uint32_t> tiles_cpu_, tilejobs_cpu_, counts_;
    struct RectFill { int32_t x0, y0, x1, y1; uint32_t value; };
    struct DrawInfo {
        uint32_t job_first, job_count, tile_first, tile_count;
        uint32_t fill_first, fill_count;
        bool need_prep;
        int fb_h;
    };
    std::vector<RectFill> fills_cpu_;
    std::vector<DrawInfo> draws_;
};
