// FireHearth recomp: the GPU renderer (SDL_GPU compute).
//
// Replays a frame's video log (src/machine/video_log.h) at scale N: VDP1 erases, CPU
// framebuffer writes and command-list draws go into two N x framebuffers kept on the GPU
// (shaders/vdp1_*.comp), and each picture is composed by the VDP2 shader into an RGBA8
// texture of (width * N) x (height * N). At N = 1 the picture is the software reference's,
// bit for bit (tools/fhgpu --check).
#pragma once
#include <SDL3/SDL.h>
#include <cstdint>
#include <vector>
extern "C" {
#include "video_log.h"
}

class GpuVideo {
public:
    GpuVideo() = default;
    ~GpuVideo() { shutdown(); }
    GpuVideo(const GpuVideo&) = delete;
    GpuVideo& operator=(const GpuVideo&) = delete;

    // dev must accept SPIR-V. Returns false (with SDL_GetError) if the shaders cannot load.
    bool init(SDL_GPUDevice* dev, int scale);
    void shutdown();
    // Changes N. The framebuffers restart empty: re-attach the video log afterwards so
    // that the next frame re-seeds them from the machine's.
    bool set_scale(int scale);
    int scale() const { return scale_; }
    void set_fmv_smooth(bool on) { fmv_smooth_ = on; }

    // Records the frame's work into cb (the uploads happen here). Returns true if a
    // picture was composed; output() then holds it until the next composed frame.
    bool render(SDL_GPUCommandBuffer* cb, const video_log_t* log);

    // Post passes on the last composed picture, recorded into cb: xBR to xbr_scale x the
    // picture (0 = off; meant for pictures composed at N = 1), then the CRT look at
    // crt_w x crt_h (crt 0 = off, 1 = subtle, 2 = strong). Returns the texture to show and
    // its size; output() itself when both are off.
    SDL_GPUTexture* post(SDL_GPUCommandBuffer* cb, int xbr_scale, int crt, int crt_w, int crt_h, int& w, int& h);

    SDL_GPUTexture* output() const { return out_; }
    int out_w() const { return out_w_; }
    int out_h() const { return out_h_; }

    // Test helpers: synchronous downloads (submit and wait).
    bool read_output(std::vector<uint32_t>& px);            // 0x00RRGGBB
    bool read_texture(SDL_GPUTexture* t, int w, int h, std::vector<uint32_t>& px);
    bool read_fb(int which, std::vector<uint16_t>& words);  // (512 N) x (256 N)

    // CPU time of the last render() spent expanding and binning jobs, and their number.
    double last_prep_ms = 0;
    size_t last_jobs = 0, last_tile_entries = 0;

private:
    struct Buf { SDL_GPUBuffer* b = nullptr; uint32_t size = 0; };
    bool ensure(Buf& b, uint32_t bytes, SDL_GPUBufferUsageFlags usage);
    bool ensure_output(int w, int h);
    bool ensure_tex(SDL_GPUTexture*& t, int& tw, int& th, int w, int h);
    SDL_GPUComputePipeline* make_pipeline(const uint8_t* code, size_t size, uint32_t ro_textures, uint32_t ro_buffers,
                                          uint32_t rw_buffers, uint32_t rw_textures, uint32_t uniforms,
                                          uint32_t tx, uint32_t ty);

    SDL_GPUDevice* dev_ = nullptr;
    int scale_ = 1;
    int fb_h_ = V1_FB_H;
    bool fmv_smooth_ = true;
    bool ensure_fb_height(SDL_GPUCommandBuffer* cb, int need_h);
    SDL_GPUComputePipeline *p_prep_ = nullptr, *p_raster_ = nullptr, *p_erase_ = nullptr,
                           *p_cpufb_ = nullptr, *p_compose_ = nullptr, *p_xbr_ = nullptr, *p_crt_ = nullptr;
    Buf fb_[2], vram1_, cmds_, jobs_, stops_, tiles_, tilejobs_, px_, v2vram_, cram_, regs_;
    SDL_GPUTransferBuffer* up_ = nullptr;
    uint32_t up_size_ = 0;
    SDL_GPUTexture* out_ = nullptr;
    int out_w_ = 0, out_h_ = 0, tex_w_ = 0, tex_h_ = 0, lines_ = 224;
    SDL_GPUTexture *xbr_ = nullptr, *crt_ = nullptr;
    int xbr_w_ = 0, xbr_h_ = 0, crt_w_ = 0, crt_h_ = 0;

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
