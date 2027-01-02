// FireHearth recomp: the GPU renderer (see gpu_video.h).
#include "gpu_video.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>

#include "vdp1_cpufb_spv.h"
#include "vdp1_erase_spv.h"
#include "vdp1_prep_spv.h"
#include "vdp1_raster_spv.h"
#include "vdp2_compose_spv.h"
#include "xbr_spv.h"
#include "crt_spv.h"
#include "reframe_gbuffer_spv.h"
#include "reframe_trace_spv.h"
#include "reframe_denoise_spv.h"
#include "reframe_tonemap_spv.h"
#ifdef FH_HAVE_MSL
#include "vdp1_cpufb_msl.h"
#include "vdp1_erase_msl.h"
#include "vdp1_prep_msl.h"
#include "vdp1_raster_msl.h"
#include "vdp2_compose_msl.h"
#include "xbr_msl.h"
#include "crt_msl.h"
#include "reframe_gbuffer_msl.h"
#include "reframe_trace_msl.h"
#include "reframe_denoise_msl.h"
#include "reframe_tonemap_msl.h"
#endif

static_assert(sizeof(v1_cmd_t) == 60, "v1_cmd_t layout is read by vdp1_common.glsl");
static_assert(sizeof(v1_job_t) == 32, "v1_job_t layout is read by vdp1_common.glsl");

namespace {
constexpr uint32_t kVram = 0x80000, kTileW = 16, kTileH = 8;
constexpr SDL_GPUBufferUsageFlags kRO = SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_READ;
constexpr SDL_GPUBufferUsageFlags kRW = SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_READ | SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_WRITE;
uint32_t groups(uint32_t n, uint32_t g) { return (n + g - 1) / g; }
}

SDL_GPUComputePipeline* GpuVideo::make_pipeline(const uint8_t* code, size_t size, uint32_t samplers, uint32_t ro_textures,
                                                uint32_t ro_buffers, uint32_t rw_buffers, uint32_t rw_textures,
                                                uint32_t uniforms, uint32_t tx, uint32_t ty) {
    const SDL_GPUShaderFormat fmts = SDL_GetGPUShaderFormats(dev_);
    SDL_GPUComputePipelineCreateInfo ci{};
    ci.num_samplers = samplers;
    ci.num_readonly_storage_textures = ro_textures;
    ci.code = code;
    ci.code_size = size;
    ci.entrypoint = (fmts & SDL_GPU_SHADERFORMAT_MSL) && !(fmts & SDL_GPU_SHADERFORMAT_SPIRV) ? "main0" : "main";
    ci.format = (fmts & SDL_GPU_SHADERFORMAT_SPIRV) ? SDL_GPU_SHADERFORMAT_SPIRV : SDL_GPU_SHADERFORMAT_MSL;
    ci.num_readonly_storage_buffers = ro_buffers;
    ci.num_readwrite_storage_buffers = rw_buffers;
    ci.num_readwrite_storage_textures = rw_textures;
    ci.num_uniform_buffers = uniforms;
    ci.threadcount_x = tx;
    ci.threadcount_y = ty;
    ci.threadcount_z = 1;
    return SDL_CreateGPUComputePipeline(dev_, &ci);
}

bool GpuVideo::init(SDL_GPUDevice* dev, int scale) {
    dev_ = dev;
    reframe_supported_ = false;
    const SDL_GPUShaderFormat fmts = SDL_GetGPUShaderFormats(dev);
    const bool use_spv = (fmts & SDL_GPU_SHADERFORMAT_SPIRV) != 0;
#ifdef FH_HAVE_MSL
    const bool use_msl = !use_spv && ((fmts & SDL_GPU_SHADERFORMAT_MSL) != 0);
#else
    const bool use_msl = false;
#endif
    if (!use_spv && !use_msl) {
        SDL_SetError("GPU device does not accept any embedded shader format (SPIR-V / MSL)");
        return false;
    }
    // Verify required RGBA8 compute storage texture support (safe fallback on older mobile GPUs).
    const SDL_GPUTextureUsageFlags kCoreTexUsage =
        SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_READ | SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_WRITE;
    if (!SDL_GPUTextureSupportsFormat(dev_, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTURETYPE_2D, kCoreTexUsage)) {
        SDL_SetError("GPU device does not support RGBA8 compute storage textures");
        return false;
    }
#ifdef FH_HAVE_MSL
#define FH_SH(name) (use_spv ? name##_spv : name##_msl), (use_spv ? sizeof name##_spv : sizeof name##_msl)
#else
#define FH_SH(name) name##_spv, sizeof name##_spv
#endif
    p_prep_    = make_pipeline(FH_SH(vdp1_prep),    0, 0, 3, 1, 0, 1, 64, 1);
    p_raster_  = make_pipeline(FH_SH(vdp1_raster),  0, 0, 6, 1, 0, 1, 16, 8);
    p_erase_   = make_pipeline(FH_SH(vdp1_erase),   0, 0, 0, 1, 0, 1, 16, 16);
    p_cpufb_   = make_pipeline(FH_SH(vdp1_cpufb),   0, 0, 1, 1, 0, 1, 64, 1);
    p_compose_ = make_pipeline(FH_SH(vdp2_compose), 0, 0, 4, 0, 1, 1, 64, 1);
    p_xbr_     = make_pipeline(FH_SH(xbr),          0, 1, 0, 0, 1, 1, 16, 16);
    p_crt_     = make_pipeline(FH_SH(crt),          0, 1, 0, 0, 1, 1, 16, 16);
    if (!p_prep_ || !p_raster_ || !p_erase_ || !p_cpufb_ || !p_compose_ || !p_xbr_ || !p_crt_) {
#undef FH_SH
        return false;
    }

    // Re:Frame PBR / RT / PT pipelines use sampled textures (<=4 storage images per stage,
    // strictly within the Vulkan 1.0 guaranteed minimum for Adreno & Dimensity Mali/Immortalis).
    const SDL_GPUTextureUsageFlags kHdrTexUsage =
        SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_WRITE;
    const bool hdr_ok = SDL_GPUTextureSupportsFormat(
        dev_, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, SDL_GPU_TEXTURETYPE_2D, kHdrTexUsage);
    if (hdr_ok) {
        SDL_GPUSamplerCreateInfo sci{};
        sci.min_filter = SDL_GPU_FILTER_NEAREST;
        sci.mag_filter = SDL_GPU_FILTER_NEAREST;
        sci.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
        sci.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        sci.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        sci.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        rf_sampler_ = SDL_CreateGPUSampler(dev_, &sci);
#ifdef FH_HAVE_MSL
#define FH_SH(name) (use_spv ? name##_spv : name##_msl), (use_spv ? sizeof name##_spv : sizeof name##_msl)
#else
#define FH_SH(name) name##_spv, sizeof name##_spv
#endif
        if (rf_sampler_) {
            p_rf_gbuf_    = make_pipeline(FH_SH(reframe_gbuffer), 5, 0, 4, 0, 4, 1, 8, 8);
            p_rf_trace_   = make_pipeline(FH_SH(reframe_trace),   5, 0, 4, 0, 1, 1, 8, 8);
            p_rf_denoise_ = make_pipeline(FH_SH(reframe_denoise), 4, 0, 0, 0, 2, 1, 8, 8);
            p_rf_tonemap_ = make_pipeline(FH_SH(reframe_tonemap), 6, 0, 0, 0, 1, 1, 8, 8);
        }
#undef FH_SH
        reframe_supported_ = (rf_sampler_ && p_rf_gbuf_ && p_rf_trace_ && p_rf_denoise_ && p_rf_tonemap_);
    }
    if (!reframe_supported_) {
        std::fprintf(stderr, "Re:Frame GPU pipelines unavailable on this device (%s); Original GPU mode active\n",
                     hdr_ok ? SDL_GetError() : "RGBA16F compute storage unsupported");
    }
    return set_scale(scale);
}

void GpuVideo::shutdown() {
    if (!dev_) return;
    SDL_WaitForGPUIdle(dev_);
    for (SDL_GPUComputePipeline* p : {p_prep_, p_raster_, p_erase_, p_cpufb_, p_compose_, p_xbr_, p_crt_,
                                      p_rf_gbuf_, p_rf_trace_, p_rf_denoise_, p_rf_tonemap_})
        if (p) SDL_ReleaseGPUComputePipeline(dev_, p);
    p_prep_ = p_raster_ = p_erase_ = p_cpufb_ = p_compose_ = p_xbr_ = p_crt_ = nullptr;
    p_rf_gbuf_ = p_rf_trace_ = p_rf_denoise_ = p_rf_tonemap_ = nullptr;
    if (rf_sampler_) { SDL_ReleaseGPUSampler(dev_, rf_sampler_); rf_sampler_ = nullptr; }
    reframe_supported_ = false;
    reframe_active_ = false;
    for (SDL_GPUTexture* t : {xbr_, crt_, gbuf_albedo_, gbuf_normal_, gbuf_meta_, gbuf_emis_,
                              rf_rad_, rf_denoised_, rf_hist_[0], rf_hist_[1], rf_final_,
                              atlas_alb_, atlas_nrm_, atlas_orm_, atlas_emi_})
        if (t) SDL_ReleaseGPUTexture(dev_, t);
    xbr_ = crt_ = gbuf_albedo_ = gbuf_normal_ = gbuf_meta_ = gbuf_emis_ = nullptr;
    rf_rad_ = rf_denoised_ = rf_hist_[0] = rf_hist_[1] = rf_final_ = nullptr;
    atlas_alb_ = atlas_nrm_ = atlas_orm_ = atlas_emi_ = nullptr;
    rf_w_ = rf_h_ = rt_w_ = rt_h_ = atlas_dim_ = 0;
    atlas_gen_ = 0;
    for (Buf* b : {&fb_[0], &fb_[1], &vram1_, &cmds_, &jobs_, &stops_, &tiles_, &tilejobs_, &px_,
                   &v2vram_, &cram_, &regs_, &rf_prims_, &rf_cells_, &rf_indices_, &rf_lights_})
        if (b->b) { SDL_ReleaseGPUBuffer(dev_, b->b); *b = Buf{}; }
    if (up_) { SDL_ReleaseGPUTransferBuffer(dev_, up_); up_ = nullptr; up_size_ = 0; }
    if (rf_up_) { SDL_ReleaseGPUTransferBuffer(dev_, rf_up_); rf_up_ = nullptr; rf_up_size_ = 0; }
    if (out_) { SDL_ReleaseGPUTexture(dev_, out_); out_ = nullptr; }
    dev_ = nullptr;
}

bool GpuVideo::ensure(Buf& b, uint32_t bytes, SDL_GPUBufferUsageFlags usage) {
    bytes = std::max<uint32_t>(bytes, 16);
    if (b.b && b.size >= bytes) return true;
    if (b.b) SDL_ReleaseGPUBuffer(dev_, b.b);
    uint32_t size = b.size ? b.size : 4096;
    while (size < bytes) size *= 2;
    SDL_GPUBufferCreateInfo ci{};
    ci.usage = usage;
    ci.size = size;
    b.b = SDL_CreateGPUBuffer(dev_, &ci);
    b.size = b.b ? size : 0;
    return b.b != nullptr;
}

bool GpuVideo::set_scale(int scale) {
    scale_ = std::clamp(scale, 1, 8);
    fb_h_ = V1_FB_H;
    for (Buf& b : fb_) {
        if (b.b) { SDL_ReleaseGPUBuffer(dev_, b.b); b = Buf{}; }
        if (!ensure(b, (uint32_t)(V1_FB_W * scale_ * fb_h_ * scale_) * 4u, kRW)) return false;
    }
    // Clear both framebuffers (buffer contents start undefined).
    SDL_GPUCommandBuffer* cb = SDL_AcquireGPUCommandBuffer(dev_);
    if (!cb) return false;
    for (Buf& b : fb_) {
        SDL_GPUStorageBufferReadWriteBinding rw{};
        rw.buffer = b.b;
        SDL_GPUComputePass* pass = SDL_BeginGPUComputePass(cb, nullptr, 0, &rw, 1);
        SDL_BindGPUComputePipeline(pass, p_erase_);
        struct { int32_t x0, y0, x1, y1; uint32_t value, scale, p0, p1; } u{0, 0, V1_FB_W * scale_, fb_h_ * scale_, 0, (uint32_t)scale_, 0, 0};
        SDL_PushGPUComputeUniformData(cb, 0, &u, sizeof u);
        SDL_DispatchGPUCompute(pass, groups((uint32_t)u.x1, 16), groups((uint32_t)u.y1, 16), 1);
        SDL_EndGPUComputePass(pass);
    }
    return SDL_SubmitGPUCommandBuffer(cb);
}

bool GpuVideo::ensure_fb_height(SDL_GPUCommandBuffer* cb, int need_h) {
    if (need_h <= fb_h_) return true;
    const int old_h = fb_h_;
    const uint32_t old_bytes = (uint32_t)(V1_FB_W * scale_ * old_h * scale_) * 4u;
    const uint32_t new_bytes = (uint32_t)(V1_FB_W * scale_ * need_h * scale_) * 4u;
    for (Buf& b : fb_) {
        SDL_GPUBufferCreateInfo ci{};
        ci.usage = kRW;
        ci.size = new_bytes;
        SDL_GPUBuffer* nb = SDL_CreateGPUBuffer(dev_, &ci);
        if (!nb) return false;
        if (b.b) {
            SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cb);
            SDL_GPUBufferLocation src{b.b, 0};
            SDL_GPUBufferLocation dst{nb, 0};
            SDL_CopyGPUBufferToBuffer(cp, &src, &dst, old_bytes, false);
            SDL_EndGPUCopyPass(cp);
            SDL_ReleaseGPUBuffer(dev_, b.b);
        }
        b.b = nb;
        b.size = new_bytes;
        SDL_GPUStorageBufferReadWriteBinding rw{};
        rw.buffer = b.b;
        SDL_GPUComputePass* pass = SDL_BeginGPUComputePass(cb, nullptr, 0, &rw, 1);
        SDL_BindGPUComputePipeline(pass, p_erase_);
        struct { int32_t x0, y0, x1, y1; uint32_t value, scale, p0, p1; } u{
            0, old_h * scale_, V1_FB_W * scale_, need_h * scale_, 0, (uint32_t)scale_, 0, 0};
        SDL_PushGPUComputeUniformData(cb, 0, &u, sizeof u);
        SDL_DispatchGPUCompute(pass, groups((uint32_t)u.x1, 16), groups((uint32_t)(u.y1 - u.y0), 16), 1);
        SDL_EndGPUComputePass(pass);
    }
    fb_h_ = need_h;
    return true;
}

bool GpuVideo::ensure_tex(SDL_GPUTexture*& t, int& tw, int& th, int w, int h,
                          SDL_GPUTextureFormat fmt, SDL_GPUTextureUsageFlags usage) {
    if (t && tw == w && th == h) return true;
    if (t) SDL_ReleaseGPUTexture(dev_, t);
    SDL_GPUTextureCreateInfo ci{};
    ci.type = SDL_GPU_TEXTURETYPE_2D;
    ci.format = fmt;
    ci.usage = usage;
    ci.width = (Uint32)w;
    ci.height = (Uint32)h;
    ci.layer_count_or_depth = 1;
    ci.num_levels = 1;
    t = SDL_CreateGPUTexture(dev_, &ci);
    tw = t ? w : 0;
    th = t ? h : 0;
    return t != nullptr;
}

void GpuVideo::set_reframe(const ReFrameConfig& cfg) {
    if (cfg.render_mode != reframe_.render_mode || cfg.output_res != reframe_.output_res) {
        rf_frame_idx_ = 0;
    }
    reframe_ = cfg;
    reframe_.render_mode = std::clamp(reframe_.render_mode, 0, 3);
    reframe_.quality = std::clamp(reframe_.quality, 0, 2);
    reframe_.tex_tier = std::clamp(reframe_.tex_tier, 0, 2);
    reframe_.output_res = std::clamp(reframe_.output_res, 0, 3);
    reframe_.bloom = std::clamp(reframe_.bloom, 0.0f, 1.5f);
    reframe_.exposure = std::clamp(reframe_.exposure, 0.25f, 3.0f);
    if (tex_pack_) tex_pack_->set_tier(reframe_.tex_tier);
}

void GpuVideo::compute_target_dims(int src_w, int src_h, int& dst_w, int& dst_h, int& rt_w, int& rt_h) const {
    if (reframe_.output_res == 1) {
        dst_h = 1080;
        dst_w = reframe_.widescreen ? 1920 : 1440;
    } else if (reframe_.output_res == 2) {
        dst_h = 1440;
        dst_w = reframe_.widescreen ? 2560 : 1920;
    } else if (reframe_.output_res == 3) {
        dst_h = 2160;
        dst_w = reframe_.widescreen ? 3840 : 2880;
    } else {
        dst_w = src_w;
        dst_h = src_h;
    }
    // Adaptive RT/PT resolution cap so 1080p, 2K, AND 4K all sustain >= 60 FPS on GPU!
    const int max_rt_h = (reframe_.quality == 0) ? 360 : ((reframe_.quality == 1) ? 480 : 540);
    if (dst_h <= max_rt_h) {
        rt_w = dst_w;
        rt_h = dst_h;
    } else {
        rt_h = max_rt_h;
        rt_w = std::max(16, (dst_w * rt_h / dst_h) & ~1);
    }
}

bool GpuVideo::ensure_reframe_targets(int full_w, int full_h, int rt_w, int rt_h) {
    if (rf_w_ == full_w && rf_h_ == full_h && rt_w_ == rt_w && rt_h_ == rt_h && rf_final_) return true;
    int tw = 0, th = 0;
    const SDL_GPUTextureUsageFlags kRfTexUsage =
        SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_WRITE;
    const SDL_GPUTextureUsageFlags kOutTexUsage =
        SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_READ | SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_WRITE;
    auto mk_full = [&](SDL_GPUTexture*& t, SDL_GPUTextureFormat fmt, SDL_GPUTextureUsageFlags usage) {
        tw = rf_w_; th = rf_h_;
        return ensure_tex(t, tw, th, full_w, full_h, fmt, usage);
    };
    auto mk_rt = [&](SDL_GPUTexture*& t, SDL_GPUTextureFormat fmt) {
        tw = rt_w_; th = rt_h_;
        return ensure_tex(t, tw, th, rt_w, rt_h, fmt, kRfTexUsage);
    };
    const SDL_GPUTextureFormat hdr = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
    const SDL_GPUTextureFormat ldr = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    // Full-res G-Buffer uses rgba8 for Albedo+Normal (50% less 4K bandwidth!) and rgba16f for Meta+Emissive
    if (!mk_full(gbuf_albedo_, ldr, kRfTexUsage) || !mk_full(gbuf_normal_, ldr, kRfTexUsage) ||
        !mk_full(gbuf_meta_, hdr, kRfTexUsage) || !mk_full(gbuf_emis_, hdr, kRfTexUsage) ||
        !mk_full(rf_final_, ldr, kOutTexUsage) ||
        !mk_rt(rf_rad_, hdr) || !mk_rt(rf_denoised_, hdr) ||
        !mk_rt(rf_hist_[0], hdr) || !mk_rt(rf_hist_[1], hdr)) {
        return false;
    }
    rf_w_ = full_w;
    rf_h_ = full_h;
    rt_w_ = rt_w;
    rt_h_ = rt_h;
    rf_frame_idx_ = 0;
    return true;
}

bool GpuVideo::ensure_atlas_textures(SDL_GPUCommandBuffer* cb) {
    const bool have_atlas = tex_pack_ && tex_pack_->atlas().initialized;
    const int need_dim = have_atlas ? tex_pack_->atlas().dim : 4;
    const uint64_t want_gen = have_atlas ? tex_pack_->atlas().generation : 1ull;
    if (atlas_alb_ && atlas_dim_ == need_dim && atlas_gen_ == want_gen) return true;

    int tw = atlas_dim_, th = atlas_dim_;
    // Sampled-only atlas textures allow AFBC/UBWC hardware compression on Adreno & Dimensity Mali/Immortalis.
    auto mk = [&](SDL_GPUTexture*& t) {
        tw = atlas_dim_; th = atlas_dim_;
        return ensure_tex(t, tw, th, need_dim, need_dim, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
                          SDL_GPU_TEXTUREUSAGE_SAMPLER);
    };
    if (!mk(atlas_alb_) || !mk(atlas_nrm_) || !mk(atlas_orm_) || !mk(atlas_emi_)) return false;
    atlas_dim_ = need_dim;

    // Upload each atlas layer cleanly (avoids giant 256MB single staging buffer at 4096x4096)
    const uint32_t layer_bytes = (uint32_t)need_dim * (uint32_t)need_dim * 4u;
    SDL_GPUTransferBufferCreateInfo ti{};
    ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    ti.size = layer_bytes;
    SDL_GPUTransferBuffer* tb = SDL_CreateGPUTransferBuffer(dev_, &ti);
    if (!tb) return false;

    SDL_GPUTexture* dsts[4] = {atlas_alb_, atlas_nrm_, atlas_orm_, atlas_emi_};
    const uint32_t* srcs[4] = {nullptr, nullptr, nullptr, nullptr};
    if (have_atlas) {
        const PbrAtlas& a = tex_pack_->atlas();
        srcs[0] = a.albedo.data();
        srcs[1] = a.normal.data();
        srcs[2] = a.orm.data();
        srcs[3] = a.emissive.data();
    }
    const uint32_t fallbacks[4] = {0xFF808080u, 0xFFFF8080u, 0xFF2673FFu, 0x00000000u};

    for (int i = 0; i < 4; i++) {
        uint8_t* m = (uint8_t*)SDL_MapGPUTransferBuffer(dev_, tb, true);
        if (!m) { SDL_ReleaseGPUTransferBuffer(dev_, tb); return false; }
        if (srcs[i]) {
            std::memcpy(m, srcs[i], layer_bytes);
        } else {
            uint32_t* p = (uint32_t*)m;
            for (int k = 0; k < need_dim * need_dim; k++) p[k] = fallbacks[i];
        }
        SDL_UnmapGPUTransferBuffer(dev_, tb);
        SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cb);
        SDL_GPUTextureTransferInfo tsrc{tb, 0, (Uint32)need_dim, (Uint32)need_dim};
        SDL_GPUTextureRegion tdst{};
        tdst.texture = dsts[i];
        tdst.w = (Uint32)need_dim;
        tdst.h = (Uint32)need_dim;
        tdst.d = 1;
        SDL_UploadToGPUTexture(cp, &tsrc, &tdst, true);
        SDL_EndGPUCopyPass(cp);
    }
    SDL_ReleaseGPUTransferBuffer(dev_, tb);
    atlas_gen_ = want_gen;
    return true;
}

bool GpuVideo::run_reframe(SDL_GPUCommandBuffer* cb, const video_log_t* log, const vlog_v2_t* v2) {
    if (!reframe_supported_) return false;
    int full_w = out_w_, full_h = out_h_, rt_w = out_w_, rt_h = out_h_;
    compute_target_dims(out_w_, out_h_, full_w, full_h, rt_w, rt_h);
    if (!ensure_reframe_targets(full_w, full_h, rt_w, rt_h)) return false;

    if (tex_pack_) {
        tex_pack_->set_tier(reframe_.tex_tier);
        if (tex_pack_->enabled && !tex_pack_->atlas().initialized) {
            tex_pack_->preload_pack();
        }
    }
    scene_.extract(log, v2->width, v2->height, tex_pack_, reframe_.auto_pbr, hints_);
    last_rf_prims = scene_.prims().size();
    last_rf_lights = scene_.lights().size();

    if (!ensure_atlas_textures(cb)) return false;

    const uint32_t sz_prims = std::max<uint32_t>(16u, (uint32_t)(scene_.prims().size() * sizeof(RfPrim)));
    const uint32_t sz_cells = std::max<uint32_t>(16u, (uint32_t)(scene_.grid_cells().size() * sizeof(uint32_t)));
    const uint32_t sz_idx   = std::max<uint32_t>(16u, (uint32_t)(scene_.grid_indices().size() * sizeof(uint32_t)));
    const uint32_t sz_lights = std::max<uint32_t>(16u, (uint32_t)(scene_.lights().size() * sizeof(RfLight)));
    if (!ensure(rf_prims_, sz_prims, kRO) || !ensure(rf_cells_, sz_cells, kRO) ||
        !ensure(rf_indices_, sz_idx, kRO) || !ensure(rf_lights_, sz_lights, kRO)) {
        return false;
    }

    const uint32_t total = sz_prims + sz_cells + sz_idx + sz_lights;
    if (!rf_up_ || rf_up_size_ < total) {
        if (rf_up_) SDL_ReleaseGPUTransferBuffer(dev_, rf_up_);
        SDL_GPUTransferBufferCreateInfo ti{};
        ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        ti.size = rf_up_size_ = std::max(total, rf_up_size_ * 2u);
        rf_up_ = SDL_CreateGPUTransferBuffer(dev_, &ti);
        if (!rf_up_) { rf_up_size_ = 0; return false; }
    }
    uint8_t* m = (uint8_t*)SDL_MapGPUTransferBuffer(dev_, rf_up_, true);
    if (!m) return false;
    std::memset(m, 0, total);
    uint32_t o = 0;
    if (!scene_.prims().empty()) std::memcpy(m + o, scene_.prims().data(), scene_.prims().size() * sizeof(RfPrim));
    o += sz_prims;
    if (!scene_.grid_cells().empty()) std::memcpy(m + o, scene_.grid_cells().data(), scene_.grid_cells().size() * sizeof(uint32_t));
    o += sz_cells;
    if (!scene_.grid_indices().empty()) std::memcpy(m + o, scene_.grid_indices().data(), scene_.grid_indices().size() * sizeof(uint32_t));
    o += sz_idx;
    if (!scene_.lights().empty()) std::memcpy(m + o, scene_.lights().data(), scene_.lights().size() * sizeof(RfLight));
    SDL_UnmapGPUTransferBuffer(dev_, rf_up_);

    SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cb);
    uint32_t off = 0;
    auto put = [&](Buf& b, uint32_t sz) {
        SDL_GPUTransferBufferLocation src{rf_up_, off};
        SDL_GPUBufferRegion dst{b.b, 0, sz};
        SDL_UploadToGPUBuffer(cp, &src, &dst, true);
        off += sz;
    };
    put(rf_prims_, sz_prims);
    put(rf_cells_, sz_cells);
    put(rf_indices_, sz_idx);
    put(rf_lights_, sz_lights);
    SDL_EndGPUCopyPass(cp);

    const uint32_t full_gx = groups((uint32_t)full_w, 8), full_gy = groups((uint32_t)full_h, 8);
    const uint32_t rt_gx = groups((uint32_t)rt_w, 8), rt_gy = groups((uint32_t)rt_h, 8);
    rf_frame_idx_++;

    // Pass 1: Full-Res (1080p/2K/4K) G-Buffer & Per-Primitive HD PBR Atlas Sampling
    {
        SDL_GPUStorageTextureReadWriteBinding rw[4] = {};
        rw[0].texture = gbuf_albedo_; rw[0].cycle = true;
        rw[1].texture = gbuf_normal_; rw[1].cycle = true;
        rw[2].texture = gbuf_meta_;   rw[2].cycle = true;
        rw[3].texture = gbuf_emis_;   rw[3].cycle = true;
        SDL_GPUComputePass* pass = SDL_BeginGPUComputePass(cb, rw, 4, nullptr, 0);
        SDL_BindGPUComputePipeline(pass, p_rf_gbuf_);
        SDL_GPUTextureSamplerBinding samp[5] = {
            {out_, rf_sampler_}, {atlas_alb_, rf_sampler_}, {atlas_nrm_, rf_sampler_},
            {atlas_orm_, rf_sampler_}, {atlas_emi_, rf_sampler_}
        };
        SDL_BindGPUComputeSamplers(pass, 0, samp, 5);
        SDL_GPUBuffer* ro_buf[4] = {rf_prims_.b, rf_cells_.b, rf_indices_.b, fb_[v2->display_fb & 1].b};
        SDL_BindGPUComputeStorageBuffers(pass, 0, ro_buf, 4);
        const bool have_atlas = tex_pack_ && tex_pack_->atlas().initialized;
        const int32_t active_stage = hints_.valid ? (int32_t)hints_.stage : 0;
        struct {
            int32_t w, h, src_w, src_h;
            int32_t nprims, auto_pbr, atlas_sz, frame_idx;
            int32_t vdp1_scale, fb_h, stage, pad0;
        } u{
            full_w, full_h, out_w_, out_h_,
            (int32_t)scene_.prims().size(), reframe_.auto_pbr ? 1 : 0,
            have_atlas ? tex_pack_->atlas().dim : 0, rf_frame_idx_,
            scale_, fb_h_, active_stage, 0
        };
        SDL_PushGPUComputeUniformData(cb, 0, &u, sizeof u);
        SDL_DispatchGPUCompute(pass, full_gx, full_gy, 1);
        SDL_EndGPUComputePass(pass);
    }

    // Pass 2: Adaptive-Res RT/PT Lighting (Soft Shadows + Ocean/Hull Reflections + 1-2 Bounce GI)
    {
        SDL_GPUStorageTextureReadWriteBinding rw{};
        rw.texture = rf_rad_;
        rw.cycle = true;
        SDL_GPUComputePass* pass = SDL_BeginGPUComputePass(cb, &rw, 1, nullptr, 0);
        SDL_BindGPUComputePipeline(pass, p_rf_trace_);
        SDL_GPUTextureSamplerBinding samp[5] = {
            {gbuf_albedo_, rf_sampler_}, {gbuf_normal_, rf_sampler_},
            {gbuf_meta_, rf_sampler_}, {gbuf_emis_, rf_sampler_}, {out_, rf_sampler_}
        };
        SDL_BindGPUComputeSamplers(pass, 0, samp, 5);
        SDL_GPUBuffer* ro_buf[4] = {rf_prims_.b, rf_cells_.b, rf_indices_.b, rf_lights_.b};
        SDL_BindGPUComputeStorageBuffers(pass, 0, ro_buf, 4);
        struct {
            int32_t rt_w, rt_h, full_w, full_h;
            int32_t mode, quality, nprims, nlights;
            int32_t frame_idx, src_w, src_h, pad0;
            float sun_dir[4], sun_col[4], sky_col[4], gnd_col[4];
        } u{
            rt_w, rt_h, full_w, full_h,
            reframe_.render_mode, reframe_.quality, (int32_t)scene_.prims().size(), (int32_t)scene_.lights().size(),
            rf_frame_idx_, out_w_, out_h_, 0,
            {scene_.sun_dir[0], scene_.sun_dir[1], scene_.sun_dir[2], reframe_.quality >= 2 ? 0.14f : 0.10f},
            {scene_.sun_color[0], scene_.sun_color[1], scene_.sun_color[2], 1.45f},
            {scene_.sky_color[0], scene_.sky_color[1], scene_.sky_color[2], 0.95f},
            {scene_.ground_color[0], scene_.ground_color[1], scene_.ground_color[2], 1.0f}
        };
        SDL_PushGPUComputeUniformData(cb, 0, &u, sizeof u);
        SDL_DispatchGPUCompute(pass, rt_gx, rt_gy, 1);
        SDL_EndGPUComputePass(pass);
    }

    // Pass 3: Adaptive-Res SVGF-lite Temporal + 5x5 À-Trous Denoiser
    {
        SDL_GPUTexture* hist_in = rf_hist_[rf_hist_idx_ & 1];
        SDL_GPUTexture* hist_out = rf_hist_[(rf_hist_idx_ + 1) & 1];
        rf_hist_idx_ ^= 1;

        SDL_GPUStorageTextureReadWriteBinding rw[2] = {};
        rw[0].texture = rf_denoised_; rw[0].cycle = true;
        rw[1].texture = hist_out;     rw[1].cycle = true;
        SDL_GPUComputePass* pass = SDL_BeginGPUComputePass(cb, rw, 2, nullptr, 0);
        SDL_BindGPUComputePipeline(pass, p_rf_denoise_);
        SDL_GPUTextureSamplerBinding samp[4] = {
            {rf_rad_, rf_sampler_}, {hist_in, rf_sampler_},
            {gbuf_normal_, rf_sampler_}, {gbuf_meta_, rf_sampler_}
        };
        SDL_BindGPUComputeSamplers(pass, 0, samp, 4);
        struct {
            int32_t rt_w, rt_h, full_w, full_h;
            int32_t frame_idx, mode, p0, p1;
            float temporal_alpha, spatial_strength, p2, p3;
        } u{
            rt_w, rt_h, full_w, full_h,
            rf_frame_idx_, reframe_.render_mode, 0, 0,
            reframe_.render_mode >= 3 ? 0.30f : 0.45f,
            reframe_.render_mode >= 3 ? 1.15f : 0.75f,
            0.0f, 0.0f
        };
        SDL_PushGPUComputeUniformData(cb, 0, &u, sizeof u);
        SDL_DispatchGPUCompute(pass, rt_gx, rt_gy, 1);
        SDL_EndGPUComputePass(pass);
    }

    // Pass 4: Full-Res (1080p/2K/4K) Joint-Bilateral PBR Composite + Anamorphic Bloom + ACES Tonemap
    {
        SDL_GPUStorageTextureReadWriteBinding rw{};
        rw.texture = rf_final_;
        rw.cycle = true;
        SDL_GPUComputePass* pass = SDL_BeginGPUComputePass(cb, &rw, 1, nullptr, 0);
        SDL_BindGPUComputePipeline(pass, p_rf_tonemap_);
        SDL_GPUTextureSamplerBinding samp[6] = {
            {rf_denoised_, rf_sampler_}, {gbuf_albedo_, rf_sampler_}, {gbuf_normal_, rf_sampler_},
            {gbuf_meta_, rf_sampler_}, {gbuf_emis_, rf_sampler_}, {out_, rf_sampler_}
        };
        SDL_BindGPUComputeSamplers(pass, 0, samp, 6);
        struct {
            int32_t w, h, rt_w, rt_h;
            int32_t src_w, src_h, compare_split, mode;
            float bloom, exposure, p0, p1;
            float sun_dir[4], sun_col[4], sky_col[4], gnd_col[4];
        } u{
            full_w, full_h, rt_w, rt_h,
            out_w_, out_h_, reframe_.compare_split, reframe_.render_mode,
            reframe_.bloom, reframe_.exposure, 0.0f, 0.0f,
            {scene_.sun_dir[0], scene_.sun_dir[1], scene_.sun_dir[2], 0.12f},
            {scene_.sun_color[0], scene_.sun_color[1], scene_.sun_color[2], 1.45f},
            {scene_.sky_color[0], scene_.sky_color[1], scene_.sky_color[2], 0.95f},
            {scene_.ground_color[0], scene_.ground_color[1], scene_.ground_color[2], 1.0f}
        };
        SDL_PushGPUComputeUniformData(cb, 0, &u, sizeof u);
        SDL_DispatchGPUCompute(pass, full_gx, full_gy, 1);
        SDL_EndGPUComputePass(pass);
    }
    return true;
}

bool GpuVideo::ensure_output(int w, int h) {
    out_w_ = w;
    out_h_ = h;
    return ensure_tex(out_, tex_w_, tex_h_, w, h);
}

SDL_GPUTexture* GpuVideo::post(SDL_GPUCommandBuffer* cb, int xbr_scale, int crt, int crt_w, int crt_h, int& w, int& h) {
    SDL_GPUTexture* cur = output();
    w = out_w();
    h = out_h();
    if (!cur) return nullptr;
    auto pass = [&](SDL_GPUComputePipeline* p, SDL_GPUTexture* dst, const void* u, size_t usize, int dw, int dh) {
        SDL_GPUStorageTextureReadWriteBinding tw{};
        tw.texture = dst;
        tw.cycle = true;
        SDL_GPUComputePass* cp = SDL_BeginGPUComputePass(cb, &tw, 1, nullptr, 0);
        SDL_BindGPUComputePipeline(cp, p);
        SDL_BindGPUComputeStorageTextures(cp, 0, &cur, 1);
        SDL_PushGPUComputeUniformData(cb, 0, u, (Uint32)usize);
        SDL_DispatchGPUCompute(cp, groups((uint32_t)dw, 16), groups((uint32_t)dh, 16), 1);
        SDL_EndGPUComputePass(cp);
    };
    if (xbr_scale > 1) {
        const int dw = out_w_ * xbr_scale, dh = out_h_ * xbr_scale;
        if (ensure_tex(xbr_, xbr_w_, xbr_h_, dw, dh)) {
            struct { int32_t sw, sh, dw, dh; } u{out_w_, out_h_, dw, dh};
            pass(p_xbr_, xbr_, &u, sizeof u, dw, dh);
            cur = xbr_; w = dw; h = dh;
        }
    }
    if (crt > 0 && crt_w > 0 && crt_h > 0 && ensure_tex(crt_, crt_w_, crt_h_, crt_w, crt_h)) {
        struct { int32_t sw, sh, dw, dh, lines, pad; float scan, mask; } u{
            w, h, crt_w, crt_h, lines_, 0, crt >= 2 ? 0.85f : 0.5f, crt >= 2 ? 0.35f : 0.15f};
        pass(p_crt_, crt_, &u, sizeof u, crt_w, crt_h);
        cur = crt_; w = crt_w; h = crt_h;
    }
    return cur;
}

bool GpuVideo::render(SDL_GPUCommandBuffer* cb, const video_log_t* log) {
    const auto t0 = std::chrono::steady_clock::now();
    const int N = scale_;
    const int tiles_x = (int)groups((uint32_t)(V1_FB_W * N), kTileW);

    // Check if any event requires 512-line FBCR.DIE height and grow GPU framebuffers on demand.
    for (int e = 0; e < log->nev; e++) {
        const vlog_event_t& ev = log->ev[e];
        if ((ev.type == VE_ERASE || ev.type == VE_DRAW) && ev.die) {
            if (!ensure_fb_height(cb, V1_FB_H_MAX)) return false;
            break;
        }
        if (ev.type == VE_COMPOSE && log->v2[ev.snap].vdp1_die) {
            if (!ensure_fb_height(cb, V1_FB_H_MAX)) return false;
            break;
        }
    }

    // 1. Expand every draw into jobs at N and bin them into 16x8 tiles with exact per-tile-row
    // X intervals (eliminating bounding-box bloat on diagonal 3D quads).
    jobs_cpu_.clear();
    tiles_cpu_.clear();
    tilejobs_cpu_.clear();
    fills_cpu_.clear();
    draws_.clear();
    int last_compose = -1;
    for (int e = 0; e < log->nev; e++) {
        const vlog_event_t& ev = log->ev[e];
        if (ev.type == VE_COMPOSE) last_compose = e;
        if (ev.type != VE_DRAW) continue;
        const int ev_fb_h = ev.die ? V1_FB_H_MAX : V1_FB_H;
        const int tiles_y = (int)groups((uint32_t)(ev_fb_h * N), kTileH);
        DrawInfo di{(uint32_t)jobs_cpu_.size(), 0, (uint32_t)tiles_cpu_.size() / 3, 0,
                    (uint32_t)fills_cpu_.size(), 0, false, ev_fb_h};
        bool leading = true;
        for (uint32_t c = 0; c < ev.count; c++) {
            const v1_cmd_t* cmd = &log->cmd[ev.first + c];
            // Fast path: leading untextured flat axis-aligned quad (e.g. Thunder Force V's HUD
            // and 480i full-screen clear polygons) executes via p_erase_ with zero tile jobs.
            if (leading && cmd->kind == V1K_QUAD && !cmd->textured && !cmd->gouraud &&
                (cmd->ccalc & 3) == 0 && !(cmd->cmd_mode & 0x8100) && ((cmd->cmd_mode & 0x600) != 0x600)) {
                const bool axis_std = (cmd->y[0] == cmd->y[1] && cmd->y[2] == cmd->y[3] && cmd->x[0] == cmd->x[3] && cmd->x[1] == cmd->x[2]);
                const bool axis_rot = (cmd->x[0] == cmd->x[1] && cmd->x[2] == cmd->x[3] && cmd->y[0] == cmd->y[3] && cmd->y[1] == cmd->y[2]);
                if (axis_std || axis_rot) {
                    int xmin = std::min({cmd->x[0], cmd->x[1], cmd->x[2], cmd->x[3]});
                    int xmax = std::max({cmd->x[0], cmd->x[1], cmd->x[2], cmd->x[3]});
                    int ymin = std::min({cmd->y[0], cmd->y[1], cmd->y[2], cmd->y[3]});
                    int ymax = std::max({cmd->y[0], cmd->y[1], cmd->y[2], cmd->y[3]});
                    if (xmin < xmax && ymin < ymax && (xmax - xmin) <= 2048 && (ymax - ymin) <= 2048) {
                        int fx0 = std::max(0, xmin * N);
                        int fy0 = std::max(0, ymin * N);
                        int fx1 = std::min({V1_FB_W * N, (cmd->sys_clip_x + 1) * N, (xmax + 1) * N});
                        int fy1 = std::min({ev_fb_h * N, (cmd->sys_clip_y + 1) * N, (ymax + 1) * N});
                        if (cmd->cmd_mode & 0x400) {
                            fx0 = std::max(fx0, cmd->uclip_x0 * N);
                            fy0 = std::max(fy0, cmd->uclip_y0 * N);
                            fx1 = std::min(fx1, (cmd->uclip_x1 + 1) * N);
                            fy1 = std::min(fy1, (cmd->uclip_y1 + 1) * N);
                        }
                        if (fx0 < fx1 && fy0 < fy1) fills_cpu_.push_back({fx0, fy0, fx1, fy1, (uint32_t)cmd->colr});
                        continue;
                    }
                }
            }
            leading = false;
            if (cmd->textured && !(cmd->cmd_mode & 0x80)) di.need_prep = true;
            int k;
            if (scratch_.size() < 4096) scratch_.resize(4096);
            while ((k = v1_cmd_jobs(cmd, (uint16_t)c, N, scratch_.data(), (int)scratch_.size())) < 0)
                scratch_.resize(scratch_.size() * 2);
            jobs_cpu_.insert(jobs_cpu_.end(), scratch_.begin(), scratch_.begin() + k);
        }
        di.fill_count = (uint32_t)fills_cpu_.size() - di.fill_first;
        di.job_count = (uint32_t)jobs_cpu_.size() - di.job_first;
        if (!di.job_count) { draws_.push_back(di); continue; }
        counts_.assign((size_t)tiles_x * tiles_y, 0);
        // Bin each job into only the 16x8 tiles its line actually crosses.
        auto visit_tiles = [&](const v1_job_t& j, auto&& fn) {
            const v1_cmd_t* cmd = &log->cmd[ev.first + j.cmd];
            int cx0 = std::max(0, std::min(j.x0, j.x1));
            int cy0 = std::max(0, std::min(j.y0, j.y1));
            int cx1 = std::min({std::max(j.x0, j.x1), V1_FB_W * N - 1, (cmd->sys_clip_x + 1) * N - 1});
            int cy1 = std::min({std::max(j.y0, j.y1), ev_fb_h * N - 1, (cmd->sys_clip_y + 1) * N - 1});
            if (cx0 > cx1 || cy0 > cy1) return;
            const int ty0 = cy0 / (int)kTileH, ty1 = cy1 / (int)kTileH;
            const int dx = j.x1 - j.x0, dy = j.y1 - j.y0;
            if (dy == 0 || ty0 == ty1 || dx == 0) {
                const int tx0 = cx0 / (int)kTileW, tx1 = cx1 / (int)kTileW;
                for (int ty = ty0; ty <= ty1; ty++)
                    for (int tx = tx0; tx <= tx1; tx++) fn(tx, ty);
                return;
            }
            const int adx = std::abs(dx), ady = std::abs(dy);
            const int pad = adx / ady + 2;
            for (int ty = ty0; ty <= ty1; ty++) {
                const int ry0 = std::max(cy0, ty * (int)kTileH);
                const int ry1 = std::min(cy1, ty * (int)kTileH + (int)kTileH - 1);
                const int xa = j.x0 + (int)((int64_t)dx * (ry0 - j.y0) / dy);
                const int xb = j.x0 + (int)((int64_t)dx * (ry1 - j.y0) / dy);
                const int rx0 = std::max(cx0, std::min(xa, xb) - pad);
                const int rx1 = std::min(cx1, std::max(xa, xb) + pad);
                if (rx0 > rx1) continue;
                const int tx0 = rx0 / (int)kTileW, tx1 = rx1 / (int)kTileW;
                for (int tx = tx0; tx <= tx1; tx++) fn(tx, ty);
            }
        };
        for (uint32_t k = di.job_first; k < di.job_first + di.job_count; k++) {
            visit_tiles(jobs_cpu_[k], [&](int tx, int ty) { counts_[(size_t)ty * tiles_x + tx]++; });
        }
        // active tiles: tx | (ty << 16), first, count; counts_ becomes the fill cursor
        const uint32_t base = (uint32_t)tilejobs_cpu_.size();
        uint32_t total = 0;
        for (int ty = 0; ty < tiles_y; ty++)
            for (int tx = 0; tx < tiles_x; tx++) {
                uint32_t& c = counts_[(size_t)ty * tiles_x + tx];
                if (!c) continue;
                tiles_cpu_.push_back((uint32_t)tx | (uint32_t)ty << 16);
                tiles_cpu_.push_back(base + total);
                tiles_cpu_.push_back(c);
                const uint32_t n = c;
                c = base + total;
                total += n;
            }
        tilejobs_cpu_.resize(base + total);
        for (uint32_t k = di.job_first; k < di.job_first + di.job_count; k++) {
            visit_tiles(jobs_cpu_[k], [&](int tx, int ty) { tilejobs_cpu_[counts_[(size_t)ty * tiles_x + tx]++] = k; });
        }
        di.tile_count = (uint32_t)tiles_cpu_.size() / 3 - di.tile_first;
        draws_.push_back(di);
    }
    last_jobs = jobs_cpu_.size();
    last_tile_entries = tilejobs_cpu_.size();

    // 2. One upload for everything the frame needs.
    const vlog_v2_t* v2 = last_compose >= 0 ? &log->v2[log->ev[last_compose].snap] : nullptr;
    const uint32_t sz_vram = (uint32_t)log->nvram * kVram, sz_cmds = log->ncmd * (uint32_t)sizeof(v1_cmd_t);
    const uint32_t sz_jobs = (uint32_t)(jobs_cpu_.size() * sizeof(v1_job_t)), sz_tiles = (uint32_t)(tiles_cpu_.size() * 4);
    const uint32_t sz_tj = (uint32_t)(tilejobs_cpu_.size() * 4), sz_px = log->npx * 4u;
    const uint32_t sz_regs = v2 ? (uint32_t)(v2->reg_lines * 0x90 * 2) : 0;
    const uint32_t sz_v2 = v2 ? kVram + 0x1000 + sz_regs : 0;
    const uint32_t total = sz_vram + sz_cmds + sz_jobs + sz_tiles + sz_tj + sz_px + sz_v2;
    if (!ensure(vram1_, sz_vram, kRO) || !ensure(cmds_, sz_cmds, kRO) || !ensure(jobs_, sz_jobs, kRO) ||
        !ensure(stops_, (uint32_t)jobs_cpu_.size() * 4u, kRW) || !ensure(tiles_, sz_tiles, kRO) ||
        !ensure(tilejobs_, sz_tj, kRO) || !ensure(px_, sz_px, kRO) || !ensure(v2vram_, kVram, kRO) ||
        !ensure(cram_, 0x1000, kRO) || !ensure(regs_, 256 * 0x90 * 2, kRO))
        return false;
    if (total) {
        if (!up_ || up_size_ < total) {
            if (up_) SDL_ReleaseGPUTransferBuffer(dev_, up_);
            SDL_GPUTransferBufferCreateInfo ti{};
            ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
            ti.size = up_size_ = std::max(total, up_size_ * 2);
            up_ = SDL_CreateGPUTransferBuffer(dev_, &ti);
            if (!up_) { up_size_ = 0; return false; }
        }
        uint8_t* m = (uint8_t*)SDL_MapGPUTransferBuffer(dev_, up_, true);
        if (!m) return false;
        uint32_t o = 0;
        for (int i = 0; i < log->nvram; i++, o += kVram) std::memcpy(m + o, log->vram[i], kVram);
        std::memcpy(m + o, log->cmd, sz_cmds); o += sz_cmds;
        std::memcpy(m + o, jobs_cpu_.data(), sz_jobs); o += sz_jobs;
        std::memcpy(m + o, tiles_cpu_.data(), sz_tiles); o += sz_tiles;
        std::memcpy(m + o, tilejobs_cpu_.data(), sz_tj); o += sz_tj;
        std::memcpy(m + o, log->px, sz_px); o += sz_px;
        if (v2) {
            std::memcpy(m + o, v2->vram, kVram); o += kVram;
            std::memcpy(m + o, v2->cram, 0x1000); o += 0x1000;
            std::memcpy(m + o, v2->regs, sz_regs); o += sz_regs;
        }
        SDL_UnmapGPUTransferBuffer(dev_, up_);
        SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cb);
        uint32_t off = 0;
        auto put = [&](Buf& b, uint32_t size) {
            if (!size) return;
            SDL_GPUTransferBufferLocation src{up_, off};
            SDL_GPUBufferRegion dst{b.b, 0, size};
            SDL_UploadToGPUBuffer(cp, &src, &dst, true);
            off += size;
        };
        put(vram1_, sz_vram); put(cmds_, sz_cmds); put(jobs_, sz_jobs); put(tiles_, sz_tiles);
        put(tilejobs_, sz_tj); put(px_, sz_px);
        if (v2) { put(v2vram_, kVram); put(cram_, 0x1000); put(regs_, sz_regs); }
        SDL_EndGPUCopyPass(cp);
    }
    const auto t1 = std::chrono::steady_clock::now();
    last_prep_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    // 3. The events, in order.
    size_t draw_no = 0;
    bool composed = false;
    for (int e = 0; e < log->nev; e++) {
        const vlog_event_t& ev = log->ev[e];
        SDL_GPUStorageBufferReadWriteBinding rw{};
        rw.buffer = fb_[ev.fb & 1].b;
        switch (ev.type) {
        case VE_ERASE: {
            const int max_y = (ev.die ? V1_FB_H_MAX : V1_FB_H) - 1;
            const int x1 = std::min(ev.x1, V1_FB_W), y1 = std::min(ev.y1, max_y);
            struct { int32_t x0, y0, x1, y1; uint32_t value, scale, p0, p1; } u{
                ev.x0 * N, ev.y0 * N, x1 * N, (y1 + 1) * N, ev.value, (uint32_t)N, 0, 0};
            if (u.x1 <= u.x0 || u.y1 <= u.y0) break;
            SDL_GPUComputePass* pass = SDL_BeginGPUComputePass(cb, nullptr, 0, &rw, 1);
            SDL_BindGPUComputePipeline(pass, p_erase_);
            SDL_PushGPUComputeUniformData(cb, 0, &u, sizeof u);
            SDL_DispatchGPUCompute(pass, groups((uint32_t)(u.x1 - u.x0), 16), groups((uint32_t)(u.y1 - u.y0), 16), 1);
            SDL_EndGPUComputePass(pass);
            break;
        }
        case VE_CPUFB: {
            if (!ev.count) break;
            SDL_GPUComputePass* pass = SDL_BeginGPUComputePass(cb, nullptr, 0, &rw, 1);
            SDL_BindGPUComputePipeline(pass, p_cpufb_);
            SDL_BindGPUComputeStorageBuffers(pass, 0, &px_.b, 1);
            struct { uint32_t first, count, scale, pad; } u{ev.first, ev.count, (uint32_t)N, 0};
            SDL_PushGPUComputeUniformData(cb, 0, &u, sizeof u);
            SDL_DispatchGPUCompute(pass, groups(ev.count, 64), 1, 1);
            SDL_EndGPUComputePass(pass);
            break;
        }
        case VE_DRAW: {
            const DrawInfo& di = draws_[draw_no++];
            for (uint32_t fi = 0; fi < di.fill_count; fi++) {
                const RectFill& rf = fills_cpu_[di.fill_first + fi];
                struct { int32_t x0, y0, x1, y1; uint32_t value, scale, p0, p1; } u{
                    rf.x0, rf.y0, rf.x1, rf.y1, rf.value, (uint32_t)N, 0, 0};
                SDL_GPUComputePass* pass = SDL_BeginGPUComputePass(cb, nullptr, 0, &rw, 1);
                SDL_BindGPUComputePipeline(pass, p_erase_);
                SDL_PushGPUComputeUniformData(cb, 0, &u, sizeof u);
                SDL_DispatchGPUCompute(pass, groups((uint32_t)(u.x1 - u.x0), 16), groups((uint32_t)(u.y1 - u.y0), 16), 1);
                SDL_EndGPUComputePass(pass);
            }
            if (!di.job_count || !di.tile_count) break;
            if (di.need_prep) {   // end-code stops (skipped when all sprites have ECD=1)
                struct { uint32_t a, b, cmd_base, vram_base; } u{di.job_first, di.job_count, ev.first, (uint32_t)ev.snap * kVram};
                SDL_GPUStorageBufferReadWriteBinding sw{};
                sw.buffer = stops_.b;
                SDL_GPUComputePass* pass = SDL_BeginGPUComputePass(cb, nullptr, 0, &sw, 1);
                SDL_BindGPUComputePipeline(pass, p_prep_);
                SDL_GPUBuffer* ro[3] = {vram1_.b, cmds_.b, jobs_.b};
                SDL_BindGPUComputeStorageBuffers(pass, 0, ro, 3);
                SDL_PushGPUComputeUniformData(cb, 0, &u, sizeof u);
                SDL_DispatchGPUCompute(pass, groups(di.job_count, 64), 1, 1);
                SDL_EndGPUComputePass(pass);
            }
            SDL_GPUComputePass* pass = SDL_BeginGPUComputePass(cb, nullptr, 0, &rw, 1);
            SDL_BindGPUComputePipeline(pass, p_raster_);
            SDL_GPUBuffer* ro[6] = {vram1_.b, cmds_.b, jobs_.b, stops_.b, tiles_.b, tilejobs_.b};
            SDL_BindGPUComputeStorageBuffers(pass, 0, ro, 6);
            struct { uint32_t tile_first, scale, cmd_base, vram_base, fmv, fb_h, p1, p2; } ur{
                di.tile_first, (uint32_t)N, ev.first, (uint32_t)ev.snap * kVram, fmv_smooth_ ? 1u : 0u, (uint32_t)di.fb_h, 0, 0};
            SDL_PushGPUComputeUniformData(cb, 0, &ur, sizeof ur);
            SDL_DispatchGPUCompute(pass, di.tile_count, 1, 1);
            SDL_EndGPUComputePass(pass);
            break;
        }
        case VE_COMPOSE: {
            if (e != last_compose || !v2) break;
            if (!ensure_output(v2->width * N, v2->height * N)) return false;
            lines_ = v2->height;
            SDL_GPUStorageTextureReadWriteBinding tw{};
            tw.texture = out_;
            tw.cycle = true;
            SDL_GPUComputePass* pass = SDL_BeginGPUComputePass(cb, &tw, 1, nullptr, 0);
            SDL_BindGPUComputePipeline(pass, p_compose_);
            SDL_GPUBuffer* ro[4] = {v2vram_.b, cram_.b, regs_.b, fb_[v2->display_fb & 1].b};
            SDL_BindGPUComputeStorageBuffers(pass, 0, ro, 4);
            const int32_t v1_die_flags = (v2->vdp1_die ? 1 : 0) | ((reframe_.render_mode >= 1 && reframe_supported_) ? 2 : 0);
            struct { int32_t width, height, scale, disp_width, eight, fmv, dd_interlace, vdp1_die; } u{
                v2->width, v2->height, N, v2->disp_width, v2->eight, fmv_smooth_ ? 1 : 0, v2->dd_interlace, v1_die_flags};
            SDL_PushGPUComputeUniformData(cb, 0, &u, sizeof u);
            SDL_DispatchGPUCompute(pass, groups((uint32_t)out_w_, 64), (uint32_t)out_h_, 1);
            SDL_EndGPUComputePass(pass);
            composed = true;
            if (reframe_.render_mode >= 1) {
                reframe_active_ = run_reframe(cb, log, v2);
            } else {
                reframe_active_ = false;
                if (tex_pack_ && !tex_pack_->dump_dir.empty()) {
                    // Still dump unique VDP1 sprites when --dump-textures is active in Original mode
                    scene_.extract(log, v2->width, v2->height, tex_pack_, reframe_.auto_pbr, hints_);
                }
            }
            break;
        }
        default: break;
        }
    }
    return composed;
}

bool GpuVideo::read_output(std::vector<uint32_t>& px) { return read_texture(output(), out_w(), out_h(), px); }

bool GpuVideo::render_reframe_image(SDL_GPUCommandBuffer* cb, const uint8_t* rgba, int w, int h) {
    if (!rgba || w <= 0 || h <= 0) return false;
    if (!ensure_output(w, h)) return false;
    if (reframe_.render_mode >= 1 && !reframe_supported_) {
        reframe_active_ = false;
        return false;
    }
    int full_w = w, full_h = h, rt_w = w, rt_h = h;
    compute_target_dims(w, h, full_w, full_h, rt_w, rt_h);
    if (!ensure_reframe_targets(full_w, full_h, rt_w, rt_h)) return false;
    if (!ensure_atlas_textures(cb)) return false;

    // Upload RGBA8 source picture into out_
    const uint32_t img_bytes = (uint32_t)w * (uint32_t)h * 4u;
    SDL_GPUTransferBufferCreateInfo ti{};
    ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    ti.size = img_bytes;
    SDL_GPUTransferBuffer* tb = SDL_CreateGPUTransferBuffer(dev_, &ti);
    if (!tb) return false;
    uint8_t* dst_m = (uint8_t*)SDL_MapGPUTransferBuffer(dev_, tb, false);
    if (!dst_m) { SDL_ReleaseGPUTransferBuffer(dev_, tb); return false; }
    std::memcpy(dst_m, rgba, img_bytes);
    SDL_UnmapGPUTransferBuffer(dev_, tb);

    SDL_GPUCopyPass* cp0 = SDL_BeginGPUCopyPass(cb);
    SDL_GPUTextureTransferInfo tsrc{tb, 0, (Uint32)w, (Uint32)h};
    SDL_GPUTextureRegion tdst{};
    tdst.texture = out_;
    tdst.w = (Uint32)w; tdst.h = (Uint32)h; tdst.d = 1;
    SDL_UploadToGPUTexture(cp0, &tsrc, &tdst, true);
    SDL_EndGPUCopyPass(cp0);
    SDL_ReleaseGPUTransferBuffer(dev_, tb);

    if (reframe_.render_mode == 0) {
        reframe_active_ = false;
        return true;
    }

    // Analyze image into 32x24 grid cells to extract dynamic emissive lights & 3D foreground slabs
    constexpr int GW = ReFrameScene::kGridW, GH = ReFrameScene::kGridH;
    std::vector<RfPrim> prims;
    std::vector<RfLight> lights;
    std::vector<uint32_t> cells((size_t)GW * GH * 2u, 0u);
    std::vector<uint32_t> indices;

    // Also fill fb_[0] with non-zero so gbuffer treats extracted foreground prims as occupied
    const uint32_t fb_words = (uint32_t)(V1_FB_W * scale_ * fb_h_ * scale_);
    {
        SDL_GPUStorageBufferReadWriteBinding rw{};
        rw.buffer = fb_[0].b;
        SDL_GPUComputePass* ep = SDL_BeginGPUComputePass(cb, nullptr, 0, &rw, 1);
        SDL_BindGPUComputePipeline(ep, p_erase_);
        struct { int32_t x0, y0, x1, y1; uint32_t value, scale, p0, p1; } u{
            0, 0, V1_FB_W * scale_, fb_h_ * scale_, 0x8001u, (uint32_t)scale_, 0, 0};
        SDL_PushGPUComputeUniformData(cb, 0, &u, sizeof u);
        SDL_DispatchGPUCompute(ep, groups((uint32_t)u.x1, 16), groups((uint32_t)u.y1, 16), 1);
        SDL_EndGPUComputePass(ep);
    }
    (void)fb_words;

    for (int gy = 0; gy < GH; gy++) {
        const int y0 = gy * h / GH, y1 = std::max(y0 + 1, (gy + 1) * h / GH);
        for (int gx = 0; gx < GW; gx++) {
            const int x0 = gx * w / GW, x1 = std::max(x0 + 1, (gx + 1) * w / GW);
            float max_lum = 0, hot_r = 0, hot_g = 0, hot_b = 0;
            int cnt = 0, hot_cnt = 0;
            for (int y = y0; y < y1; y += 2) {
                for (int x = x0; x < x1; x += 2) {
                    const size_t i = ((size_t)y * w + x) * 4u;
                    const float r = rgba[i] * (1.0f / 255.0f);
                    const float g = rgba[i + 1] * (1.0f / 255.0f);
                    const float b = rgba[i + 2] * (1.0f / 255.0f);
                    const float lum = 0.2126f * r + 0.7152f * g + 0.0722f * b;
                    cnt++;
                    if (lum > max_lum) max_lum = lum;
                    if (lum > 0.72f) { hot_r += r; hot_g += g; hot_b += b; hot_cnt++; }
                }
            }
            if (cnt == 0) continue;
            const float fx0 = (float)gx / (float)GW, fy0 = (float)gy / (float)GH;
            const float fx1 = (float)(gx + 1) / (float)GW, fy1 = (float)(gy + 1) / (float)GH;
            const bool is_hud = (gy <= 2) || (gx <= 7 && gy <= 6);
            const bool is_hot = !is_hud && (hot_cnt > cnt / 5) && (max_lum > 0.80f);

            // Keep sky & ocean 100% seamless (no boxy grid quads); only emit UI strip & dynamic emissive light sources
            if (is_hud) {
                RfPrim p{};
                p.v0x = fx0; p.v0y = fy0; p.v1x = fx1; p.v1y = fy0;
                p.v2x = fx1; p.v2y = fy1; p.v3x = fx0; p.v3y = fy1;
                p.z_depth = 0.02f; p.thickness = 0.01f;
                p.nx = 0.0f; p.ny = 0.0f; p.nz = 1.0f;
                p.flags = RF_FLAG_UI;
                const uint32_t pi = (uint32_t)prims.size();
                prims.push_back(p);
                const size_t ci = (size_t)gy * GW + gx;
                cells[ci * 2u] = (uint32_t)indices.size();
                cells[ci * 2u + 1u] = 1u;
                indices.push_back(pi);
            } else if (is_hot && (int)lights.size() < ReFrameScene::kMaxLights) {
                const float cx = 0.5f * (fx0 + fx1), cy = 0.5f * (fy0 + fy1);
                const float cr = hot_r / hot_cnt, cg = hot_g / hot_cnt, cb = hot_b / hot_cnt;
                bool merged = false;
                for (RfLight& L : lights) {
                    const float d2 = (L.x - cx) * (L.x - cx) + (L.y - cy) * (L.y - cy);
                    if (d2 < 0.018f) {
                        L.intensity = std::min(3.2f, L.intensity + 0.35f);
                        L.r = std::max(L.r, cr);
                        L.g = std::max(L.g, cg);
                        L.b = std::max(L.b, cb);
                        merged = true;
                        break;
                    }
                }
                if (!merged) {
                    lights.push_back({cx, cy, 0.18f, 0.42f, cr, cg, cb, 1.55f});
                }
            }
        }
    }

    last_rf_prims = prims.size();
    last_rf_lights = lights.size();

    const uint32_t sz_prims = std::max<uint32_t>(16u, (uint32_t)(prims.size() * sizeof(RfPrim)));
    const uint32_t sz_cells = std::max<uint32_t>(16u, (uint32_t)(cells.size() * sizeof(uint32_t)));
    const uint32_t sz_idx   = std::max<uint32_t>(16u, (uint32_t)(indices.size() * sizeof(uint32_t)));
    const uint32_t sz_lights = std::max<uint32_t>(16u, (uint32_t)(lights.size() * sizeof(RfLight)));
    if (!ensure(rf_prims_, sz_prims, kRO) || !ensure(rf_cells_, sz_cells, kRO) ||
        !ensure(rf_indices_, sz_idx, kRO) || !ensure(rf_lights_, sz_lights, kRO)) return false;

    const uint32_t total = sz_prims + sz_cells + sz_idx + sz_lights;
    if (!rf_up_ || rf_up_size_ < total) {
        if (rf_up_) SDL_ReleaseGPUTransferBuffer(dev_, rf_up_);
        SDL_GPUTransferBufferCreateInfo uti{};
        uti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        uti.size = rf_up_size_ = std::max(total, rf_up_size_ * 2u);
        rf_up_ = SDL_CreateGPUTransferBuffer(dev_, &uti);
        if (!rf_up_) { rf_up_size_ = 0; return false; }
    }
    uint8_t* m = (uint8_t*)SDL_MapGPUTransferBuffer(dev_, rf_up_, true);
    if (!m) return false;
    std::memset(m, 0, total);
    uint32_t o = 0;
    if (!prims.empty()) std::memcpy(m + o, prims.data(), prims.size() * sizeof(RfPrim)); o += sz_prims;
    if (!cells.empty()) std::memcpy(m + o, cells.data(), cells.size() * sizeof(uint32_t)); o += sz_cells;
    if (!indices.empty()) std::memcpy(m + o, indices.data(), indices.size() * sizeof(uint32_t)); o += sz_idx;
    if (!lights.empty()) std::memcpy(m + o, lights.data(), lights.size() * sizeof(RfLight));
    SDL_UnmapGPUTransferBuffer(dev_, rf_up_);

    SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cb);
    uint32_t off = 0;
    auto put = [&](Buf& b, uint32_t sz) {
        SDL_GPUTransferBufferLocation src{rf_up_, off};
        SDL_GPUBufferRegion dst{b.b, 0, sz};
        SDL_UploadToGPUBuffer(cp, &src, &dst, true);
        off += sz;
    };
    put(rf_prims_, sz_prims); put(rf_cells_, sz_cells); put(rf_indices_, sz_idx); put(rf_lights_, sz_lights);
    SDL_EndGPUCopyPass(cp);

    const uint32_t full_gx = groups((uint32_t)full_w, 8), full_gy = groups((uint32_t)full_h, 8);
    const uint32_t rt_gx = groups((uint32_t)rt_w, 8), rt_gy = groups((uint32_t)rt_h, 8);
    rf_frame_idx_++;

    // Pass 1: G-Buffer
    {
        SDL_GPUStorageTextureReadWriteBinding rw[4] = {};
        rw[0].texture = gbuf_albedo_; rw[0].cycle = true;
        rw[1].texture = gbuf_normal_; rw[1].cycle = true;
        rw[2].texture = gbuf_meta_;   rw[2].cycle = true;
        rw[3].texture = gbuf_emis_;   rw[3].cycle = true;
        SDL_GPUComputePass* pass = SDL_BeginGPUComputePass(cb, rw, 4, nullptr, 0);
        SDL_BindGPUComputePipeline(pass, p_rf_gbuf_);
        SDL_GPUTextureSamplerBinding samp[5] = {
            {out_, rf_sampler_}, {atlas_alb_, rf_sampler_}, {atlas_nrm_, rf_sampler_},
            {atlas_orm_, rf_sampler_}, {atlas_emi_, rf_sampler_}
        };
        SDL_BindGPUComputeSamplers(pass, 0, samp, 5);
        SDL_GPUBuffer* ro_buf[4] = {rf_prims_.b, rf_cells_.b, rf_indices_.b, fb_[0].b};
        SDL_BindGPUComputeStorageBuffers(pass, 0, ro_buf, 4);
        struct {
            int32_t w, h, src_w, src_h;
            int32_t nprims, auto_pbr, atlas_sz, frame_idx;
            int32_t vdp1_scale, fb_h, stage, pad0;
        } u{
            full_w, full_h, w, h,
            (int32_t)prims.size(), reframe_.auto_pbr ? 1 : 0, 0, rf_frame_idx_,
            scale_, fb_h_, 1, 0
        };
        SDL_PushGPUComputeUniformData(cb, 0, &u, sizeof u);
        SDL_DispatchGPUCompute(pass, full_gx, full_gy, 1);
        SDL_EndGPUComputePass(pass);
    }
    // Pass 2: RT/PT Trace
    {
        SDL_GPUStorageTextureReadWriteBinding rw{};
        rw.texture = rf_rad_; rw.cycle = true;
        SDL_GPUComputePass* pass = SDL_BeginGPUComputePass(cb, &rw, 1, nullptr, 0);
        SDL_BindGPUComputePipeline(pass, p_rf_trace_);
        SDL_GPUTextureSamplerBinding samp[5] = {
            {gbuf_albedo_, rf_sampler_}, {gbuf_normal_, rf_sampler_},
            {gbuf_meta_, rf_sampler_}, {gbuf_emis_, rf_sampler_}, {out_, rf_sampler_}
        };
        SDL_BindGPUComputeSamplers(pass, 0, samp, 5);
        SDL_GPUBuffer* ro_buf[4] = {rf_prims_.b, rf_cells_.b, rf_indices_.b, rf_lights_.b};
        SDL_BindGPUComputeStorageBuffers(pass, 0, ro_buf, 4);
        struct {
            int32_t rt_w, rt_h, full_w, full_h;
            int32_t mode, quality, nprims, nlights;
            int32_t frame_idx, src_w, src_h, pad0;
            float sun_dir[4], sun_col[4], sky_col[4], gnd_col[4];
        } u{
            rt_w, rt_h, full_w, full_h,
            reframe_.render_mode, reframe_.quality, (int32_t)prims.size(), (int32_t)lights.size(),
            rf_frame_idx_, w, h, 0,
            {0.42f, -0.48f, 0.77f, 0.14f},
            {1.10f, 0.96f, 0.88f, 1.45f},
            {0.14f, 0.24f, 0.46f, 0.95f},
            {0.08f, 0.14f, 0.28f, 1.0f}
        };
        SDL_PushGPUComputeUniformData(cb, 0, &u, sizeof u);
        SDL_DispatchGPUCompute(pass, rt_gx, rt_gy, 1);
        SDL_EndGPUComputePass(pass);
    }
    // Pass 3: SVGF-lite Denoise
    {
        SDL_GPUTexture* hist_in = rf_hist_[rf_hist_idx_ & 1];
        SDL_GPUTexture* hist_out = rf_hist_[(rf_hist_idx_ + 1) & 1];
        rf_hist_idx_ ^= 1;
        SDL_GPUStorageTextureReadWriteBinding rw[2] = {};
        rw[0].texture = rf_denoised_; rw[0].cycle = true;
        rw[1].texture = hist_out;     rw[1].cycle = true;
        SDL_GPUComputePass* pass = SDL_BeginGPUComputePass(cb, rw, 2, nullptr, 0);
        SDL_BindGPUComputePipeline(pass, p_rf_denoise_);
        SDL_GPUTextureSamplerBinding samp[4] = {
            {rf_rad_, rf_sampler_}, {hist_in, rf_sampler_},
            {gbuf_normal_, rf_sampler_}, {gbuf_meta_, rf_sampler_}
        };
        SDL_BindGPUComputeSamplers(pass, 0, samp, 4);
        struct {
            int32_t rt_w, rt_h, full_w, full_h;
            int32_t frame_idx, mode, p0, p1;
            float temporal_alpha, spatial_strength, p2, p3;
        } u{
            rt_w, rt_h, full_w, full_h, rf_frame_idx_, reframe_.render_mode, 0, 0, 0.35f, 1.1f, 0.0f, 0.0f
        };
        SDL_PushGPUComputeUniformData(cb, 0, &u, sizeof u);
        SDL_DispatchGPUCompute(pass, rt_gx, rt_gy, 1);
        SDL_EndGPUComputePass(pass);
    }
    // Pass 4: Joint-Bilateral PBR Composite + Bloom + ACES Tonemap
    {
        SDL_GPUStorageTextureReadWriteBinding rw{};
        rw.texture = rf_final_; rw.cycle = true;
        SDL_GPUComputePass* pass = SDL_BeginGPUComputePass(cb, &rw, 1, nullptr, 0);
        SDL_BindGPUComputePipeline(pass, p_rf_tonemap_);
        SDL_GPUTextureSamplerBinding samp[6] = {
            {rf_denoised_, rf_sampler_}, {gbuf_albedo_, rf_sampler_}, {gbuf_normal_, rf_sampler_},
            {gbuf_meta_, rf_sampler_}, {gbuf_emis_, rf_sampler_}, {out_, rf_sampler_}
        };
        SDL_BindGPUComputeSamplers(pass, 0, samp, 6);
        struct {
            int32_t w, h, rt_w, rt_h;
            int32_t src_w, src_h, compare_split, mode;
            float bloom, exposure, p0, p1;
            float sun_dir[4], sun_col[4], sky_col[4], gnd_col[4];
        } u{
            full_w, full_h, rt_w, rt_h, w, h, reframe_.compare_split, reframe_.render_mode,
            reframe_.bloom, reframe_.exposure, 0.0f, 0.0f,
            {0.42f, -0.48f, 0.77f, 0.14f},
            {1.10f, 0.96f, 0.88f, 1.45f},
            {0.14f, 0.24f, 0.46f, 0.95f},
            {0.08f, 0.14f, 0.28f, 1.0f}
        };
        SDL_PushGPUComputeUniformData(cb, 0, &u, sizeof u);
        SDL_DispatchGPUCompute(pass, full_gx, full_gy, 1);
        SDL_EndGPUComputePass(pass);
    }
    reframe_active_ = true;
    return true;
}

bool GpuVideo::read_texture(SDL_GPUTexture* t, int w, int h, std::vector<uint32_t>& px) {
    if (!t) return false;
    const uint32_t size = (uint32_t)(w * h * 4);
    SDL_GPUTransferBufferCreateInfo ti{};
    ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    ti.size = size;
    SDL_GPUTransferBuffer* tb = SDL_CreateGPUTransferBuffer(dev_, &ti);
    if (!tb) return false;
    SDL_GPUCommandBuffer* cb = SDL_AcquireGPUCommandBuffer(dev_);
    SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cb);
    SDL_GPUTextureRegion src{};
    src.texture = t;
    src.w = (Uint32)w;
    src.h = (Uint32)h;
    src.d = 1;
    SDL_GPUTextureTransferInfo dst{tb, 0, 0, 0};
    SDL_DownloadFromGPUTexture(cp, &src, &dst);
    SDL_EndGPUCopyPass(cp);
    SDL_GPUFence* f = SDL_SubmitGPUCommandBufferAndAcquireFence(cb);
    bool ok = f && SDL_WaitForGPUFences(dev_, true, &f, 1);
    if (f) SDL_ReleaseGPUFence(dev_, f);
    if (ok) {
        const uint8_t* m = (const uint8_t*)SDL_MapGPUTransferBuffer(dev_, tb, false);
        px.resize((size_t)w * h);
        for (size_t i = 0; i < px.size(); i++) px[i] = (uint32_t)m[i * 4] << 16 | (uint32_t)m[i * 4 + 1] << 8 | m[i * 4 + 2];
        SDL_UnmapGPUTransferBuffer(dev_, tb);
    }
    SDL_ReleaseGPUTransferBuffer(dev_, tb);
    return ok;
}

bool GpuVideo::read_fb(int which, std::vector<uint16_t>& words) {
    const uint32_t n = (uint32_t)(V1_FB_W * scale_ * fb_h_ * scale_), size = n * 4;
    SDL_GPUTransferBufferCreateInfo ti{};
    ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    ti.size = size;
    SDL_GPUTransferBuffer* tb = SDL_CreateGPUTransferBuffer(dev_, &ti);
    if (!tb) return false;
    SDL_GPUCommandBuffer* cb = SDL_AcquireGPUCommandBuffer(dev_);
    SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cb);
    SDL_GPUBufferRegion src{fb_[which & 1].b, 0, size};
    SDL_GPUTransferBufferLocation dst{tb, 0};
    SDL_DownloadFromGPUBuffer(cp, &src, &dst);
    SDL_EndGPUCopyPass(cp);
    SDL_GPUFence* f = SDL_SubmitGPUCommandBufferAndAcquireFence(cb);
    bool ok = f && SDL_WaitForGPUFences(dev_, true, &f, 1);
    if (f) SDL_ReleaseGPUFence(dev_, f);
    if (ok) {
        const uint32_t* m = (const uint32_t*)SDL_MapGPUTransferBuffer(dev_, tb, false);
        words.resize(n);
        for (uint32_t i = 0; i < n; i++) words[i] = (uint16_t)m[i];
        SDL_UnmapGPUTransferBuffer(dev_, tb);
    }
    SDL_ReleaseGPUTransferBuffer(dev_, tb);
    return ok;
}
