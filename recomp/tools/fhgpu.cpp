// FireHearth recomp: runs the game headless through the GPU renderer and checks it.
//
//   fhgpu disc.cue [--bios saturn_bios.bin] [--frames N] [--scale N] [--press FROM-TO:BTN]
//         [--check] [--check-every K] [--snap-every K] [--snap F] [--out DIR] [--no-fmv-smooth]
//         [--xbr S] [--crt LEVEL:WxH]
//
// --check: every K-th frame (default 1), at scale 1 the GPU picture must equal the software
// reference picture bit for bit; at any scale both GPU VDP1 framebuffers must equal the
// CPU replay of the same jobs (video_replay.h). Exit status 1 on any difference.
// Without --check it reports how long the frames took (machine, job preparation, GPU).
#include <SDL3/SDL.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
extern "C" {
#include "disc.h"
#include "native.h"
#include "saturn.h"
#include "video_log.h"
#include "video_replay.h"
}
#include "gpu_video.h"

static void write_ppm(const char* path, const uint32_t* px, int w, int h) {
    FILE* f = std::fopen(path, "wb");
    if (!f) return;
    std::fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int i = 0; i < w * h; i++) {
        uint8_t rgb[3] = {(uint8_t)(px[i] >> 16), (uint8_t)(px[i] >> 8), (uint8_t)px[i]};
        std::fwrite(rgb, 1, 3, f);
    }
    std::fclose(f);
}

static uint16_t btn_bit(const char* n) {
    static const struct { const char* n; uint16_t bit; } t[] = {
        {"right", 0x8000}, {"left", 0x4000}, {"down", 0x2000}, {"up", 0x1000}, {"start", 0x0800},
        {"a", 0x0400}, {"c", 0x0200}, {"b", 0x0100}, {"r", 0x0080}, {"x", 0x0040}, {"y", 0x0020},
        {"z", 0x0010}, {"l", 0x0008}};
    for (const auto& e : t) if (!std::strcmp(n, e.n)) return e.bit;
    return 0;
}

int main(int argc, char** argv) {
    const char *disc_path = nullptr, *bios = nullptr, *out = ".";
    int frames = 600, scale = 1, check = 0, check_every = 1, snap_every = 0, nsnaps = 0, snaps[64];
    bool fmv_smooth = true;
    int xbr = 0, crt = 0, crt_w = 0, crt_h = 0;
    struct { int from, to; uint16_t bit; } press[64];
    int npress = 0;
    for (int i = 1; i < argc; i++) {
        if (!std::strcmp(argv[i], "--frames") && i + 1 < argc) frames = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--scale") && i + 1 < argc) scale = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--bios") && i + 1 < argc) bios = argv[++i];
        else if (!std::strcmp(argv[i], "--check")) check = 1;
        else if (!std::strcmp(argv[i], "--check-every") && i + 1 < argc) check_every = std::max(1, std::atoi(argv[++i]));
        else if (!std::strcmp(argv[i], "--snap-every") && i + 1 < argc) snap_every = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--snap") && i + 1 < argc && nsnaps < 64) snaps[nsnaps++] = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--out") && i + 1 < argc) out = argv[++i];
        else if (!std::strcmp(argv[i], "--no-fmv-smooth")) fmv_smooth = false;
        else if (!std::strcmp(argv[i], "--xbr") && i + 1 < argc) xbr = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--crt") && i + 1 < argc) std::sscanf(argv[++i], "%d:%dx%d", &crt, &crt_w, &crt_h);
        else if (!std::strcmp(argv[i], "--press") && i + 1 < argc && npress < 64) {
            char btn[16];
            if (std::sscanf(argv[++i], "%d-%d:%15s", &press[npress].from, &press[npress].to, btn) == 3) {
                press[npress].bit = btn_bit(btn);
                npress++;
            }
        } else if (argv[i][0] != '-') disc_path = argv[i];
    }
    if (!disc_path) { std::fprintf(stderr, "usage: fhgpu disc.cue [options]\n"); return 2; }

    static disc_t disc;
    char err[256];
    if (disc_open(&disc, disc_path, err, sizeof err)) { std::fprintf(stderr, "%s\n", err); return 1; }
    saturn_t* s = saturn_create_ex(&disc, nullptr, bios, err, sizeof err);
    if (!s) { std::fprintf(stderr, "%s\n", err); return 1; }
    if (native_attach(s, NATIVE_ON, err, sizeof err)) std::fprintf(stderr, "interpreter only: %s\n", err);

    if (!SDL_Init(SDL_INIT_VIDEO)) { std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError()); return 77; }
    SDL_GPUDevice* dev = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, false, nullptr);
    if (!dev) { std::fprintf(stderr, "no GPU device: %s\n", SDL_GetError()); return 77; }   // 77: ctest skips
    std::fprintf(stderr, "gpu: %s, scale %d\n", SDL_GetGPUDeviceDriver(dev), scale);
    GpuVideo gpu;
    if (!gpu.init(dev, scale)) { std::fprintf(stderr, "gpu renderer: %s\n", SDL_GetError()); return 1; }
    gpu.set_fmv_smooth(fmv_smooth);
    video_log_t* log = vlog_create();
    vlog_attach(s, log);
    v1_replay_t rep;
    if (check && v1_replay_init(&rep, scale)) { std::fprintf(stderr, "out of memory\n"); return 1; }

    long bad_frames = 0, checked = 0;
    double t_machine = 0, t_prep = 0, t_gpu = 0, worst_total = 0;
    size_t max_jobs = 0, max_entries = 0;
    std::vector<uint32_t> pic;
    std::vector<uint16_t> fbw;
    using clk = std::chrono::steady_clock;
    for (int f = 0; f < frames && !s->quit; f++) {
        uint16_t pad = 0xFFFF;
        for (int k = 0; k < npress; k++) if (f >= press[k].from && f <= press[k].to) pad &= (uint16_t)~press[k].bit;
        saturn_set_pad(s, 0, pad);
        const auto t0 = clk::now();
        saturn_run_frame(s);
        vlog_sync(s);
        const auto t1 = clk::now();
        SDL_GPUCommandBuffer* cb = SDL_AcquireGPUCommandBuffer(dev);
        const bool composed = gpu.render(cb, log);
        int pw = 0, ph = 0;
        SDL_GPUTexture* shown = (xbr || crt) ? gpu.post(cb, xbr, crt, crt_w, crt_h, pw, ph) : nullptr;
        SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cb);
        SDL_WaitForGPUFences(dev, true, &fence, 1);
        SDL_ReleaseGPUFence(dev, fence);
        const auto t2 = clk::now();
        const double ms_machine = std::chrono::duration<double, std::milli>(t1 - t0).count();
        const double ms_all = std::chrono::duration<double, std::milli>(t2 - t1).count();
        t_machine += ms_machine;
        t_prep += gpu.last_prep_ms;
        t_gpu += ms_all - gpu.last_prep_ms;
        if (f >= 60) worst_total = std::max(worst_total, ms_machine + ms_all);
        max_jobs = std::max(max_jobs, gpu.last_jobs);
        max_entries = std::max(max_entries, gpu.last_tile_entries);

        if (check) {
            for (int k = 0; k < log->nev; k++) v1_replay_event(&rep, log, &log->ev[k]);
            if (f % check_every == 0) {
                bool bad = false;
                checked++;
                if (scale == 1 && composed && gpu.read_output(pic)) {
                    vdp2_sync(s);
                    const int w = s->vdp2.frame_w, h = s->vdp2.frame_h;
                    long diff = 0;
                    if (gpu.out_w() != w || gpu.out_h() != h) diff = 1;
                    else for (int i = 0; i < w * h; i++) diff += pic[(size_t)i] != (s->vdp2.frame[i] & 0xFFFFFFu);
                    if (diff) {
                        bad = true;
                        if (bad_frames < 10) std::fprintf(stderr, "frame %d: picture differs in %ld pixels\n", f, diff);
                        if (bad_frames < 3) {
                            char p[1200];
                            std::snprintf(p, sizeof p, "%s/gpu%05d.ppm", out, f);
                            write_ppm(p, pic.data(), gpu.out_w(), gpu.out_h());
                            std::snprintf(p, sizeof p, "%s/sw%05d.ppm", out, f);
                            write_ppm(p, s->vdp2.frame, w, h);
                        }
                    }
                }
                for (int b = 0; b < 2; b++) {
                    if (!gpu.read_fb(b, fbw)) { bad = true; break; }
                    long diff = 0;
                    for (size_t i = 0; i < fbw.size(); i++) diff += fbw[i] != rep.fb[b][i];
                    if (diff) {
                        bad = true;
                        if (bad_frames < 10) std::fprintf(stderr, "frame %d: VDP1 framebuffer %d differs in %ld words\n", f, b, diff);
                    }
                }
                bad_frames += bad;
            }
        }
        bool snap = snap_every && f % snap_every == 0;
        for (int k = 0; k < nsnaps; k++) snap |= snaps[k] == f;
        if (snap && (shown ? gpu.read_texture(shown, pw, ph, pic) : gpu.read_output(pic))) {
            char p[1200];
            std::snprintf(p, sizeof p, "%s/g%05d.ppm", out, f);
            write_ppm(p, pic.data(), shown ? pw : gpu.out_w(), shown ? ph : gpu.out_h());
        }
        vlog_clear(log);
    }
    const double n = frames > 0 ? frames : 1;
    std::fprintf(stderr, "frames %d: machine %.2f ms, job preparation %.2f ms, GPU %.2f ms per frame; worst frame %.2f ms\n",
                 frames, t_machine / n, t_prep / n, t_gpu / n, worst_total);
    std::fprintf(stderr, "most jobs in a frame %zu, tile entries %zu\n", max_jobs, max_entries);
    if (check) std::fprintf(stderr, "check x%d: %ld frames checked, %ld with differences\n", scale, checked, bad_frames);
    gpu.shutdown();
    SDL_DestroyGPUDevice(dev);
    SDL_Quit();
    return check && bad_frames ? 1 : 0;
}
