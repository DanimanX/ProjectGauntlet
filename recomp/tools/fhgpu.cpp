// ProjectGauntlet / FireHearth recomp: runs the game (or synthetic Stage 1 / Deep Purple demo
// scene) headless through the GPU renderer (Vulkan SPIR-V or Metal MSL) and checks it.
//
//   fhgpu disc.cue [--bios saturn_bios.bin] [--frames N] [--scale N] [--press FROM-TO:BTN]
//         [--check] [--check-every K] [--snap-every K] [--snap F] [--out DIR] [--no-fmv-smooth]
//         [--xbr S] [--crt LEVEL:WxH] [--render-mode original|pbr|rt|pt] [--rt-quality low|med|high]
//         [--textures DIR] [--dump-textures DIR] [--compare-split X]
//   fhgpu --demo-scene [--scale N] [--out DIR]
//
// --check: every K-th frame (default 1), at scale 1 (Original mode) the GPU picture must equal
// the software reference picture bit for bit; at any scale both GPU VDP1 framebuffers must equal
// the CPU replay of the same jobs (video_replay.h). Exit status 1 on any difference.
#include <SDL3/SDL.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>
extern "C" {
#include "disc.h"
#include "image.h"
#include "native.h"
#include "saturn.h"
#include "video_log.h"
#include "video_replay.h"
}
#include "gpu_video.h"
#include "telemetry.h"

namespace fs = std::filesystem;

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

static void write_png_from_xrgb(const char* path, const uint32_t* px, int w, int h) {
    std::vector<uint8_t> rgba((size_t)w * h * 4u);
    for (int i = 0; i < w * h; i++) {
        rgba[(size_t)i * 4u + 0u] = (uint8_t)((px[i] >> 16) & 0xFFu);
        rgba[(size_t)i * 4u + 1u] = (uint8_t)((px[i] >> 8) & 0xFFu);
        rgba[(size_t)i * 4u + 2u] = (uint8_t)(px[i] & 0xFFu);
        rgba[(size_t)i * 4u + 3u] = 255u;
    }
    fh_image_save_png(path, rgba.data(), w, h);
}

static uint16_t btn_bit(const char* n) {
    static const struct { const char* n; uint16_t bit; } t[] = {
        {"right", 0x8000}, {"left", 0x4000}, {"down", 0x2000}, {"up", 0x1000}, {"start", 0x0800},
        {"a", 0x0400}, {"c", 0x0200}, {"b", 0x0100}, {"r", 0x0080}, {"x", 0x0040}, {"y", 0x0020},
        {"z", 0x0010}, {"l", 0x0008}};
    for (const auto& e : t) if (!std::strcmp(n, e.n)) return e.bit;
    return 0;
}

static uint16_t mk_rgb555(int r, int g, int b) {
    r = std::clamp(r, 0, 31);
    g = std::clamp(g, 0, 31);
    b = std::clamp(b, 0, 31);
    return (uint16_t)(0x8000u | (b << 10) | (g << 5) | r);
}

static void put_be16(uint8_t* p, uint32_t off, uint16_t v) {
    p[off & 0x7FFFEu] = (uint8_t)(v >> 8);
    p[(off + 1u) & 0x7FFFEu] = (uint8_t)(v & 0xFFu);
}

// Synthetic Thunder Force V Stage 1 / Deep Purple VDP1+VDP2 verification & visual showcase.
// Tests: (1) N=1 bit-exactness vs CPU v1_replay, (2) per-sprite PNG dumper + manifest.csv,
// (3) custom HD PBR texture pack replacement, (4) Original / HD PBR / RT / PT rendering & timings.
static int run_demo_scene(SDL_GPUDevice* dev, int scale, const char* out_dir) {
    fs::create_directories(out_dir);
    const int W = 352, H = 224;

    // Build synthetic video_log_t with real VDP1 15-bit RGB555 textures & VDP2 background
    video_log_t* log = vlog_create();
    log->nvram = 1;
    log->cap_vram = 1;
    log->vram = (uint8_t(*)[0x80000])std::calloc(1, 0x80000);
    uint8_t* vram = log->vram[0];

    // Texture 0 @ 0x10000 (32x16): RVR-01 Gauntlet metallic cobalt/silver fighter hull
    const uint32_t tex_ship = 0x10000;
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 32; x++) {
            const float dy = std::abs((float)y - 7.5f) / 7.5f;
            const float dx = (float)x / 31.0f;
            uint16_t col = 0; // transparent
            if (dy < (1.0f - dx * 0.72f) && x >= 2) {
                if (x >= 14 && x <= 21 && dy < 0.32f) {
                    col = mk_rgb555(10, 28, 31); // cyan cockpit canopy
                } else if (x <= 5 && dy < 0.45f) {
                    col = mk_rgb555(31, 24, 10); // thruster glow
                } else {
                    const int shade = (int)(16.0f + 12.0f * (1.0f - dy) + ((x & 3) == 0 ? 3.0f : 0.0f));
                    col = mk_rgb555(shade * 5 / 10, shade * 7 / 10, std::min(31, shade));
                }
            }
            put_be16(vram, tex_ship + (uint32_t)(y * 32 + x) * 2u, col);
        }
    }

    // Texture 1 @ 0x14000 (32x32): Deep Purple heavy armored boss chassis plate
    const uint32_t tex_boss = 0x14000;
    for (int y = 0; y < 32; y++) {
        for (int x = 0; x < 32; x++) {
            const bool panel = (x % 8 == 0) || (y % 8 == 0);
            const bool core = (std::hypot((float)x - 15.5f, (float)y - 15.5f) < 5.5f);
            uint16_t col;
            if (core) col = mk_rgb555(31, 8, 22); // glowing magenta boss reactor core
            else if (panel) col = mk_rgb555(6, 5, 10);
            else col = mk_rgb555(14 + (x & 3), 10 + (y & 3), 22 + ((x + y) & 3));
            put_be16(vram, tex_boss + (uint32_t)(y * 32 + x) * 2u, col);
        }
    }

    // Texture 2 @ 0x18000 (32x8): Over Weapon cyan/white plasma beam
    const uint32_t tex_laser = 0x18000;
    for (int y = 0; y < 8; y++) {
        for (int x = 0; x < 32; x++) {
            const float d = std::abs((float)y - 3.5f) / 3.5f;
            uint16_t col = 0;
            if (d < 0.35f) col = mk_rgb555(31, 31, 31);
            else if (d < 0.85f) col = mk_rgb555(4, 28, 31);
            put_be16(vram, tex_laser + (uint32_t)(y * 32 + x) * 2u, col);
        }
    }

    // Texture 3 @ 0x1A000 (24x24): Fiery orange/yellow explosion burst
    const uint32_t tex_exp = 0x1A000;
    for (int y = 0; y < 24; y++) {
        for (int x = 0; x < 24; x++) {
            const float r = std::hypot((float)x - 11.5f, (float)y - 11.5f) / 11.5f;
            uint16_t col = 0;
            if (r < 0.35f) col = mk_rgb555(31, 31, 22);
            else if (r < 0.68f) col = mk_rgb555(31, 20, 4);
            else if (r < 0.95f) col = mk_rgb555(26, 8, 2);
            put_be16(vram, tex_exp + (uint32_t)(y * 24 + x) * 2u, col);
        }
    }

    // Helper to add a VDP1 command
    std::vector<v1_cmd_t> cmds;
    auto make_quad = [&](uint32_t srca, uint16_t tw, uint16_t th,
                         int16_t x0, int16_t y0, int16_t x1, int16_t y1,
                         int16_t x2, int16_t y2, int16_t x3, int16_t y3,
                         uint8_t ccalc, bool gouraud, uint16_t g0, uint16_t g1, uint16_t g2, uint16_t g3) {
        v1_cmd_t c{};
        c.kind = V1K_QUAD;
        c.textured = 1;
        c.color_mode = 5; // 15-bit RGB555
        c.ccalc = ccalc;
        c.gouraud = gouraud ? 1 : 0;
        c.cmd_mode = (uint16_t)(0x0080u | (5u << 3) | ccalc); // ECD=1, SPD=0
        c.srca = srca;
        c.w = tw; c.h = th;
        c.x[0] = x0; c.y[0] = y0;
        c.x[1] = x1; c.y[1] = y1;
        c.x[2] = x2; c.y[2] = y2;
        c.x[3] = x3; c.y[3] = y3;
        c.grd[0] = g0; c.grd[1] = g1; c.grd[2] = g2; c.grd[3] = g3;
        c.sys_clip_x = W - 1; c.sys_clip_y = H - 1;
        cmds.push_back(c);
    };

    // 1. Metallic armored Deep Purple boss hull (two 3D angled quads with Gouraud shading)
    make_quad(tex_boss, 32, 32, 210, 42, 315, 55, 328, 132, 200, 120, 0, true,
              mk_rgb555(20, 20, 22), mk_rgb555(16, 16, 18), mk_rgb555(11, 11, 14), mk_rgb555(14, 14, 16));
    make_quad(tex_boss, 32, 32, 225, 118, 322, 128, 305, 186, 215, 174, 0, true,
              mk_rgb555(15, 15, 18), mk_rgb555(12, 12, 15), mk_rgb555(9, 9, 12), mk_rgb555(13, 13, 16));
    // 2. RVR-01 Gauntlet player ship (metallic 3D quad)
    make_quad(tex_ship, 32, 16, 46, 92, 112, 86, 116, 124, 44, 126, 0, true,
              mk_rgb555(22, 22, 24), mk_rgb555(18, 18, 20), mk_rgb555(12, 12, 14), mk_rgb555(16, 16, 18));
    // 3. Over Weapon plasma beam firing from RVR-01 toward Deep Purple
    make_quad(tex_laser, 32, 8, 110, 99, 222, 95, 222, 111, 110, 112, 3, false, 0, 0, 0, 0);
    // 4. Secondary lower plasma beam
    make_quad(tex_laser, 32, 8, 108, 116, 215, 126, 215, 136, 108, 124, 3, false, 0, 0, 0, 0);
    // 5. Fiery explosion impact on boss armor
    make_quad(tex_exp, 24, 24, 198, 76, 248, 76, 248, 126, 198, 126, 3, false, 0, 0, 0, 0);

    log->ncmd = (uint32_t)cmds.size();
    log->cap_cmd = log->ncmd;
    log->cmd = (v1_cmd_t*)std::malloc(sizeof(v1_cmd_t) * cmds.size());
    std::memcpy(log->cmd, cmds.data(), sizeof(v1_cmd_t) * cmds.size());

    // VDP2 state: deep orbital blue/ocean backdrop + display_fb = 0
    log->nv2 = 1;
    log->cap_v2 = 1;
    log->v2 = (vlog_v2_t*)std::calloc(1, sizeof(vlog_v2_t));
    vlog_v2_t& v2 = log->v2[0];
    v2.width = W; v2.height = H; v2.disp_width = W; v2.reg_lines = H; v2.display_fb = 0;
    // Set VDP2 TVMD display on (bit 15), back screen color table at 0x00000 in VDP2 VRAM (per-line gradient!)
    for (int y = 0; y < H; y++) {
        const uint16_t bg = (y < 120)
            ? mk_rgb555(2 + y / 40, 5 + y / 24, 12 + y / 12)
            : mk_rgb555(2, 8 + (y - 120) / 14, 16 + (y - 120) / 10);
        put_be16(v2.vram, (uint32_t)y * 2u, bg & 0x7FFFu);
        v2.regs[y][0x00 >> 1] = 0x8000u; // TVMD: DISP=1
        v2.regs[y][0xAC >> 1] = 0x8000u; // BKTAH: per-line back color enabled
        v2.regs[y][0xAE >> 1] = 0x0000u; // BKTAL: 0x0000
        v2.regs[y][0xE0 >> 1] = 0x0020u; // SPCTL: 16-bit RGB + palette sprite mode (SPCLMD=1)
        v2.regs[y][0xF0 >> 1] = 0x0707u; // PRISA: sprite priority 7
        v2.regs[y][0xF2 >> 1] = 0x0707u;
        v2.regs[y][0xF4 >> 1] = 0x0707u;
        v2.regs[y][0xF6 >> 1] = 0x0707u;
    }

    // Events: VE_ERASE -> VE_DRAW -> VE_COMPOSE
    log->nev = 3;
    log->cap_ev = 3;
    log->ev = (vlog_event_t*)std::calloc(3, sizeof(vlog_event_t));
    log->ev[0] = {VE_ERASE, 0, 0, 0, W, H - 1, 0, 0, 0, 0, 0};
    log->ev[1] = {VE_DRAW,  0, 0, 0, 0, 0, 0, 0, log->ncmd, 0, 0};
    log->ev[2] = {VE_COMPOSE, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};

    // 1. Check bit-exactness of Original mode at scale=1 against CPU v1_replay!
    {
        GpuVideo gpu1;
        if (!gpu1.init(dev, 1)) { std::fprintf(stderr, "gpu1 init: %s\n", SDL_GetError()); return 1; }
        SDL_GPUCommandBuffer* cb = SDL_AcquireGPUCommandBuffer(dev);
        gpu1.render(cb, log);
        SDL_GPUFence* f = SDL_SubmitGPUCommandBufferAndAcquireFence(cb);
        SDL_WaitForGPUFences(dev, true, &f, 1);
        SDL_ReleaseGPUFence(dev, f);

        v1_replay_t rep{};
        v1_replay_init(&rep, 1);
        for (int k = 0; k < log->nev; k++) v1_replay_event(&rep, log, &log->ev[k]);
        std::vector<uint16_t> fbw;
        gpu1.read_fb(0, fbw);
        long diff = 0;
        for (size_t i = 0; i < fbw.size(); i++) diff += (fbw[i] != rep.fb[0][i]);
        v1_replay_free(&rep);
        gpu1.shutdown();
        std::fprintf(stderr, "[demo] N=1 Original VDP1 framebuffer bit-exact check: %ld diffs\n", diff);
        if (diff != 0) return 1;
    }

    // 2. Render all 4 modes at requested scale + dump textures + test custom HD PBR pack!
    const int use_scale = std::max(scale, 2);
    GpuVideo gpu;
    if (!gpu.init(dev, use_scale)) { std::fprintf(stderr, "gpu init: %s\n", SDL_GetError()); return 1; }

    TexPack tp;
    const std::string dump_path = (fs::path(out_dir) / "dumped_textures").string();
    const std::string pack_path = (fs::path(out_dir) / "custom_pack").string();
    tp.dump_dir = dump_path;
    tp.pack_dir = pack_path;
    tp.enabled = false;
    gpu.set_tex_pack(&tp);

    RfTelemetryHints hints{};
    hints.valid = true;
    hints.stage = 1;
    hints.boss_phase = true;
    hints.overweapon_active = true;
    hints.overweapon_energy = 0.85f;
    gpu.set_telemetry(hints);

    static const char* const kNames[4] = {"original", "pbr", "rt", "pt"};
    std::vector<uint32_t> pic;
    for (int mode = 0; mode < 4; mode++) {
        ReFrameConfig cfg;
        cfg.render_mode = mode;
        cfg.quality = 2; // High
        cfg.auto_pbr = true;
        cfg.bloom = 0.65f;
        cfg.exposure = 1.05f;
        gpu.set_reframe(cfg);

        // Run 8 frames to warm up temporal accumulation & measure steady-state GPU time
        double total_ms = 0.0;
        for (int it = 0; it < 8; it++) {
            const auto t0 = std::chrono::steady_clock::now();
            SDL_GPUCommandBuffer* cb = SDL_AcquireGPUCommandBuffer(dev);
            gpu.render(cb, log);
            SDL_GPUFence* f = SDL_SubmitGPUCommandBufferAndAcquireFence(cb);
            SDL_WaitForGPUFences(dev, true, &f, 1);
            SDL_ReleaseGPUFence(dev, f);
            const auto t1 = std::chrono::steady_clock::now();
            if (it >= 2) total_ms += std::chrono::duration<double, std::milli>(t1 - t0).count();
        }
        gpu.read_output(pic);
        const std::string png = (fs::path(out_dir) / ("demo_" + std::string(kNames[mode]) + ".png")).string();
        write_png_from_xrgb(png.c_str(), pic.data(), gpu.out_w(), gpu.out_h());
        std::fprintf(stderr, "[demo] mode=%-8s (%dx%d) avg=%.2f ms/frame, prims=%zu, lights=%zu -> %s\n",
                     kNames[mode], gpu.out_w(), gpu.out_h(), total_ms / 6.0,
                     gpu.last_rf_prims, gpu.last_rf_lights, png.c_str());
    }

    // 3. Verify --dump-textures exported individual RGBA PNGs + manifest.csv, then create
    // a custom HD PBR replacement texture for the boss armor and re-render Path Tracing!
    std::fprintf(stderr, "[demo] dumped %zu unique VDP1 sprites to %s\n", tp.dumped_count(), dump_path.c_str());
    if (tp.dumped_count() < 4) {
        std::fprintf(stderr, "[demo] ERROR: expected >= 4 dumped sprites!\n");
        return 1;
    }

    // Create custom HD 128x128 golden-carbon PBR replacement for the first dumped 32x32 sprite (boss)
    fs::create_directories(pack_path);
    std::vector<uint32_t> boss_rgba;
    int bw = 0, bh = 0;
    TexPack::decode_vdp1_sprite(cmds[0], vram, nullptr, 0, boss_rgba, bw, bh);
    const uint64_t boss_hash = TexPack::hash_vdp1_sprite(cmds[0], boss_rgba.data(), bw, bh);
    {
        const int S = 128;
        std::vector<uint8_t> alb((size_t)S * S * 4u), emi((size_t)S * S * 4u);
        for (int y = 0; y < S; y++) {
            for (int x = 0; x < S; x++) {
                const size_t i = ((size_t)y * S + x) * 4u;
                const float r = std::hypot((float)x - 63.5f, (float)y - 63.5f);
                const bool seam = (x % 32 < 2) || (y % 32 < 2);
                const bool rivet = ((x % 32 == 5 || x % 32 == 27) && (y % 32 == 5 || y % 32 == 27));
                if (r < 22.0f) {
                    alb[i+0] = 0; alb[i+1] = 245; alb[i+2] = 255; alb[i+3] = 255;
                    emi[i+0] = 0; emi[i+1] = 245; emi[i+2] = 255; emi[i+3] = 255;
                } else if (seam) {
                    alb[i+0] = 24; alb[i+1] = 28; alb[i+2] = 38; alb[i+3] = 255;
                    emi[i+0] = 0; emi[i+1] = 0; emi[i+2] = 0; emi[i+3] = 0;
                } else if (rivet) {
                    alb[i+0] = 235; alb[i+1] = 195; alb[i+2] = 85; alb[i+3] = 255;
                    emi[i+0] = 0; emi[i+1] = 0; emi[i+2] = 0; emi[i+3] = 0;
                } else {
                    const uint8_t weave = (uint8_t)(((x / 4 + y / 4) & 1) ? 16 : 0);
                    alb[i+0] = (uint8_t)(165 + weave);
                    alb[i+1] = (uint8_t)(132 + weave);
                    alb[i+2] = (uint8_t)(64 + weave);
                    alb[i+3] = 255;
                    emi[i+0] = 0; emi[i+1] = 0; emi[i+2] = 0; emi[i+3] = 0;
                }
            }
        }
        char hstr[32];
        std::snprintf(hstr, sizeof hstr, "%016llx", (unsigned long long)boss_hash);
        fh_image_save_png((fs::path(pack_path) / (std::string(hstr) + ".png")).string().c_str(), alb.data(), S, S);
        fh_image_save_png((fs::path(pack_path) / (std::string(hstr) + "_emissive.png")).string().c_str(), emi.data(), S, S);
        if (FILE* mf = std::fopen((fs::path(pack_path) / "materials.ini").string().c_str(), "w")) {
            std::fprintf(mf, "[%s]\nsurface=hull\nmetallic=0.92\nroughness=0.18\nemissive_strength=3.5\n", hstr);
            std::fclose(mf);
        }
    }

    tp.clear();
    tp.enabled = true;
    tp.dump_dir.clear();
    ReFrameConfig cfg;
    cfg.render_mode = 3; // Path Tracing
    cfg.quality = 2;
    cfg.auto_pbr = true;
    cfg.bloom = 0.70f;
    cfg.exposure = 1.05f;
    gpu.set_reframe(cfg);
    for (int it = 0; it < 6; it++) {
        SDL_GPUCommandBuffer* cb = SDL_AcquireGPUCommandBuffer(dev);
        gpu.render(cb, log);
        SDL_GPUFence* f = SDL_SubmitGPUCommandBufferAndAcquireFence(cb);
        SDL_WaitForGPUFences(dev, true, &f, 1);
        SDL_ReleaseGPUFence(dev, f);
    }
    gpu.read_output(pic);
    const std::string cpng = (fs::path(out_dir) / "demo_custom_tex_pt.png").string();
    write_png_from_xrgb(cpng.c_str(), pic.data(), gpu.out_w(), gpu.out_h());
    std::fprintf(stderr, "[demo] custom HD PBR texture pack loaded=%zu -> %s\n", tp.loaded_count(), cpng.c_str());

    // Split-screen comparison (Original left | Path Tracing + Custom PBR right)
    cfg.compare_split = gpu.out_w() / 2;
    gpu.set_reframe(cfg);
    {
        SDL_GPUCommandBuffer* cb = SDL_AcquireGPUCommandBuffer(dev);
        gpu.render(cb, log);
        SDL_GPUFence* f = SDL_SubmitGPUCommandBufferAndAcquireFence(cb);
        SDL_WaitForGPUFences(dev, true, &f, 1);
        SDL_ReleaseGPUFence(dev, f);
    }
    gpu.read_output(pic);
    const std::string spng = (fs::path(out_dir) / "demo_split_compare.png").string();
    write_png_from_xrgb(spng.c_str(), pic.data(), gpu.out_w(), gpu.out_h());
    std::fprintf(stderr, "[demo] split comparison -> %s\n", spng.c_str());

    gpu.shutdown();
    vlog_destroy(log);
    return tp.loaded_count() >= 1 ? 0 : 1;
}

int main(int argc, char** argv) {
    const char *disc_path = nullptr, *bios = nullptr, *out = ".";
    const char *tex_dir = nullptr, *dump_dir = nullptr, *reframe_in_dir = nullptr, *load_state = nullptr;
    int frames = 600, scale = 1, check = 0, check_every = 1, snap_every = 0, snap_from = 0, nsnaps = 0, snaps[64];
    bool fmv_smooth = true, demo_scene = false, snap_png = false;
    int xbr = 0, crt = 0, crt_w = 0, crt_h = 0;
    ReFrameConfig rf_cfg;
    struct { int from, to; uint16_t bit; } press[64];
    int npress = 0;
    for (int i = 1; i < argc; i++) {
        if (!std::strcmp(argv[i], "--frames") && i + 1 < argc) frames = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--scale") && i + 1 < argc) scale = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--bios") && i + 1 < argc) bios = argv[++i];
        else if (!std::strcmp(argv[i], "--check")) check = 1;
        else if (!std::strcmp(argv[i], "--check-every") && i + 1 < argc) check_every = std::max(1, std::atoi(argv[++i]));
        else if (!std::strcmp(argv[i], "--snap-every") && i + 1 < argc) snap_every = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--snap-from") && i + 1 < argc) snap_from = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--snap-png")) snap_png = true;
        else if (!std::strcmp(argv[i], "--load-state") && i + 1 < argc) load_state = argv[++i];
        else if (!std::strcmp(argv[i], "--snap") && i + 1 < argc && nsnaps < 64) snaps[nsnaps++] = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--out") && i + 1 < argc) out = argv[++i];
        else if (!std::strcmp(argv[i], "--no-fmv-smooth")) fmv_smooth = false;
        else if (!std::strcmp(argv[i], "--demo-scene")) demo_scene = true;
        else if (!std::strcmp(argv[i], "--reframe-dir") && i + 1 < argc) reframe_in_dir = argv[++i];
        else if (!std::strcmp(argv[i], "--textures") && i + 1 < argc) tex_dir = argv[++i];
        else if (!std::strcmp(argv[i], "--dump-textures") && i + 1 < argc) dump_dir = argv[++i];
        else if (!std::strcmp(argv[i], "--compare-split") && i + 1 < argc) rf_cfg.compare_split = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--render-mode") && i + 1 < argc) {
            const char* m = argv[++i];
            if (!std::strcmp(m, "original") || !std::strcmp(m, "0")) rf_cfg.render_mode = 0;
            else if (!std::strcmp(m, "pbr") || !std::strcmp(m, "1")) rf_cfg.render_mode = 1;
            else if (!std::strcmp(m, "rt") || !std::strcmp(m, "2")) rf_cfg.render_mode = 2;
            else if (!std::strcmp(m, "pt") || !std::strcmp(m, "3")) rf_cfg.render_mode = 3;
        } else if (!std::strcmp(argv[i], "--rt-quality") && i + 1 < argc) {
            const char* q = argv[++i];
            if (!std::strcmp(q, "low") || !std::strcmp(q, "0")) rf_cfg.quality = 0;
            else if (!std::strcmp(q, "med") || !std::strcmp(q, "medium") || !std::strcmp(q, "1")) rf_cfg.quality = 1;
            else if (!std::strcmp(q, "high") || !std::strcmp(q, "2")) rf_cfg.quality = 2;
        } else if (!std::strcmp(argv[i], "--tex-tier") && i + 1 < argc) {
            const char* t = argv[++i];
            if (!std::strcmp(t, "1080p") || !std::strcmp(t, "0")) rf_cfg.tex_tier = 0;
            else if (!std::strcmp(t, "2k") || !std::strcmp(t, "1")) rf_cfg.tex_tier = 1;
            else if (!std::strcmp(t, "4k") || !std::strcmp(t, "2")) rf_cfg.tex_tier = 2;
        } else if (!std::strcmp(argv[i], "--output-res") && i + 1 < argc) {
            const char* r = argv[++i];
            if (!std::strcmp(r, "native") || !std::strcmp(r, "0")) rf_cfg.output_res = 0;
            else if (!std::strcmp(r, "1080p") || !std::strcmp(r, "1")) rf_cfg.output_res = 1;
            else if (!std::strcmp(r, "2k") || !std::strcmp(r, "1440p") || !std::strcmp(r, "2")) rf_cfg.output_res = 2;
            else if (!std::strcmp(r, "4k") || !std::strcmp(r, "2160p") || !std::strcmp(r, "3")) rf_cfg.output_res = 3;
        } else if (!std::strcmp(argv[i], "--widescreen")) {
            rf_cfg.widescreen = true;
        } else if (!std::strcmp(argv[i], "--bloom") && i + 1 < argc) {
            rf_cfg.bloom = (float)std::atof(argv[++i]);
        } else if (!std::strcmp(argv[i], "--exposure") && i + 1 < argc) {
            rf_cfg.exposure = (float)std::atof(argv[++i]);
        }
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

    if (!SDL_Init(SDL_INIT_VIDEO)) { std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError()); return 77; }
    SDL_GPUShaderFormat fmts = SDL_GPU_SHADERFORMAT_SPIRV;
#ifdef FH_HAVE_MSL
    fmts |= SDL_GPU_SHADERFORMAT_MSL;
#endif
    SDL_GPUDevice* dev = SDL_CreateGPUDevice(fmts, false, nullptr);
    if (!dev) { std::fprintf(stderr, "no GPU device: %s\n", SDL_GetError()); return 77; }   // 77: ctest skips
    std::fprintf(stderr, "gpu: %s, scale %d\n", SDL_GetGPUDeviceDriver(dev), scale);

    if (demo_scene) {
        const int rc = run_demo_scene(dev, scale, out);
        SDL_DestroyGPUDevice(dev);
        SDL_Quit();
        return rc;
    }

    if (reframe_in_dir) {
        fs::create_directories(out);
        std::vector<fs::path> files;
        for (const auto& ent : fs::directory_iterator(reframe_in_dir)) {
            if (ent.is_regular_file() && ent.path().extension() == ".png") files.push_back(ent.path());
        }
        std::sort(files.begin(), files.end());
        GpuVideo gpu;
        if (!gpu.init(dev, std::max(scale, 2))) { std::fprintf(stderr, "gpu init: %s\n", SDL_GetError()); return 1; }
        gpu.set_reframe(rf_cfg);
        std::vector<uint32_t> pic;
        for (const fs::path& fp : files) {
            int iw = 0, ih = 0;
            uint8_t* raw = fh_image_load(fp.string().c_str(), &iw, &ih);
            if (!raw) continue;
            SDL_GPUCommandBuffer* cb = SDL_AcquireGPUCommandBuffer(dev);
            gpu.render_reframe_image(cb, raw, iw, ih);
            SDL_GPUFence* f = SDL_SubmitGPUCommandBufferAndAcquireFence(cb);
            SDL_WaitForGPUFences(dev, true, &f, 1);
            SDL_ReleaseGPUFence(dev, f);
            fh_image_free(raw);
            gpu.read_output(pic);
            const std::string dst = (fs::path(out) / fp.filename()).string();
            write_png_from_xrgb(dst.c_str(), pic.data(), gpu.out_w(), gpu.out_h());
        }
        std::fprintf(stderr, "[reframe-dir] processed %zu frames (mode=%d) -> %s\n", files.size(), rf_cfg.render_mode, out);
        gpu.shutdown();
        SDL_DestroyGPUDevice(dev);
        SDL_Quit();
        return 0;
    }

    if (!disc_path) {
        std::fprintf(stderr, "usage: fhgpu disc.cue [options]  |  fhgpu --demo-scene [--scale N] [--out DIR]\n");
        SDL_DestroyGPUDevice(dev);
        SDL_Quit();
        return 2;
    }

    static disc_t disc;
    char err[256];
    if (disc_open(&disc, disc_path, err, sizeof err)) { std::fprintf(stderr, "%s\n", err); return 1; }
    saturn_t* s = saturn_create_ex(&disc, nullptr, bios, err, sizeof err);
    if (!s) { std::fprintf(stderr, "%s\n", err); return 1; }
    if (native_attach(s, NATIVE_ON, err, sizeof err)) std::fprintf(stderr, "interpreter only: %s\n", err);
    if (load_state && saturn_load_state(s, load_state, err, sizeof err)) {
        std::fprintf(stderr, "load-state %s: %s\n", load_state, err);
        return 1;
    }

    GpuVideo gpu;
    if (!gpu.init(dev, scale)) { std::fprintf(stderr, "gpu renderer: %s\n", SDL_GetError()); return 1; }
    gpu.set_fmv_smooth(fmv_smooth);
    TexPack tex_pack;
    if (tex_dir) { tex_pack.pack_dir = tex_dir; tex_pack.enabled = true; }
    if (dump_dir) tex_pack.dump_dir = dump_dir;
    tex_pack.set_tier(rf_cfg.tex_tier);
    if (tex_pack.enabled && rf_cfg.render_mode >= 1) tex_pack.preload_pack();
    gpu.set_tex_pack(&tex_pack);
    gpu.set_reframe(rf_cfg);

    video_log_t* log = vlog_create();
    vlog_attach(s, log);
    v1_replay_t rep;
    if (check && v1_replay_init(&rep, scale)) { std::fprintf(stderr, "out of memory\n"); return 1; }

    long bad_frames = 0, checked = 0;
    double t_machine = 0, t_prep = 0, t_gpu = 0, worst_total = 0;
    size_t max_jobs = 0, max_entries = 0;
    std::vector<uint32_t> pic;
    std::vector<uint16_t> fbw;
    GameTelemetry tel;
    TelemetryReader treader;
    using clk = std::chrono::steady_clock;
    for (int f = 0; f < frames && !s->quit; f++) {
        uint16_t pad = 0xFFFF;
        for (int k = 0; k < npress; k++) if (f >= press[k].from && f <= press[k].to) pad &= (uint16_t)~press[k].bit;
        saturn_set_pad(s, 0, pad);
        const auto t0 = clk::now();
        saturn_run_frame(s);
        treader.update(s->wram_hi, tel, pad);
        {
            RfTelemetryHints rf_hints;
            rf_hints.valid = tel.valid;
            rf_hints.stage = tel.stage;
            rf_hints.boss_phase = tel.boss_phase;
            rf_hints.overweapon_active = tel.overweapon_active;
            rf_hints.overweapon_energy = tel.overweapon_energy;
            rf_hints.weapon_flare = tel.weapon_flare;
            rf_hints.hit_flare = tel.hit_flare;
            gpu.set_telemetry(rf_hints);
        }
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
                if (scale == 1 && rf_cfg.render_mode == 0 && composed && gpu.read_output(pic)) {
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
        bool snap = snap_every && f >= snap_from && ((f - snap_from) % snap_every == 0);
        for (int k = 0; k < nsnaps; k++) snap |= snaps[k] == f;
        if (snap && (shown ? gpu.read_texture(shown, pw, ph, pic) : gpu.read_output(pic))) {
            fs::create_directories(out);
            char p[1200];
            if (snap_png) {
                std::snprintf(p, sizeof p, "%s/g%05d.png", out, f);
                write_png_from_xrgb(p, pic.data(), shown ? pw : gpu.out_w(), shown ? ph : gpu.out_h());
            } else {
                std::snprintf(p, sizeof p, "%s/g%05d.ppm", out, f);
                write_ppm(p, pic.data(), shown ? pw : gpu.out_w(), shown ? ph : gpu.out_h());
            }
        }
        vlog_clear(log);
    }
    const double n = frames > 0 ? frames : 1;
    const double avg_total = (t_machine + t_prep + t_gpu) / n;
    std::fprintf(stderr, "frames %d (%dx%d, RT %dx%d, tier=%s, loaded_tex=%zu): machine %.2f ms, prep %.2f ms, GPU %.2f ms => %.2f ms/frame (%.1f FPS); worst %.2f ms\n",
                 frames, gpu.out_w(), gpu.out_h(), gpu.rt_w(), gpu.rt_h(), TexPack::tier_name(rf_cfg.tex_tier),
                 tex_pack.loaded_count(), t_machine / n, t_prep / n, t_gpu / n, avg_total,
                 avg_total > 0.01 ? 1000.0 / avg_total : 0.0, worst_total);
    std::fprintf(stderr, "most jobs in a frame %zu, tile entries %zu\n", max_jobs, max_entries);
    if (check) std::fprintf(stderr, "check x%d: %ld frames checked, %ld with differences\n", scale, checked, bad_frames);
    gpu.shutdown();
    SDL_DestroyGPUDevice(dev);
    SDL_Quit();
    return check && bad_frames ? 1 : 0;
}
