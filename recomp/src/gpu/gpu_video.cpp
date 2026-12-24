// FireHearth recomp: the GPU renderer (see gpu_video.h).
#include "gpu_video.h"

#include <algorithm>
#include <chrono>
#include <cstring>

#include "vdp1_cpufb_spv.h"
#include "vdp1_erase_spv.h"
#include "vdp1_prep_spv.h"
#include "vdp1_raster_spv.h"
#include "vdp2_compose_spv.h"
#include "xbr_spv.h"
#include "crt_spv.h"
#ifdef FH_HAVE_MSL
#include "vdp1_cpufb_msl.h"
#include "vdp1_erase_msl.h"
#include "vdp1_prep_msl.h"
#include "vdp1_raster_msl.h"
#include "vdp2_compose_msl.h"
#include "xbr_msl.h"
#include "crt_msl.h"
#endif

static_assert(sizeof(v1_cmd_t) == 60, "v1_cmd_t layout is read by vdp1_common.glsl");
static_assert(sizeof(v1_job_t) == 32, "v1_job_t layout is read by vdp1_common.glsl");

namespace {
constexpr uint32_t kVram = 0x80000, kTileW = 16, kTileH = 8;
constexpr SDL_GPUBufferUsageFlags kRO = SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_READ;
constexpr SDL_GPUBufferUsageFlags kRW = SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_READ | SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_WRITE;
uint32_t groups(uint32_t n, uint32_t g) { return (n + g - 1) / g; }
}

SDL_GPUComputePipeline* GpuVideo::make_pipeline(const uint8_t* code, size_t size, uint32_t ro_textures, uint32_t ro_buffers,
                                                uint32_t rw_buffers, uint32_t rw_textures, uint32_t uniforms, uint32_t tx, uint32_t ty) {
    const SDL_GPUShaderFormat fmts = SDL_GetGPUShaderFormats(dev_);
    SDL_GPUComputePipelineCreateInfo ci{};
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
#ifdef FH_HAVE_MSL
#define FH_SH(name) (use_spv ? name##_spv : name##_msl), (use_spv ? sizeof name##_spv : sizeof name##_msl)
#else
#define FH_SH(name) name##_spv, sizeof name##_spv
#endif
    p_prep_ = make_pipeline(FH_SH(vdp1_prep), 0, 3, 1, 0, 1, 64, 1);
    p_raster_ = make_pipeline(FH_SH(vdp1_raster), 0, 6, 1, 0, 1, 16, 8);
    p_erase_ = make_pipeline(FH_SH(vdp1_erase), 0, 0, 1, 0, 1, 16, 16);
    p_cpufb_ = make_pipeline(FH_SH(vdp1_cpufb), 0, 1, 1, 0, 1, 64, 1);
    p_compose_ = make_pipeline(FH_SH(vdp2_compose), 0, 4, 0, 1, 1, 64, 1);
    p_xbr_ = make_pipeline(FH_SH(xbr), 1, 0, 0, 1, 1, 16, 16);
    p_crt_ = make_pipeline(FH_SH(crt), 1, 0, 0, 1, 1, 16, 16);
#undef FH_SH
    if (!p_prep_ || !p_raster_ || !p_erase_ || !p_cpufb_ || !p_compose_ || !p_xbr_ || !p_crt_) return false;
    return set_scale(scale);
}

void GpuVideo::shutdown() {
    if (!dev_) return;
    SDL_WaitForGPUIdle(dev_);
    for (SDL_GPUComputePipeline* p : {p_prep_, p_raster_, p_erase_, p_cpufb_, p_compose_, p_xbr_, p_crt_})
        if (p) SDL_ReleaseGPUComputePipeline(dev_, p);
    p_prep_ = p_raster_ = p_erase_ = p_cpufb_ = p_compose_ = p_xbr_ = p_crt_ = nullptr;
    for (SDL_GPUTexture* t : {xbr_, crt_}) if (t) SDL_ReleaseGPUTexture(dev_, t);
    xbr_ = crt_ = nullptr;
    for (Buf* b : {&fb_[0], &fb_[1], &vram1_, &cmds_, &jobs_, &stops_, &tiles_, &tilejobs_, &px_, &v2vram_, &cram_, &regs_})
        if (b->b) { SDL_ReleaseGPUBuffer(dev_, b->b); *b = Buf{}; }
    if (up_) { SDL_ReleaseGPUTransferBuffer(dev_, up_); up_ = nullptr; up_size_ = 0; }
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

bool GpuVideo::ensure_tex(SDL_GPUTexture*& t, int& tw, int& th, int w, int h) {
    if (t && tw == w && th == h) return true;
    if (t) SDL_ReleaseGPUTexture(dev_, t);
    SDL_GPUTextureCreateInfo ci{};
    ci.type = SDL_GPU_TEXTURETYPE_2D;
    ci.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    ci.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_READ | SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_WRITE;
    ci.width = (Uint32)w;
    ci.height = (Uint32)h;
    ci.layer_count_or_depth = 1;
    ci.num_levels = 1;
    t = SDL_CreateGPUTexture(dev_, &ci);
    tw = t ? w : 0;
    th = t ? h : 0;
    return t != nullptr;
}

bool GpuVideo::ensure_output(int w, int h) {
    out_w_ = w;
    out_h_ = h;
    return ensure_tex(out_, tex_w_, tex_h_, w, h);
}

SDL_GPUTexture* GpuVideo::post(SDL_GPUCommandBuffer* cb, int xbr_scale, int crt, int crt_w, int crt_h, int& w, int& h) {
    SDL_GPUTexture* cur = out_;
    w = out_w_;
    h = out_h_;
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
            struct { int32_t width, height, scale, disp_width, eight, fmv, dd_interlace, vdp1_die; } u{
                v2->width, v2->height, N, v2->disp_width, v2->eight, fmv_smooth_ ? 1 : 0, v2->dd_interlace, v2->vdp1_die};
            SDL_PushGPUComputeUniformData(cb, 0, &u, sizeof u);
            SDL_DispatchGPUCompute(pass, groups((uint32_t)out_w_, 64), (uint32_t)out_h_, 1);
            SDL_EndGPUComputePass(pass);
            composed = true;
            break;
        }
        default: break;
        }
    }
    return composed;
}

bool GpuVideo::read_output(std::vector<uint32_t>& px) { return read_texture(out_, out_w_, out_h_, px); }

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
