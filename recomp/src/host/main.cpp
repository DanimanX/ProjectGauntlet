// ProjectGauntlet recomp host: Thunder Force V (Sega Saturn) running as native code.
// Window, input, settings, in-game menu and the illustrated 16:9 bezel. The Saturn machine
// (SH-2 recompiled code + interpreter fallback, VDP1/VDP2 renderers, SCSP, CD HLE) plugs in
// behind this; until it does, the game area shows a test card.
#define RG_SDL_MAIN 1
#include "sdl_compat.h"
#include <algorithm>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
extern "C" {
#include "disc.h"
#include "native.h"
#include "saturn.h"
#include "saturn_video.h"
}
#include "bezel.h"
#ifdef FH_HAVE_GPU
#include "gpu_video.h"
extern "C" {
#include "video_log.h"
}
#endif
#include "menu.h"
#include "settings.h"
#include "telemetry.h"
#include "touch_pad.h"
#include "audio_remaster.h"
#include "cdda_player.h"
#include "subtitles.h"
#include "tex_pack.h"
#ifdef __ANDROID__
#include <android/log.h>
#include <jni.h>
#endif
#ifdef __SWITCH__
#include <switch.h>
#ifdef FH_SWITCH_VULKAN
#include "switch_vk.h"
#endif
#endif
#ifndef FH_VERSION
#define FH_VERSION "dev"
#endif

namespace fs = std::filesystem;

static const char* const kNotice =
    "ProjectGauntlet recompiles the program of Thunder Force V (Sega Saturn, Japan T-1811G). It does NOT include the game:\n"
    "you need your own original disc, dumped to a .cue/.bin (or .iso) image, and must supply it yourself.\n"
    "Nothing derived from the disc is shipped; do not redistribute disc images.\n";

static bool has_ext(const std::string& p, const char* ext) {
    if (p.size() < std::strlen(ext)) return false;
    std::string tail = p.substr(p.size() - std::strlen(ext));
    for (char& c : tail) c = (char)std::tolower((unsigned char)c);
    return tail == ext;
}

static bool is_undub_name(const std::string& p) {
    std::string lo = p;
    for (char& c : lo) c = (char)std::tolower((unsigned char)c);
    return lo.find("undub") != std::string::npos;
}

static std::string find_disc(const Settings& st, int argc, char** argv) {
    for (int i = 1; i < argc; i++)
        if (argv[i][0] != '-' && (has_ext(argv[i], ".cue") || has_ext(argv[i], ".iso"))) return argv[i];
    if (!st.disc.empty()) return st.disc;
    std::string fallback;
    for (const char* dir : {".", "disc", "roms"}) {
        std::error_code ec;
        for (const auto& e : fs::directory_iterator(dir, ec)) {
            if (!e.is_regular_file() || !has_ext(e.path().string(), ".cue")) continue;
            const std::string p = e.path().string();
            if (st.audio_lang == 0 && is_undub_name(p)) return p;  // prefer Undub for default Japanese audio
            if (fallback.empty()) fallback = p;
        }
    }
    return fallback;
}

// Look for a complementary disc (Undub when primary is USA, or USA when primary is Undub)
// so Audio Language can switch live between Japanese and English voices/FMVs.
static std::string find_alt_disc(const Settings& st, const std::string& primary_path, bool primary_is_undub) {
    if (!st.alt_disc.empty() && st.alt_disc != primary_path) return st.alt_disc;
    std::vector<fs::path> dirs = {".", "disc", "roms"};
    std::error_code ec;
    fs::path pdir = fs::path(primary_path).parent_path();
    if (!pdir.empty()) {
        dirs.push_back(pdir);
        if (pdir.has_parent_path()) dirs.push_back(pdir.parent_path());
    }
    for (const fs::path& d : dirs) {
        for (const auto& e : fs::directory_iterator(d, ec)) {
            if (e.is_directory(ec)) {
                for (const auto& sub : fs::directory_iterator(e.path(), ec)) {
                    if (!sub.is_regular_file(ec) || !has_ext(sub.path().string(), ".cue")) continue;
                    const std::string sp = sub.path().string();
                    if (sp == primary_path) continue;
                    if (primary_is_undub != is_undub_name(sp)) return sp;
                }
            } else if (e.is_regular_file(ec) && has_ext(e.path().string(), ".cue")) {
                const std::string sp = e.path().string();
                if (sp == primary_path) continue;
                if (primary_is_undub != is_undub_name(sp)) return sp;
            }
        }
    }
    return {};
}

// Packaged builds (FH_PACKAGE: AppImage, macOS app, Windows zip, PortMaster) keep settings.ini,
// save states, backup RAM and disc/ in one folder of their own, whatever folder they were
// started from: next to the executable when portable.txt or settings.ini is there (Windows zip,
// PortMaster), otherwise the user's data folder (SDL_GetPrefPath). Paths given on the command
// line are made absolute first. Development builds stay in the working folder.
static std::string g_data_dir;
static std::vector<std::string> g_abs_args;
#ifdef __ANDROID__
static void android_extract_asset(const char* asset_rel, const fs::path& dst) {
    std::error_code ec;
    if (fs::exists(dst, ec) && fs::file_size(dst, ec) > 0) return;
    SDL_IOStream* io = SDL_IOFromFile(asset_rel, "rb");
    if (!io) return;
    Sint64 sz = SDL_GetIOSize(io);
    if (sz > 0 && sz < 16 * 1024 * 1024) {
        std::vector<uint8_t> buf((size_t)sz);
        if (SDL_ReadIO(io, buf.data(), (size_t)sz) == (size_t)sz) {
            fs::create_directories(dst.parent_path(), ec);
            if (FILE* f = std::fopen(dst.string().c_str(), "wb")) {
                std::fwrite(buf.data(), 1, buf.size(), f);
                std::fclose(f);
            }
        }
    }
    SDL_CloseIO(io);
}
#endif

#ifdef __ANDROID__
#include <cstdarg>
static void fh_log_info(const char* fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    std::fprintf(stderr, "%s\n", buf);
    __android_log_print(ANDROID_LOG_INFO, "ProjectGauntlet", "%s", buf);
}
#else
#include <cstdarg>
static void fh_log_info(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    std::vfprintf(stderr, fmt, ap);
    std::fputc('\n', stderr);
    va_end(ap);
}
#endif

static void enter_data_dir(int& argc, char**& argv) {
#ifdef __ANDROID__
    std::error_code ec;
    const char* ext = SDL_GetAndroidExternalStoragePath();
    const char* intr = SDL_GetAndroidInternalStoragePath();
    const char* root = (ext && ext[0]) ? ext : (intr && intr[0] ? intr : nullptr);
    if (root) {
        fs::path dir(root);
        fs::create_directories(dir / "disc", ec);
        fs::create_directories(dir / "bios", ec);
        fs::create_directories(dir / "states", ec);
        fs::create_directories(dir / "textures/1080p", ec);
        fs::create_directories(dir / "textures/2k", ec);
        fs::create_directories(dir / "textures/4k", ec);
        fs::create_directories(dir / "assets/bezel", ec);
        android_extract_asset("bezel/gauntlet_16x9.ini", dir / "assets/bezel/gauntlet_16x9.ini");
        android_extract_asset("bezel/gauntlet_16x9.jpg", dir / "assets/bezel/gauntlet_16x9.jpg");
        fs::current_path(dir, ec);
        if (!ec) g_data_dir = dir.string();
    }
    (void)argc; (void)argv;
#elif defined(__SWITCH__)
    std::error_code ec;
    fs::path dir = "sdmc:/switch/ProjectGauntlet";
    if (argc > 0 && argv && argv[0] && std::strncmp(argv[0], "sdmc:/", 6) == 0) {
        fs::path p = fs::path(argv[0]).parent_path();
        if (!p.empty()) dir = p;
    }
    fs::create_directories(dir / "disc", ec);
    fs::create_directories(dir / "bios", ec);
    fs::create_directories(dir / "states", ec);
    fs::current_path(dir, ec);
    if (!ec) g_data_dir = dir.string();
    (void)argc; (void)argv;
#elif defined(FH_PACKAGE)
    std::error_code ec;
    const char* base = SDL_GetBasePath();
    fs::path exe = base ? fs::path(base) : fs::current_path(ec);
    fs::path dir;
    if (fs::exists(exe / "portable.txt", ec) || fs::exists(exe / "settings.ini", ec)) {
        dir = exe;
    } else if (char* pref = SDL_GetPrefPath("ProjectGauntlet", "ProjectGauntlet")) {
        dir = pref;
        SDL_free(pref);
    } else {
        return;
    }
    g_abs_args.assign(argv, argv + argc);
    for (size_t i = 1; i < g_abs_args.size(); i++) {
        std::string& a = g_abs_args[i];
        const std::string& prev = g_abs_args[i - 1];
        const bool out_path = prev == "--screenshot" || prev == "--record" || prev == "--pad-log" ||
                              prev == "--events" || prev == "--load-state";
        if (!a.empty() && a[0] != '-' && (out_path || fs::exists(a, ec))) a = fs::absolute(a, ec).string();
    }
    static std::vector<char*> ptrs;
    ptrs.clear();
    for (std::string& a : g_abs_args) ptrs.push_back(a.data());
    ptrs.push_back(nullptr);
    argv = ptrs.data();
    fs::create_directories(dir / "disc", ec);
    fs::current_path(dir, ec);
    if (!ec) g_data_dir = dir.string();
#else
    (void)argc; (void)argv;
#endif
}

// No disc found: say where it goes and, with SDL3 / Android, offer a picker. Returns the chosen path.
static std::string ask_for_disc() {
#ifdef __ANDROID__
    if (JNIEnv* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv())) {
        jobject act = static_cast<jobject>(SDL_GetAndroidActivity());
        if (act) {
            jclass cls = env->GetObjectClass(act);
            jmethodID mid = cls ? env->GetMethodID(cls, "pickAndCopyDiscFolder", "()Ljava/lang/String;") : nullptr;
            std::string chosen;
            if (mid) {
                jstring jpath = static_cast<jstring>(env->CallObjectMethod(act, mid));
                if (env->ExceptionCheck()) {
                    env->ExceptionClear();
                } else if (jpath) {
                    if (const char* utf = env->GetStringUTFChars(jpath, nullptr)) {
                        chosen = utf;
                        env->ReleaseStringUTFChars(jpath, utf);
                    }
                    env->DeleteLocalRef(jpath);
                }
            }
            if (cls) env->DeleteLocalRef(cls);
            env->DeleteLocalRef(act);
            return chosen;
        }
    }
    return "";
#else
    const std::string where = g_data_dir.empty() ? std::string("disc/ next to the executable")
                                                 : (fs::path(g_data_dir) / "disc").string();
    const std::string text =
        "ProjectGauntlet needs your own Thunder Force V (Japan, T-1811G) disc, dumped to a .cue/.bin image.\n"
        "Nothing from the game is included.\n\nChoose the .cue file, or put the image in:\n" + where;
    if (!SDL_Init(SDL_INIT_VIDEO)) return "";
#ifndef RG_SDL2
    const SDL_MessageBoxButtonData buttons[] = {
        {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "Choose disc..."},
        {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Quit"},
    };
    SDL_MessageBoxData box{};
    box.flags = SDL_MESSAGEBOX_INFORMATION;
    box.title = "ProjectGauntlet: disc not found";
    box.message = text.c_str();
    box.numbuttons = 2;
    box.buttons = buttons;
    int pressed = 0;
    if (!SDL_ShowMessageBox(&box, &pressed) || pressed != 1) return "";
    struct Pick { bool done = false; std::string path; } pick;
    static const SDL_DialogFileFilter filters[] = {{"Disc image (.cue, .iso)", "cue;iso"}};
    SDL_ShowOpenFileDialog(
        [](void* ud, const char* const* list, int) {
            Pick* p = (Pick*)ud;
            if (list && list[0]) p->path = list[0];
            p->done = true;
        },
        &pick, nullptr, filters, 1, g_data_dir.empty() ? nullptr : g_data_dir.c_str(), false);
    while (!pick.done) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {}
        SDL_Delay(10);
    }
    return pick.path;
#else
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "ProjectGauntlet: disc not found", text.c_str(), nullptr);
    return "";
#endif
#endif
}

static std::vector<std::string> asset_dirs(const char* argv0) {
    std::vector<std::string> d = {"assets/bezel"};
    fs::path exe = fs::path(argv0).parent_path();
    if (!exe.empty()) d.push_back((exe / "assets/bezel").string());
    if (const char* base = SDL_GetBasePath()) {                 // packaged builds: next to the executable,
        d.push_back((fs::path(base) / "assets/bezel").string());           // in a macOS bundle's Resources,
        d.push_back((fs::path(base) / "../Resources/assets/bezel").string());
        d.push_back((fs::path(base) / "../share/projectgauntlet/assets/bezel").string());
    }
#ifdef FH_ASSET_DIR
    d.push_back(std::string(FH_ASSET_DIR) + "/bezel");
#endif
    return d;
}

// Opens the disc, checks it is the build this recompilation targets and prints what it found.
static bool open_disc(disc_t& d, const std::string& path, bool verbose) {
    char err[512];
    if (disc_open(&d, path.c_str(), err, sizeof err)) {
        std::fprintf(stderr, "FireHearth: %s\n", err);
        return false;
    }
    char name[64];
    uint32_t lba = 0, size = 0;
    if (disc_boot_file(&d, name, sizeof name, &lba, &size)) {
        std::fprintf(stderr, "FireHearth: %s has no boot executable\n", path.c_str());
        disc_close(&d);
        return false;
    }
    uint8_t* boot = disc_load(&d, lba, size);
    const uint32_t crc = boot ? disc_crc32(boot, size) : 0;
    std::free(boot);
    if (verbose) {
        std::printf("disc: %s\n  %s %s %s area %s \"%s\"\n  tracks: %d (", path.c_str(), d.ip.product, d.ip.version,
                    d.ip.date, d.ip.area, d.ip.title, d.ntracks);
        int audio = 0;
        for (int i = 0; i < d.ntracks; i++) audio += d.track[i].audio;
        std::printf("1 data, %d CD-DA)\n  boot: %s, %u bytes, crc32 %08x\n", audio, name, size, crc);
    }
    if (crc != DISC_BOOT_CRC32_USA) {
        std::fprintf(stderr, "ProjectGauntlet: this disc's program (crc32 %08x) is not the Japan release (T-1811G) the\n"
                             "recompiled code was built from. Only that version is supported.\n", crc);
        disc_close(&d);
        return false;
    }
    return true;
}

static SDL_FRect plain_game_rect(int ow, int oh, int aspect) {
    if (aspect == 2) return SDL_FRect{0, 0, (float)ow, (float)oh}; // Full Screen: resize up to fill entire screen
    if (aspect == 3) {                                             // 16:9 Widescreen
        float h = (float)oh, w = h * 16.0f / 9.0f;
        if (w > (float)ow) { w = (float)ow; h = w * 9.0f / 16.0f; }
        return SDL_FRect{std::floor(((float)ow - w) * 0.5f), std::floor(((float)oh - h) * 0.5f), std::floor(w), std::floor(h)};
    }
    float h = (float)oh, w = h * 4.0f / 3.0f;
    if (w > (float)ow) { w = (float)ow; h = w * 0.75f; }
    if (aspect == 1) {                        // whole multiples of the 224 source lines
        const int n = std::max(1, (int)(h / SAT_HEIGHT));
        h = (float)(n * SAT_HEIGHT);
        w = h * 4.0f / 3.0f;
    }
    return SDL_FRect{std::floor(((float)ow - w) * 0.5f), std::floor(((float)oh - h) * 0.5f), w, h};
}

// Renders one complete output picture: bezel art, game, bezel effects, scanlines, overlays.
struct Frame {
    BezelRenderer bezel;
    SDL_Texture* game = nullptr;
    int gw = SAT_WIDTH, gh = SAT_HEIGHT;      // size of the current game picture
    int tex_w = 0, tex_h = 0;
    bool live = false;                        // a machine is supplying pictures
    std::vector<uint32_t> px = std::vector<uint32_t>((size_t)SAT_WIDTH * SAT_HEIGHT);

    // Latest picture from the VDP2 (0x00RRGGBB, w x h).
    const uint32_t* direct_px = nullptr;
    void set_picture(const uint32_t* src, int w, int h, bool zero_copy = false) {
        if (!src || w <= 0 || h <= 0) return;
        gw = w; gh = h; live = true;
        if (zero_copy) { direct_px = src; return; }
        direct_px = nullptr;
        px.resize((size_t)w * h);
        for (size_t i = 0; i < px.size(); i++) px[i] = 0xFF000000u | src[i];
    }

    // Where the game picture goes for this output size.
    SDL_FRect game_rect(int ow, int oh, const Settings& st) const {
        BezelConfig bc;
        bc.enabled = st.bezel; bc.anim = st.bezel_anim; bc.hud = st.bezel_hud; bc.scanlines = st.scanlines;
        return bezel.is_active(ow, oh, bc) ? bezel.compute_game_rect(ow, oh, bc) : plain_game_rect(ow, oh, st.aspect);
    }

    // gpu_pic: the GPU renderer's picture (already filtered); nullptr = the software picture.
    // gpu_crt: the CRT look is already in gpu_pic, so no scanlines are drawn over it.
    void draw(SDL_Renderer* ren, int ow, int oh, const Settings& st, const GameTelemetry& tel, float t,
              SDL_Texture* gpu_pic = nullptr, bool gpu_crt = false, const SubtitleEngine* subs = nullptr) {
        SDL_Texture* pic = gpu_pic;
        if (!pic) {
            if (!live && !game) sat_test_card(px.data());
            if (!game || tex_w != gw || tex_h != gh) {
                if (game) SDL_DestroyTexture(game);
                game = SDL_CreateTexture(ren, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, gw, gh);
                tex_w = gw; tex_h = gh;
            }
            SDL_UpdateTexture(game, nullptr, direct_px ? direct_px : px.data(), gw * 4);
            pic = game;
        }
        SDL_SetTextureScaleMode(pic, st.linear ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);

        BezelConfig bc;
        bc.enabled = st.bezel; bc.anim = st.bezel_anim; bc.hud = st.bezel_hud; bc.scanlines = st.scanlines;
        SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
        SDL_RenderClear(ren);
        SDL_FRect dst = game_rect(ow, oh, st);
        bezel.render_back(ren, ow, oh, bc);
        SDL_RenderTexture(ren, pic, nullptr, &dst);
        if (!gpu_crt) draw_scanlines(ren, dst, gh, st.scanlines);
        if (subs) subs->render(ren, dst);
        bezel.render_front(ren, ow, oh, tel, bc, t);
        if (live || gpu_pic) return;

        // Without a machine (bezel preview): caption inside the game area.
        const int k = std::max(1, (int)(dst.h / 240.0f));
        SDL_SetRenderScale(ren, (float)k, (float)k);
        SDL_SetRenderDrawColor(ren, 255, 255, 255, 255);
        const char* msg = "Bezel preview: no game running";
        SDL_RenderDebugText(ren, (dst.x + dst.w * 0.5f) / (float)k - 4.0f * (float)std::strlen(msg),
                            (dst.y + dst.h * 0.88f) / (float)k, msg);
        SDL_SetRenderScale(ren, 1.0f, 1.0f);
    }
    void release() {
        if (game) { SDL_DestroyTexture(game); game = nullptr; }
        bezel.release();
    }
};

// Saturn standard pad word (active low): keyboard and every connected gamepad, OR-ed together,
// through the bindings in settings.ini (input_map.h); the left stick also drives the D-pad.
static bool pad_input_down(SDL_Gamepad* g, int p) {
    if (p == kPadL2) return SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > 16000;
    if (p == kPadR2) return SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 16000;
    return p >= 0 && p < 15 && SDL_GetGamepadButton(g, (SDL_GamepadButton)p);
}

// Keys held, kept from the key events (SDL releases every key when the window loses focus),
// so that --events scripts drive the pad exactly like a player.
static bool g_keys[SDL_SCANCODE_COUNT];

static uint16_t read_gamepad(SDL_Gamepad* g, const Settings& st) {
    uint16_t on = 0;
    for (int b = 0; b < SB_COUNT; b++)
        if (pad_input_down(g, st.pad[b])) on |= kSatButtons[b].bit;
    const int ax = SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTX), ay = SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTY);
    if (ax > 16000) on |= kSatButtons[SB_RIGHT].bit;
    if (ax < -16000) on |= kSatButtons[SB_LEFT].bit;
    if (ay > 16000) on |= kSatButtons[SB_DOWN].bit;
    if (ay < -16000) on |= kSatButtons[SB_UP].bit;
    return on;
}

static uint16_t read_pad_port(const std::vector<SDL_Gamepad*>& pads, const Settings& st, int port) {
    uint16_t on = 0;
    if (port == 0) {
        for (int b = 0; b < SB_COUNT; b++) {
            if (st.key[b].empty()) continue;
            const SDL_Scancode sc = SDL_GetScancodeFromName(st.key[b].c_str());
            if (sc > SDL_SCANCODE_UNKNOWN && sc < SDL_SCANCODE_COUNT && g_keys[sc]) on |= kSatButtons[b].bit;
        }
        if (!pads.empty()) on |= read_gamepad(pads[0], st);
    } else if (port == 1 && pads.size() >= 2) {
        on |= read_gamepad(pads[1], st);
    }
    return (uint16_t)~on;
}

// The Saturn BIOS to boot through: the configured path; "hle" for none; empty to look for
// the user's own dump (USA/Europe BIOS, which boots the USA disc) next to the game and in
// RetroArch's system folder. 512 KiB files only.
static std::string find_bios(const std::string& setting) {
    namespace fs = std::filesystem;
    if (setting == "hle") return {};
    if (!setting.empty()) return setting;
    std::vector<fs::path> dirs = {".", "bios", "system"};
    if (const char* x = std::getenv("XDG_CONFIG_HOME")) dirs.push_back(fs::path(x) / "retroarch/system");
    if (const char* h = std::getenv("HOME")) dirs.push_back(fs::path(h) / ".config/retroarch/system");
    if (const char* a = std::getenv("APPDATA")) dirs.push_back(fs::path(a) / "RetroArch/system");
    for (const fs::path& d : dirs)
        for (const char* n : {"saturn_bios.bin", "mpr-17933.bin", "sega1003.bin"}) {
            std::error_code ec;
            const fs::path p = d / n;
            if (fs::is_regular_file(p, ec) && fs::file_size(p, ec) == 512 * 1024) return p.string();
        }
    return {};
}

#ifdef FH_HAVE_GPU
// The GPU renderer (phase 6): VDP1/VDP2 redrawn at N x by compute shaders, then xBR / CRT.
// The SDL renderer that draws the bezel and the menu runs on the same GPU device.
struct GpuHost {
    SDL_GPUDevice* dev = nullptr;
    GpuVideo video;
    video_log_t* log = nullptr;
    SDL_Texture* tex = nullptr;               // the picture as an SDL texture
    SDL_GPUTexture* wrapped = nullptr;
    int tw = 0, th = 0;
    bool on() const { return log != nullptr; }
    int render_scale(const Settings& st) const { return (st.hd_textures && st.render_mode == 0) ? 1 : st.render_scale; }
    int xbr_scale(const Settings& st) const { return (st.hd_textures && st.render_mode == 0) ? std::max(2, st.render_scale) : 0; }
    static ReFrameConfig make_rf_cfg(const Settings& st) {
        ReFrameConfig cfg;
        cfg.render_mode = st.render_mode;
        cfg.quality = st.rt_quality;
        cfg.tex_tier = st.tex_tier;
        cfg.output_res = st.output_res;
        cfg.widescreen = (st.aspect == 3);
        cfg.auto_pbr = st.pbr_auto_materials;
        cfg.bloom = (float)st.bloom / 100.0f;
        cfg.exposure = (float)st.exposure / 100.0f;
        return cfg;
    }
    bool start(saturn_t* sat, const Settings& st, TexPack* tp) {
        if (!video.init(dev, render_scale(st))) return false;
        video.set_fmv_smooth(st.fmv_upscale);
        video.set_tex_pack(tp);
        video.set_reframe(make_rf_cfg(st));
        log = vlog_create();
        vlog_attach(sat, log);
        return true;
    }
    void apply(saturn_t* sat, const Settings& st) {
        video.set_fmv_smooth(st.fmv_upscale);
        video.set_reframe(make_rf_cfg(st));
        if (video.scale() != render_scale(st)) {
            video.set_scale(render_scale(st));
            vlog_attach(sat, log);                // the new framebuffers start from the machine's
        }
    }
    // The picture to draw at dst (in output pixels), with the filters applied.
    SDL_Texture* picture(SDL_Renderer* ren, SDL_GPUCommandBuffer* cb, const Settings& st, const SDL_FRect& dst) {
        int w = 0, h = 0;
        SDL_GPUTexture* t = video.post(cb, xbr_scale(st), st.scanlines, (int)dst.w, (int)dst.h, w, h);
        if (!t) return nullptr;
        if (!tex || t != wrapped || w != tw || h != th) {
            if (tex) SDL_DestroyTexture(tex);
            SDL_PropertiesID p = SDL_CreateProperties();
            SDL_SetPointerProperty(p, SDL_PROP_TEXTURE_CREATE_GPU_TEXTURE_POINTER, t);
            SDL_SetNumberProperty(p, SDL_PROP_TEXTURE_CREATE_FORMAT_NUMBER, SDL_PIXELFORMAT_ABGR8888);
            SDL_SetNumberProperty(p, SDL_PROP_TEXTURE_CREATE_WIDTH_NUMBER, w);
            SDL_SetNumberProperty(p, SDL_PROP_TEXTURE_CREATE_HEIGHT_NUMBER, h);
            tex = SDL_CreateTextureWithProperties(ren, p);
            SDL_DestroyProperties(p);
            wrapped = t; tw = w; th = h;
        }
        return tex;
    }
    void release() {
        if (tex) SDL_DestroyTexture(tex);
        tex = nullptr;
        video.shutdown();
        if (log) vlog_destroy(log);
        log = nullptr;
    }
};
#endif

static SDL_Renderer* create_renderer(SDL_Window* win, const std::string& pref, void** gpu_dev) {
    SDL_Renderer* ren = nullptr;
    *gpu_dev = nullptr;
#ifdef FH_HAVE_GPU
    if (pref == "auto" || pref == "gpu" || pref == "vulkan" || pref == "metal" || pref == "direct3d12") {
        SDL_PropertiesID props = SDL_CreateProperties();
        SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_SPIRV_BOOLEAN, true);
#ifdef FH_HAVE_MSL
        SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_MSL_BOOLEAN, true);
#endif
        // Relax optional desktop Vulkan features unused by our compute pipeline so
        // Snapdragon (Adreno) and MediaTek Dimensity (ARM Mali / Immortalis) initialize cleanly.
        SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_FEATURE_CLIP_DISTANCE_BOOLEAN, false);
        SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_FEATURE_DEPTH_CLAMPING_BOOLEAN, false);
        SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_FEATURE_INDIRECT_DRAW_FIRST_INSTANCE_BOOLEAN, false);
        SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_FEATURE_ANISOTROPY_BOOLEAN, false);
#ifdef __ANDROID__
        // On Android, require hardware Vulkan acceleration (Adreno / Mali / Immortalis / Xclipse);
        // otherwise fall back cleanly to our native software renderer rather than a CPU Vulkan driver.
        SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_VULKAN_REQUIRE_HARDWARE_ACCELERATION_BOOLEAN, true);
#endif
        if (pref == "vulkan" || pref == "metal" || pref == "direct3d12") {
            SDL_SetStringProperty(props, SDL_PROP_GPU_DEVICE_CREATE_NAME_STRING, pref.c_str());
        }
        SDL_GPUDevice* dev = SDL_CreateGPUDeviceWithProperties(props);
        SDL_DestroyProperties(props);
        if (dev) {
            ren = SDL_CreateGPURenderer(dev, win);
            if (ren) {
                /* Cap swapchain frames-in-flight to 1 (default 2) to eliminate 1-2 frames
                 * (16-33 ms) of GPU presentation queue latency. */
                SDL_SetGPUAllowedFramesInFlight(dev, 1);
                *gpu_dev = (void*)dev;
                return ren;
            }
            fh_log_info("GPU renderer failed: %s (falling back to software renderer)", SDL_GetError());
            SDL_DestroyGPUDevice(dev);
        } else {
            fh_log_info("GPU device unavailable: %s (falling back to software renderer)", SDL_GetError());
        }
    }
#endif
    size_t pos = 0;
    while (!ren && pos <= pref.size()) {
        size_t c = pref.find(',', pos);
        std::string name = pref.substr(pos, c == std::string::npos ? std::string::npos : c - pos);
        if (!name.empty() && name != "auto") ren = SDL_CreateRenderer(win, name.c_str());
        if (c == std::string::npos) break;
        pos = c + 1;
    }
    if (!ren) ren = SDL_CreateRenderer(win, nullptr);
    if (!ren) ren = SDL_CreateRenderer(win, "software");
    return ren;
}

// --bezel-preview out.bmp [--with-menu [--menu-tab N [--menu-sel N]]] [--no-bezel] [--hp a,b,c] [--mp a,b,c]
//   [--active k] [--casting k] [--spells n:s,n:s,n:s] [--time s]: one picture with
// the software renderer, for checking the bezel layout without a display.
static int bezel_preview(int argc, char** argv, const char* out_bmp) {
    Settings st;
    st.bezel = true;
    st.aspect = 0;
    GameTelemetry tel;
    bool with_menu = false, with_touch = false;
    int menu_tab = 2, menu_sel = 0;
    float t = 1.0f;
    int ow = 1920, oh = 1080;
    for (int j = 1; j < argc; j++) {
        if (!std::strcmp(argv[j], "--with-menu")) with_menu = true;
        else if (!std::strcmp(argv[j], "--touch")) with_touch = true;
        else if (!std::strcmp(argv[j], "--menu-tab") && j + 1 < argc) menu_tab = std::atoi(argv[++j]);
        else if (!std::strcmp(argv[j], "--menu-sel") && j + 1 < argc) menu_sel = std::atoi(argv[++j]);
        else if (!std::strcmp(argv[j], "--no-bezel")) st.bezel = false;
        else if (!std::strcmp(argv[j], "--scanlines") && j + 1 < argc) st.scanlines = std::atoi(argv[++j]);
        else if (!std::strcmp(argv[j], "--time") && j + 1 < argc) t = (float)std::atof(argv[++j]);
        else if (!std::strcmp(argv[j], "--size") && j + 1 < argc) std::sscanf(argv[++j], "%dx%d", &ow, &oh);
        else if (!std::strcmp(argv[j], "--lives") && j + 1 < argc) { tel.valid = true; tel.lives = std::atoi(argv[++j]); }
        else if (!std::strcmp(argv[j], "--weapon") && j + 1 < argc) { tel.valid = true; tel.weapon = std::atoi(argv[++j]); tel.weapon_mask = 0x1F; }
        else if (!std::strcmp(argv[j], "--speed") && j + 1 < argc) { tel.valid = true; tel.speed = std::atoi(argv[++j]); }
        else if (!std::strcmp(argv[j], "--craw") && j + 1 < argc) { tel.valid = true; tel.craw = std::atoi(argv[++j]); }
        else if (!std::strcmp(argv[j], "--overweapon") && j + 1 < argc) { tel.valid = true; tel.overweapon_energy = (float)std::atof(argv[++j]); tel.overweapon_active = tel.overweapon_energy >= 0.7f; }
        else if (!std::strcmp(argv[j], "--boss")) { tel.valid = true; tel.boss_warning = true; tel.boss_phase = true; }
        else if (!std::strcmp(argv[j], "--score") && j + 1 < argc) { tel.valid = true; tel.score = (uint32_t)std::strtoul(argv[++j], nullptr, 10); }
        else if (!std::strcmp(argv[j], "--stage") && j + 1 < argc) { tel.valid = true; tel.stage = (uint32_t)std::atoi(argv[++j]); }
        else if (!std::strcmp(argv[j], "--pad") && j + 1 < argc) { tel.pad_bits = (uint16_t)std::strtoul(argv[++j], nullptr, 16); }
        else if (!std::strcmp(argv[j], "--render-mode") && j + 1 < argc) { st.render_mode = std::atoi(argv[++j]); }
        else if (!std::strcmp(argv[j], "--rt-quality") && j + 1 < argc) { st.rt_quality = std::atoi(argv[++j]); }
        else if (!std::strcmp(argv[j], "--tex-tier") && j + 1 < argc) { st.tex_tier = std::atoi(argv[++j]); }
        else if (!std::strcmp(argv[j], "--output-res") && j + 1 < argc) { st.output_res = std::atoi(argv[++j]); }
        else if (!std::strcmp(argv[j], "--bloom") && j + 1 < argc) { st.bloom = std::atoi(argv[++j]); }
        else if (!std::strcmp(argv[j], "--exposure") && j + 1 < argc) { st.exposure = std::atoi(argv[++j]); }
        else if (!std::strcmp(argv[j], "--hd-textures")) { st.hd_textures = true; }
        else if (!std::strcmp(argv[j], "--scale") && j + 1 < argc) { st.render_scale = std::atoi(argv[++j]); }
    }
    if (!SDL_Init(SDL_INIT_VIDEO)) { std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError()); return 1; }
    SDL_Window* w = SDL_CreateWindow("ProjectGauntlet preview", ow, oh, SDL_WINDOW_HIDDEN);
    SDL_Renderer* r = w ? SDL_CreateRenderer(w, "software") : nullptr;
    if (!r) { std::fprintf(stderr, "preview renderer failed: %s\n", SDL_GetError()); return 1; }
    Frame fr;
    if (!fr.bezel.load(asset_dirs(argv[0]), "gauntlet_16x9")) std::fprintf(stderr, "bezel artwork not found\n");
    fr.draw(r, ow, oh, st, tel, t);
    TouchPad tp;
    if (with_touch) { tp.render(r, ow, oh, true, st.touch_opacity); }
    if (with_menu) { MenuUI m; m.tab = menu_tab; m.sel = menu_sel; m.render(r, ow, oh, st, FH_VERSION); }
    int rc = 1;
    if (SDL_Surface* sf = SDL_RenderReadPixels(r, nullptr)) { rc = SDL_SaveBMP(sf, out_bmp) ? 0 : 1; SDL_DestroySurface(sf); }
    tp.release();
    fr.release();
    SDL_DestroyRenderer(r);
    SDL_DestroyWindow(w);
    SDL_Quit();
    return rc;
}

int main(int argc, char** argv) {
    for (int i = 1; i < argc; i++) {
        if (!std::strcmp(argv[i], "--version")) { std::printf("ProjectGauntlet %s\n", FH_VERSION); return 0; }
        if (!std::strcmp(argv[i], "--list-renderers")) {
            if (!SDL_Init(SDL_INIT_VIDEO)) { std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError()); return 1; }
            std::printf("video driver: %s\nrender drivers:", SDL_GetCurrentVideoDriver());
            for (int k = 0; k < SDL_GetNumRenderDrivers(); k++) std::printf(" %s", SDL_GetRenderDriver(k));
            std::printf("\n");
            return 0;
        }
        if (!std::strcmp(argv[i], "--bezel-preview") && i + 1 < argc) return bezel_preview(argc, argv, argv[i + 1]);
    }

    enter_data_dir(argc, argv);
    Settings st;
    st.load("settings.ini");
    std::fprintf(stderr, "%s", kNotice);
    if (!g_data_dir.empty()) std::fprintf(stderr, "FireHearth: data folder %s\n", g_data_dir.c_str());
    std::string disc_path = find_disc(st, argc, argv);
    bool headless_run = false;
    for (int i = 1; i < argc; i++) if (!std::strcmp(argv[i], "--check") || !std::strcmp(argv[i], "--frames")) headless_run = true;
    if (disc_path.empty() && !headless_run) disc_path = ask_for_disc();
    if (disc_path.empty()) {
        std::fprintf(stderr, "ProjectGauntlet: disc not found. Pass your Thunder Force V (Japan) .cue as an argument,\n"
                             "put it next to the executable or in disc/, or set disc= in settings.ini.\n");
        return 1;
    }
    disc_t disc;
    bool check_only = false;
    for (int i = 1; i < argc; i++) if (!std::strcmp(argv[i], "--check")) check_only = true;
    if (!open_disc(disc, disc_path, true)) {
        if (!headless_run && SDL_Init(SDL_INIT_VIDEO))
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "ProjectGauntlet",
                                     ("This is not the Thunder Force V (Japan, T-1811G) disc ProjectGauntlet was made for, or it cannot be read:\n" +
                                      disc_path + "\n\nThe disc= line in settings.ini is cleared; start again to choose another.").c_str(), nullptr);
        st.disc.clear();
        st.save("settings.ini");
        return 1;
    }
    if (check_only) { disc_close(&disc); return 0; }
    st.disc = disc_path;
    bool interpret = false, benchmark = false, av_stats = false;
    long max_frames = -1;                      // --frames N: quit after N frames (headless tests)
    const char* start_state = nullptr;         // --load-state F: start from a save state
    const char* events_path = nullptr;         // --events F: scripted key/pad events (tests)
    const char* pad_log_path = nullptr;        // --pad-log F: the pad word of every machine frame
    const char* shot = nullptr;                // --screenshot F: save the last picture as BMP
    const char* rec_dir = nullptr;             // --record DIR: every shown picture (menu included) as DIR/NNNNNN.bmp
    const char* dump_tex_dir = nullptr;        // --dump-textures DIR: dump unique VDP1 sprites as RGBA PNG + manifest.csv
    const char* tex_pack_dir = nullptr;        // --textures DIR: override HD PBR texture pack directory
    int rec_w = 960, rec_h = 540, rec_every = 1;  // --record-size WxH, --record-every N (shown pictures)
    double rec_fps = 0, events_hz = 0;            // --record-fps N, --events-hz N: wall-clock timing
    for (int i = 1; i < argc; i++) {
        if (!std::strcmp(argv[i], "--interpret")) interpret = true;
        else if (!std::strcmp(argv[i], "--frames") && i + 1 < argc) max_frames = std::atol(argv[++i]);
        else if (!std::strcmp(argv[i], "--load-state") && i + 1 < argc) start_state = argv[++i];
        else if (!std::strcmp(argv[i], "--events") && i + 1 < argc) events_path = argv[++i];
        else if (!std::strcmp(argv[i], "--pad-log") && i + 1 < argc) pad_log_path = argv[++i];
        else if (!std::strcmp(argv[i], "--screenshot") && i + 1 < argc) shot = argv[++i];
        else if (!std::strcmp(argv[i], "--record") && i + 1 < argc) rec_dir = argv[++i];
        else if (!std::strcmp(argv[i], "--dump-textures") && i + 1 < argc) dump_tex_dir = argv[++i];
        else if (!std::strcmp(argv[i], "--textures") && i + 1 < argc) tex_pack_dir = argv[++i];
        else if (!std::strcmp(argv[i], "--record-size") && i + 1 < argc) std::sscanf(argv[++i], "%dx%d", &rec_w, &rec_h);
        else if (!std::strcmp(argv[i], "--record-every") && i + 1 < argc) rec_every = std::max(1, std::atoi(argv[++i]));
        else if (!std::strcmp(argv[i], "--record-fps") && i + 1 < argc) rec_fps = std::atof(argv[++i]);
        else if (!std::strcmp(argv[i], "--events-hz") && i + 1 < argc) events_hz = std::atof(argv[++i]);
        else if (!std::strcmp(argv[i], "--bios") && i + 1 < argc) st.bios = argv[++i];
        else if (!std::strcmp(argv[i], "--hle-bios")) st.bios = "hle";
        else if (!std::strcmp(argv[i], "--software-video")) st.renderer = "software";
        else if (!std::strcmp(argv[i], "--touch")) st.touch_controls = true;
        else if (!std::strcmp(argv[i], "--no-touch")) st.touch_controls = false;
        else if (!std::strcmp(argv[i], "--scale") && i + 1 < argc) st.render_scale = std::clamp(std::atoi(argv[++i]), 1, 8);
        else if (!std::strcmp(argv[i], "--benchmark")) benchmark = true;   // no vsync, no pacing; report frame times
        else if (!std::strcmp(argv[i], "--av-stats")) av_stats = true;     // report pacing and audio queue at exit
        else if (!std::strcmp(argv[i], "--render-mode") && i + 1 < argc) {
            const char* m = argv[++i];
            if (!std::strcmp(m, "original") || !std::strcmp(m, "0")) st.render_mode = 0;
            else if (!std::strcmp(m, "pbr") || !std::strcmp(m, "1")) st.render_mode = 1;
            else if (!std::strcmp(m, "rt") || !std::strcmp(m, "2")) st.render_mode = 2;
            else if (!std::strcmp(m, "pt") || !std::strcmp(m, "3")) st.render_mode = 3;
        } else if (!std::strcmp(argv[i], "--rt-quality") && i + 1 < argc) {
            const char* q = argv[++i];
            if (!std::strcmp(q, "low") || !std::strcmp(q, "0")) st.rt_quality = 0;
            else if (!std::strcmp(q, "med") || !std::strcmp(q, "medium") || !std::strcmp(q, "1")) st.rt_quality = 1;
            else if (!std::strcmp(q, "high") || !std::strcmp(q, "2")) st.rt_quality = 2;
        } else if (!std::strcmp(argv[i], "--tex-tier") && i + 1 < argc) {
            const char* t = argv[++i];
            if (!std::strcmp(t, "1080p") || !std::strcmp(t, "0")) st.tex_tier = 0;
            else if (!std::strcmp(t, "2k") || !std::strcmp(t, "1")) st.tex_tier = 1;
            else if (!std::strcmp(t, "4k") || !std::strcmp(t, "2")) st.tex_tier = 2;
        } else if (!std::strcmp(argv[i], "--output-res") && i + 1 < argc) {
            const char* r = argv[++i];
            if (!std::strcmp(r, "native") || !std::strcmp(r, "0")) st.output_res = 0;
            else if (!std::strcmp(r, "1080p") || !std::strcmp(r, "1")) st.output_res = 1;
            else if (!std::strcmp(r, "2k") || !std::strcmp(r, "1440p") || !std::strcmp(r, "2")) st.output_res = 2;
            else if (!std::strcmp(r, "4k") || !std::strcmp(r, "2160p") || !std::strcmp(r, "3")) st.output_res = 3;
        }
    }
    long frame_no = 0;
    double bench_ms = 0;
    long bench_n = 0;

    char merr[512];
    // The game boots through the user's own BIOS when there is one; the built-in HLE BIOS
    // is the fallback. The original BIOS keeps its own raw backup RAM file.
    const std::string bios = find_bios(st.bios);
    saturn_t* sat = nullptr;
    if (!bios.empty()) {
        sat = saturn_create_ex(&disc, "backup-bios.ram", bios.c_str(), merr, sizeof merr);
        if (sat) std::fprintf(stderr, "bios: %s\n", bios.c_str());
        else std::fprintf(stderr, "bios: %s: %s (using the built-in HLE BIOS)\n", bios.c_str(), merr);
    }
    if (!sat) {
        sat = saturn_create_ex(&disc, "backup.ram", nullptr, merr, sizeof merr);
        if (!sat) { std::fprintf(stderr, "FireHearth: %s\n", merr); disc_close(&disc); return 1; }
        std::fprintf(stderr, "bios: built-in HLE%s\n", st.bios == "hle" ? "" : " (no Saturn BIOS found)");
    }
    if (interpret) std::fprintf(stderr, "cpu: SH-2 interpreter (--interpret)\n");
    else if (native_attach(sat, NATIVE_ON, merr, sizeof merr)) std::fprintf(stderr, "cpu: SH-2 interpreter: %s\n", merr);
    else std::fprintf(stderr, "cpu: native code (%d recompiled blocks)\n", fh_native_block_count);

    // Connect Fast CD Loading, CD-DA replacement (music/trackNN.flac|ogg|wav), and JP/EN audio overlay.
    const bool primary_is_undub = std::strstr(disc.ip.area, "J") != nullptr || is_undub_name(disc_path);
    disc_t alt_disc_obj{};
    bool has_alt_disc = false;
    const std::string alt_path = find_alt_disc(st, disc_path, primary_is_undub);
    if (!alt_path.empty()) {
        char aerr[256];
        if (disc_open(&alt_disc_obj, alt_path.c_str(), aerr, sizeof aerr) == 0) {
            has_alt_disc = true;
            sat->audio_disc = &alt_disc_obj;
            std::fprintf(stderr, "audio overlay disc: %s\n", alt_path.c_str());
        }
    }
    CddaPlayer cdda_player;
    {
        std::vector<std::string> mdirs = {"music", "."};
        fs::path exe = fs::path(argv[0]).parent_path();
        if (!exe.empty()) mdirs.push_back((exe / "music").string());
        cdda_player.search_dirs = std::move(mdirs);
    }
    sat->cdda_ctx = &cdda_player;
    sat->cdda_read = [](void* ctx, int track, uint32_t sector_off, int16_t* out) -> int {
        return static_cast<CddaPlayer*>(ctx)->read_sector(track, sector_off, out) ? 1 : 0;
    };
    SubtitleEngine subs;
    {
        std::vector<std::string> sdirs = {"subtitles", "."};
        fs::path exe = fs::path(argv[0]).parent_path();
        if (!exe.empty()) sdirs.push_back((exe / "subtitles").string());
        subs.search_dirs = std::move(sdirs);
    }
    TexPack tex_pack;
    if (dump_tex_dir) tex_pack.dump_dir = dump_tex_dir;
    if (tex_pack_dir) tex_pack.pack_dir = tex_pack_dir;
#ifdef __ANDROID__
    else if (!g_data_dir.empty()) {
        tex_pack.pack_dir = (fs::path(g_data_dir) / "textures").string();
    }
    fh_log_info("textures: external storage root %s (tiers: 1080p, 2k, 4k)", tex_pack.pack_dir.c_str());
#endif
    auto sync_machine_settings = [&]() {
        sat->cdb.fast = st.fast_cd ? 1 : 0;
        cdda_player.enabled = st.cdda_replace;
        if (!st.cdda_replace) cdda_player.clear();
        tex_pack.enabled = st.hd_textures;
        tex_pack.set_tier(st.tex_tier);
        const bool want_jp = (st.audio_lang == 0);
        sat->audio_overlay_on = (has_alt_disc && (want_jp != primary_is_undub)) ? 1 : 0;
    };
    sync_machine_settings();

    void* gpu_dev = nullptr;
    SDL_Window* win = nullptr;
    SDL_Renderer* ren = nullptr;
#if defined(__SWITCH__) && defined(FH_SWITCH_VULKAN)
    SwitchVkPresenter sw_vk;
    SDL_Surface* sw_surf = nullptr;
    if (sw_vk.init(benchmark)) {
        SDL_SetHint(SDL_HINT_VIDEODRIVER, "dummy");
    }
#endif
#ifdef __ANDROID__
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
#endif
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_AUDIO)) { std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError()); return 1; }
    const int init_h = 240 * st.window_scale;
    const int init_w = (st.bezel || st.aspect == 2 || st.aspect == 3) ? init_h * 16 / 9 : init_h * 4 / 3;
#if defined(__SWITCH__) && defined(FH_SWITCH_VULKAN)
    if (sw_vk.active()) {
        sw_surf = SDL_CreateRGBSurfaceWithFormat(0, 1280, 720, 32, SDL_PIXELFORMAT_ABGR8888);
        if (sw_surf) ren = SDL_CreateSoftwareRenderer(sw_surf);
        if (!ren) {
            std::fprintf(stderr, "switch_vk: software UI surface failed, falling back to SDL2\n");
            if (sw_surf) { SDL_FreeSurface(sw_surf); sw_surf = nullptr; }
            sw_vk.shutdown();
        }
    }
    if (!sw_vk.active()) {
        win = SDL_CreateWindow("Thunder Force V - ProjectGauntlet " FH_VERSION, init_w, init_h,
                               SDL_WINDOW_RESIZABLE | (st.fullscreen ? RG_WINDOW_FULLSCREEN : 0));
        if (!win) { std::fprintf(stderr, "window: %s\n", SDL_GetError()); return 1; }
        ren = create_renderer(win, st.renderer, &gpu_dev);
        if (!ren) { std::fprintf(stderr, "renderer: %s\n", SDL_GetError()); return 1; }
    }
#else
    win = SDL_CreateWindow("Thunder Force V - ProjectGauntlet " FH_VERSION, init_w, init_h,
                           SDL_WINDOW_RESIZABLE | (st.fullscreen ? RG_WINDOW_FULLSCREEN : 0));
    if (!win) { std::fprintf(stderr, "window: %s\n", SDL_GetError()); return 1; }
    ren = create_renderer(win, st.renderer, &gpu_dev);
    if (!ren) { std::fprintf(stderr, "renderer: %s\n", SDL_GetError()); return 1; }
#endif
    /* Software video on handhelds (RG_SDL2) and Android paces via frames_due(); disabling VSync
     * avoids snapping 45-58 fps down to 30 fps (Android SurfaceFlinger still prevents tearing). */
#if defined(RG_SDL2) || defined(__ANDROID__)
    if (win) SDL_SetRenderVSync(ren, 0);
#else
    SDL_SetRenderVSync(ren, benchmark ? 0 : 1);
#endif
#ifdef FH_HAVE_GPU
    GpuHost gh;
    gh.dev = (SDL_GPUDevice*)gpu_dev;
    if (gh.dev && !gh.start(sat, st, &tex_pack)) {
        fh_log_info("GPU compute init failed: %s (falling back cleanly to software video)", SDL_GetError());
        gh.release();
    }
    if (gh.on()) {
        SDL_PropertiesID dprops = SDL_GetGPUDeviceProperties(gh.dev);
        const char* dname = dprops ? SDL_GetStringProperty(dprops, SDL_PROP_GPU_DEVICE_NAME_STRING, "unknown") : "unknown";
        const char* drv = SDL_GetGPUDeviceDriver(gh.dev);
        fh_log_info("video: GPU (%s — %s), %dx, Re:Frame PBR/RT/PT=%s",
                    drv ? drv : "unknown", dname ? dname : "unknown", gh.video.scale(),
                    gh.video.reframe_supported() ? "ready" : "unsupported");
    } else
#endif
#if defined(__SWITCH__) && defined(FH_SWITCH_VULKAN)
    if (sw_vk.active()) std::fprintf(stderr, "video: Turbo Switch Vulkan (%dx%d)\n", sw_vk.output_width(), sw_vk.output_height());
    else
#endif
        fh_log_info("video: software, renderer %s", SDL_GetRendererName(ren));

    Frame fr;
    if (!fr.bezel.load(asset_dirs(argv[0]), "gauntlet_16x9"))
        std::fprintf(stderr, "bezel artwork not found (assets/bezel/gauntlet_16x9.ini): running without bezel\n");

    // Sound: the SCSP mix at 44.1 kHz, scaled by volume and boost, through the optional Audio
    // Remaster pass (audio_remaster.h), then a soft limiter, with adaptive dynamic rate control
    // and click-free fade-in/out recovery so audio stays continuous even during FPS dips or
    // display refresh mismatch.
    auto audio = (max_frames < 0 || av_stats) ? rg_audio_open(44100) : nullptr;
    if (max_frames < 0 && !audio) std::fprintf(stderr, "audio: %s (running silent)\n", SDL_GetError());
    std::vector<int16_t> pcm(8192 * 2);
    std::vector<float> pcmf(8192 * 2);
    AudioRemaster remaster(44100);             // optional mastering pass (menu: Audio Engine)
    long emu_frames = 0, av_underruns = 0, av_drops = 0, presented = 0;
    int av_qmin = 1 << 30, av_qmax = 0;
    double av_rmin = 10.0, av_rmax = 0.0;
    constexpr int kBytesPerSec = 44100 * 4;
#if defined(RG_SDL2) || defined(__ANDROID__)
    constexpr int kAudioCenter = kBytesPerSec * 85 / 1000;                 // 85 ms handheld/mobile cushion
    constexpr int kAudioTarget = kBytesPerSec * 105 / 1000;                // 105 ms pacing ceiling
    constexpr int kAudioUrgent = kBytesPerSec * 18 / 1000;                 // 18 ms catch-up threshold
    constexpr int kAudioDropMax = kBytesPerSec * 220 / 1000;               // 220 ms hard latency cap
#else
    constexpr int kAudioCenter = kBytesPerSec * 48 / 1000;                 // 48 ms low-latency desktop target
    constexpr int kAudioTarget = kBytesPerSec * 60 / 1000;                 // 60 ms pacing ceiling
    constexpr int kAudioUrgent = kBytesPerSec * 22 / 1000;                 // 22 ms catch-up threshold
    constexpr int kAudioDropMax = kBytesPerSec * 140 / 1000;               // 140 ms hard latency cap
#endif
    double audio_q_ema = (double)kAudioCenter;
    double audio_ratio = 1.0;
    double audio_rate_int = 0.0;
    double emu_ms_ema = 10.0;
    bool audio_fade_in = true;
    int16_t audio_last_l = 0, audio_last_r = 0;
    auto push_audio = [&]() {
        const int n = scsp_take_samples(sat, pcm.data(), (int)pcm.size() / 2);
        if (!audio || n <= 0) return;
        const float gain = (float)st.volume / 100.0f * std::pow(10.0f, (float)st.boost_db / 20.0f);
        remaster.process(pcm.data(), pcmf.data(), (size_t)n, st.audio_remaster, gain);
        for (int i = 0; i < n * 2; i++) {
            const float x = pcmf[i];
            const float m = std::fabs(x);
            /* Fast rational soft-knee limiter (avoids slow std::tanh/lrint on ARM Cortex-A53). */
            const float y = m < 0.5f ? m : (0.5f + 0.5f * ((m - 0.5f) / (0.5f + (m - 0.5f))));
            pcm[i] = (int16_t)((x < 0 ? -y : y) * 32767.0f);
        }
        const int q = SDL_GetAudioStreamQueued(audio);
        if (emu_frames > 60) {
            if (q == 0) av_underruns++;
            av_qmin = std::min(av_qmin, q);
            av_qmax = std::max(av_qmax, q);
        }
        if (q > kAudioDropMax) {
            av_drops++;
            audio_fade_in = true;
            return;
        }
        // Deadband PI dynamic rate control:
        // - Inside the healthy 58..122 ms post-put queue window (normal 60 FPS play), relax smoothly
        //   to exact 1.000x pitch & 60.0 FPS so audio never drags slow on fast hosts.
        // - Below 58 ms (sustained FPS dip 45-58 FPS), smoothly slow down (down to 0.72x) to prevent underruns.
        // - Above 122 ms, gently speed up (up to 1.05x) to keep audio latency tight.
        if (!benchmark) {
#if defined(RG_SDL2) || defined(__ANDROID__)
            constexpr double kAudioLow  = (double)(kBytesPerSec * 58 / 1000);
            constexpr double kAudioHigh = (double)(kBytesPerSec * 122 / 1000);
#else
            constexpr double kAudioLow  = (double)(kBytesPerSec * 32 / 1000);
            constexpr double kAudioHigh = (double)(kBytesPerSec * 74 / 1000);
#endif
            const double q_eff = (double)(q + n * 4);
            const double alpha = (q_eff < audio_q_ema) ? 0.22 : 0.14;
            audio_q_ema += alpha * (q_eff - audio_q_ema);
            double want = 1.0;
            if (audio_q_ema < kAudioLow) {
                const double err = (audio_q_ema - kAudioLow) / kAudioLow;  // -1..0
                audio_rate_int = std::clamp(audio_rate_int + err * 0.004, -0.28, 0.05);
                want = std::clamp(1.0 + err * 0.18 + audio_rate_int, 0.72, 1.00);
            } else if (audio_q_ema > kAudioHigh) {
                const double err = (audio_q_ema - kAudioHigh) / kAudioLow; // > 0
                audio_rate_int = std::clamp(audio_rate_int + err * 0.003, -0.28, 0.05);
                want = std::clamp(1.0 + err * 0.08 + audio_rate_int, 1.00, 1.05);
            } else {
                audio_rate_int *= 0.96;
                if (std::fabs(audio_rate_int) < 0.0005) audio_rate_int = 0.0;
                want = 1.0 + audio_rate_int;
            }
            const double max_step = (q < kAudioCenter / 3) ? 0.010 : 0.003;
            audio_ratio = std::clamp(want, audio_ratio - max_step, audio_ratio + max_step);
            SDL_SetAudioStreamFrequencyRatio(audio, (float)audio_ratio);
            if (emu_frames > 60) {
                av_rmin = std::min(av_rmin, audio_ratio);
                av_rmax = std::max(av_rmax, audio_ratio);
            }
        }
        // If an underrun occurred, emit a tiny ramped silence cushion and arm a click-free fade-in.
        if (q == 0 && emu_frames > 5) {
            static int16_t ramp_pad[735 * 2];                              // ~16.6 ms soft recovery pad
            const int fade_n = 64;
            for (int i = 0; i < fade_n; i++) {
                const float g = 1.0f - (float)(i + 1) / (float)fade_n;
                ramp_pad[i * 2 + 0] = (int16_t)((float)audio_last_l * g);
                ramp_pad[i * 2 + 1] = (int16_t)((float)audio_last_r * g);
            }
            std::memset(&ramp_pad[fade_n * 2], 0, (size_t)(735 - fade_n) * 4);
            SDL_PutAudioStreamData(audio, ramp_pad, (int)sizeof ramp_pad);
            audio_fade_in = true;
        }
        if (audio_fade_in) {
            const int ramp = std::min(n, 256);                             // ~5.8 ms click-free fade-in
            for (int i = 0; i < ramp; i++) {
                const float g = (float)i / (float)ramp;
                pcm[i * 2 + 0] = (int16_t)((float)pcm[i * 2 + 0] * g);
                pcm[i * 2 + 1] = (int16_t)((float)pcm[i * 2 + 1] * g);
            }
            audio_fade_in = false;
        }
        audio_last_l = pcm[(n - 1) * 2 + 0];
        audio_last_r = pcm[(n - 1) * 2 + 1];
        SDL_PutAudioStreamData(audio, pcm.data(), n * 4);
    };
    // Pacing: the machine makes 735 samples (1/60 s) per frame, so it runs to the audio
    // clock: a frame whenever less than kAudioTarget is queued, whatever the display's
    // refresh rate. On handhelds (RG_SDL2), avoid double-frame catch-up (due=2) when frames
    // are heavy so minor dips stay smooth while adaptive resampling prevents underruns.
    auto prefill_audio = [&]() {
        if (!audio) return;
#if defined(RG_SDL2) || defined(__ANDROID__)
        static const int16_t silence[735 * 2 * 5] = {};                    // ~83 ms handheld/mobile cushion
#else
        static const int16_t silence[735 * 2 * 3] = {};                    // ~50 ms low-latency desktop cushion
#endif
        SDL_SetAudioStreamFrequencyRatio(audio, 1.0f);
        SDL_PutAudioStreamData(audio, silence, sizeof silence);
        audio_q_ema = (double)kAudioCenter;
        audio_ratio = 1.0;
        audio_rate_int = 0.0;
        audio_fade_in = true;
        audio_last_l = audio_last_r = 0;
    };
    prefill_audio();
    const double kFrameNs = 1e9 * 735.0 / 44100.0;
    double wall_due = 0;
    Uint64 wall_t0 = 0;
    auto frames_due = [&]() -> int {
        if (benchmark) return 1;
        if (audio) {
            const int q = SDL_GetAudioStreamQueued(audio);
#if defined(RG_SDL2) || defined(__ANDROID__)
            if (q < kAudioUrgent && emu_ms_ema < 13.5) return 2;
            return q < kAudioTarget ? 1 : 0;
#else
            return q < kAudioUrgent ? 2 : q < kAudioTarget ? 1 : 0;
#endif
        }
        const Uint64 now = SDL_GetTicksNS();
        if (!wall_t0) wall_t0 = now;
        const double want = (double)(now - wall_t0) / kFrameNs;
        if (want - wall_due > 4) wall_due = want - 1;                      // fell far behind: don't race to catch up
        int n = 0;
        while (n < 2 && wall_due < want) { wall_due += 1; n++; }
        return n;
    };

    GameTelemetry tel;                         // party HP/MP from work RAM, for the bezel
    TelemetryReader treader;
    MenuUI menu_ui;
    TouchPad touch_pad;
    int cur_ow = init_w, cur_oh = init_h;
    bool menu = false, running = true;
    std::vector<SDL_Gamepad*> pads;
    const Uint64 t_start = SDL_GetTicksNS();
    Uint64 fps_t0 = t_start;
    int fps_frames = 0;
    double fps = 0;

    // Save states: F2 saves, F4 loads, F6/F7 pick the slot (0-9); files in states/.
    int slot = 0;
    std::string osd;
    Uint64 osd_until = 0;
    auto notify = [&](const std::string& m) { osd = m; osd_until = SDL_GetTicksNS() + 2500000000ull; std::fprintf(stderr, "%s\n", m.c_str()); };
    auto state_path = [&]() {
        char p[64];
        std::snprintf(p, sizeof p, "states/gauntlet-%s-%d.pgs", sat->real_bios ? "bios" : "hle", slot);
        return std::string(p);
    };
    auto save_state = [&]() {
        std::error_code ec;
        fs::create_directories("states", ec);
        char serr[200];
        if (saturn_save_state(sat, state_path().c_str(), serr, sizeof serr)) notify(std::string("Save failed: ") + serr);
        else notify("State saved to slot " + std::to_string(slot));
    };
    auto load_state = [&]() {
        char serr[200];
        if (saturn_load_state(sat, state_path().c_str(), serr, sizeof serr)) { notify("Slot " + std::to_string(slot) + ": " + serr); return; }
        sync_machine_settings();
#ifdef FH_HAVE_GPU
        if (gh.on()) { vlog_attach(sat, gh.log); vlog_resync_all(sat); }   // GPU framebuffers: all words again
#endif
        if (audio) { rg_audio_clear(audio); prefill_audio(); }
        remaster.reset();
        scsp_take_samples(sat, pcm.data(), (int)pcm.size() / 2);
        fr.set_picture(sat->vdp2.frame, sat->vdp2.frame_w, sat->vdp2.frame_h);
        treader.reset();
        notify("State loaded from slot " + std::to_string(slot));
    };

    if (start_state) {
        char serr[200];
        if (saturn_load_state(sat, start_state, serr, sizeof serr)) { std::fprintf(stderr, "load state: %s\n", serr); return 1; }
#ifdef FH_HAVE_GPU
        if (gh.on()) vlog_attach(sat, gh.log);
#endif
        std::fprintf(stderr, "state loaded: frame %lld\n", (long long)sat->frame_count);
    }

    auto apply = [&](const MenuAction& a) {
        if (a.toggle_fullscreen) SDL_SetWindowFullscreen(win, st.fullscreen);
#ifdef FH_HAVE_GPU
        if (gh.on()) gh.apply(sat, st);
#endif
        if (a.machine_changed) sync_machine_settings();
        if (a.close_menu) menu = false;
        if (a.quit_app) running = false;
    };

    // --events: "<loop> key|keydown|keyup <SDL scancode name>" or "<loop> pad <south|east|...>",
    // <loop> counting main-loop iterations (shown pictures, the menu included). "key" and "pad"
    // press on that iteration and release on the next one.
    struct ScriptEvent { long at; SDL_Event e; };
    std::vector<ScriptEvent> script;
    if (events_path) {
        FILE* f = std::fopen(events_path, "r");
        if (!f) { std::fprintf(stderr, "cannot open %s\n", events_path); return 1; }
        char line[256], what[32], name[64];
        long at = 0;
        while (std::fgets(line, sizeof line, f)) {
            if (line[0] == '#' || std::sscanf(line, "%ld %31s %63[^\r\n]", &at, what, name) != 3) continue;
            const std::string w = what;
            if (w == "pad") {
                const int b = pad_input_from_name(name);
                if (b < 0 || b >= 15) { std::fprintf(stderr, "events: unknown pad button %s\n", name); return 1; }
                script.push_back({at, rg_pad_event(b, true)});
                script.push_back({at + 1, rg_pad_event(b, false)});
                continue;
            }
            const SDL_Scancode sc = SDL_GetScancodeFromName(name);
            if (sc == SDL_SCANCODE_UNKNOWN) { std::fprintf(stderr, "events: unknown key %s\n", name); return 1; }
            if (w == "key" || w == "keydown") script.push_back({at, rg_key_event(sc, true)});
            if (w == "key") script.push_back({at + 1, rg_key_event(sc, false)});
            if (w == "keyup") script.push_back({at, rg_key_event(sc, false)});
        }
        std::fclose(f);
    }
    FILE* pad_log = pad_log_path ? std::fopen(pad_log_path, "w") : nullptr;
    long loop_i = 0;
    long ev_tick_prev = -1;                    // --events-hz: last tick whose events were sent
    const Uint64 loop_t0 = SDL_GetTicksNS();
    long rec_n = 0;                            // --record-fps: pictures written so far

    bool menu_was = false;
    bool app_backgrounded = false;
#if !defined(RG_SDL2) && !defined(__ANDROID__)
    Uint64 last_pres_end = 0;
    double period_ms_ema = 16.67;
    double work_ms_ema = 2.5;
#endif
#ifdef RG_SDL2
    // Dedicated emulation thread on SDL2 handhelds: overlaps saturn_run_frame()
    // with SDL_UpdateTexture + fr.draw + SDL_RenderPresent (~4.6 ms) on the main thread.
    std::mutex emu_mtx;
    std::condition_variable emu_cv;
    bool emu_busy = false, emu_has_result = false, emu_stop = false;
    uint16_t emu_pad0 = 0xFFFF, emu_pad1 = 0xFFFF;
    bool emu_has_pad1 = false;
    Uint64 emu_last_ns = 0;
    std::thread emu_thr([&]() {
        std::unique_lock<std::mutex> lk(emu_mtx);
        for (;;) {
            emu_cv.wait(lk, [&]() { return emu_busy || emu_stop; });
            if (emu_stop) break;
            const uint16_t p0 = emu_pad0, p1 = emu_pad1;
            const bool hp1 = emu_has_pad1;
            lk.unlock();
            saturn_set_pad(sat, 0, p0);
            if (hp1) saturn_set_pad(sat, 1, p1);
            sat->skip_video = 0;
            const Uint64 te0 = SDL_GetTicksNS();
            saturn_run_frame(sat);
            const Uint64 dt = SDL_GetTicksNS() - te0;
            lk.lock();
            emu_last_ns = dt;
            emu_busy = false;
            emu_has_result = true;
            emu_cv.notify_one();
        }
    });
    auto emu_wait = [&]() {
        std::unique_lock<std::mutex> lk(emu_mtx);
        emu_cv.wait(lk, [&]() { return !emu_busy; });
    };
    auto emu_kick = [&](uint16_t p0, bool hp1, uint16_t p1) {
        std::lock_guard<std::mutex> lk(emu_mtx);
        emu_pad0 = p0;
        emu_has_pad1 = hp1;
        emu_pad1 = p1;
        emu_busy = true;
        emu_has_result = false;
        emu_cv.notify_one();
    };
#endif
    while (running) {
#ifdef __SWITCH__
        if (!appletMainLoop()) { running = false; break; }
#endif
#if !defined(RG_SDL2) && !defined(__ANDROID__)
        /* Adaptive Just-In-Time frame delay on 60 Hz desktop displays: wait after VBlank
         * before polling input and running the fast (~2 ms) frame so keyboard/gamepad state
         * is sampled ~8-10 ms closer to the next scanout without risking a missed VBlank. */
        if (!benchmark && !rec_dir && !menu && !shot && !events_path && last_pres_end > 0 &&
            period_ms_ema >= 14.5 && period_ms_ema <= 18.5 && work_ms_ema < 10.5) {
            const double delay_ms = std::clamp(period_ms_ema - work_ms_ema - 5.0, 0.0, 10.0);
            if (delay_ms >= 1.0) SDL_DelayPrecise((Uint64)(delay_ms * 1e6));
        }
        const Uint64 t_work0 = SDL_GetTicksNS();
#endif
        if (events_hz > 0) {
            // event times in ticks of 1/HZ s of wall-clock time, whatever the display's refresh rate
            const long tick = (long)((double)(SDL_GetTicksNS() - loop_t0) * events_hz / 1e9);
            for (ScriptEvent& se : script) if (se.at > ev_tick_prev && se.at <= tick) SDL_PushEvent(&se.e);
            ev_tick_prev = tick;
        } else {
            for (ScriptEvent& se : script) if (se.at == loop_i) SDL_PushEvent(&se.e);
        }
        loop_i++;
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_KEY_UP) {
                const int sc = (int)RG_EV_SCANCODE(e);
                if (sc > 0 && sc < SDL_SCANCODE_COUNT) g_keys[sc] = e.type == SDL_EVENT_KEY_DOWN;
            }
            if (e.type == SDL_EVENT_QUIT) running = false;
#ifdef __ANDROID__
            else if (e.type == SDL_EVENT_WILL_ENTER_BACKGROUND) {
                app_backgrounded = true;
                touch_pad.clear();
                if (audio) rg_audio_pause(audio, true);
#ifdef FH_HAVE_GPU
                if (gh.dev) SDL_WaitForGPUIdle(gh.dev);
#endif
            } else if (e.type == SDL_EVENT_DID_ENTER_FOREGROUND) {
                app_backgrounded = false;
                if (audio && !menu) { rg_audio_pause(audio, false); audio_fade_in = true; }
            }
#endif
            else if (e.type == SDL_EVENT_GAMEPAD_ADDED) {
                if (SDL_Gamepad* g = SDL_OpenGamepad(RG_EV_PAD_WHICH(e))) pads.push_back(g);
            } else if (e.type == SDL_EVENT_GAMEPAD_REMOVED) {
                for (size_t i = 0; i < pads.size(); i++)
                    if (SDL_GetGamepadID(pads[i]) == RG_EV_PAD_WHICH(e)) { SDL_CloseGamepad(pads[i]); pads.erase(pads.begin() + (long)i); break; }
            } else if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && menu && menu_ui.capture >= 0) {
                st.pad[menu_ui.capture] = RG_EV_BTN(e);      // INPUT tab: bind this button
                menu_ui.capture = -1;
            } else if (e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && menu && menu_ui.capture >= 0) {
                const int ax = RG_EV_AXIS(e);
                if (RG_EV_AXIS_VALUE(e) > 16000 && (ax == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || ax == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)) {
                    st.pad[menu_ui.capture] = ax == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? kPadL2 : kPadR2;
                    menu_ui.capture = -1;
                }
            } else if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && menu && menu_ui.capture >= 0) {
                const SDL_Keycode k = RG_EV_KEY(e);
                if (k == SDLK_BACKSPACE || k == SDLK_DELETE) st.key[menu_ui.capture].clear();
                else if (k != SDLK_ESCAPE) st.key[menu_ui.capture] = SDL_GetScancodeName(RG_EV_SCANCODE(e));
                menu_ui.capture = -1;
            } else if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                const int b = RG_EV_BTN(e);
                SDL_Gamepad* g = nullptr;
                for (SDL_Gamepad* p : pads) if (SDL_GetGamepadID(p) == RG_EV_BTN_WHICH(e)) g = p;
                const bool combo = g && SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_START) && SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_BACK);
                if (b == SDL_GAMEPAD_BUTTON_GUIDE || combo) { menu = !menu; if (menu) menu_ui.open(); }
                else if (menu) {
                    if (b == SDL_GAMEPAD_BUTTON_DPAD_UP) apply(menu_ui.handle_key(SDLK_UP, st));
                    else if (b == SDL_GAMEPAD_BUTTON_DPAD_DOWN) apply(menu_ui.handle_key(SDLK_DOWN, st));
                    else if (b == SDL_GAMEPAD_BUTTON_DPAD_LEFT) apply(menu_ui.handle_key(SDLK_LEFT, st));
                    else if (b == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) apply(menu_ui.handle_key(SDLK_RIGHT, st));
                    else if (b == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) menu_ui.prev_tab();
                    else if (b == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) menu_ui.next_tab();
                    else if (b == SDL_GAMEPAD_BUTTON_SOUTH) apply(menu_ui.handle_key(SDLK_RETURN, st));
                    else if (b == SDL_GAMEPAD_BUTTON_EAST) menu = false;
                }
            } else if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
                const SDL_Keycode k = RG_EV_KEY(e);
#ifndef RG_SDL2
                const bool is_back = (k == SDLK_AC_BACK);
#else
                const bool is_back = false;
#endif
                if (k == SDLK_ESCAPE || k == SDLK_TAB || is_back) {
#ifdef RG_SDL2
                    emu_wait();
#endif
                    menu = !menu; if (menu) menu_ui.open();
                }
                else if (k == SDLK_F2 && !menu) {
#ifdef RG_SDL2
                    emu_wait();
#endif
                    save_state();
                }
                else if (k == SDLK_F4 && !menu) {
#ifdef RG_SDL2
                    emu_wait();
#endif
                    load_state();
                }
                else if (k == SDLK_F6 || k == SDLK_F7) { slot = (slot + (k == SDLK_F7 ? 1 : 9)) % 10; notify("Slot " + std::to_string(slot)); }
                else if (k == SDLK_F8 && !menu) {
                    static int last_nextgen = 3; // default to Path Tracing
                    if (st.render_mode == 0) st.render_mode = last_nextgen;
                    else { last_nextgen = st.render_mode; st.render_mode = 0; }
                    static const char* const kModeNames[] = {"ORIGINAL", "HD PBR", "RAY TRACING", "PATH TRACING"};
#ifdef FH_HAVE_GPU
                    if (gh.on()) gh.apply(sat, st);
#endif
                    notify(std::string("Render: ") + kModeNames[st.render_mode]);
                }
                else if (k == SDLK_F9 && !menu) {
                    st.render_mode = (st.render_mode + 1) % 4;
                    static const char* const kModeNames[] = {"ORIGINAL", "HD PBR", "RAY TRACING", "PATH TRACING"};
#ifdef FH_HAVE_GPU
                    if (gh.on()) gh.apply(sat, st);
#endif
                    notify(std::string("Render: ") + kModeNames[st.render_mode]);
                }
                else if (k == SDLK_F11) { st.fullscreen = !st.fullscreen; SDL_SetWindowFullscreen(win, st.fullscreen); }
                else if (menu) apply(menu_ui.handle_key(k, st));
            }
#ifdef RG_SDL2
            else if (e.type == SDL_FINGERDOWN || e.type == SDL_FINGERMOTION || e.type == SDL_FINGERUP) {
                if (menu && e.type == SDL_FINGERDOWN) {
                    apply(menu_ui.handle_tap(e.tfinger.x, e.tfinger.y, cur_ow, cur_oh, st));
                } else if (!menu) {
                    const TouchPadEvents tev = touch_pad.handle_event(e, cur_ow, cur_oh, st.touch_controls, menu);
                    if (tev.open_menu) { emu_wait(); menu = true; menu_ui.open(); }
                }
            }
#else
            else if (e.type == SDL_EVENT_FINGER_DOWN || e.type == SDL_EVENT_FINGER_MOTION ||
                     e.type == SDL_EVENT_FINGER_UP || e.type == SDL_EVENT_FINGER_CANCELED) {
                if (menu && e.type == SDL_EVENT_FINGER_DOWN) {
                    apply(menu_ui.handle_tap(e.tfinger.x, e.tfinger.y, cur_ow, cur_oh, st));
                } else if (!menu) {
                    const TouchPadEvents tev = touch_pad.handle_event(e, cur_ow, cur_oh, st.touch_controls, menu);
                    if (tev.open_menu) { menu = true; menu_ui.open(); }
                }
            }
#endif
        }

        if (menu != menu_was) {
#ifdef RG_SDL2
            emu_wait();
#endif
            touch_pad.clear();
            if (audio) {
                rg_audio_pause(audio, menu);
                if (!menu) audio_fade_in = true;
            }
            // the key that closed the menu (Enter, Esc...) must not reach the game as well
            if (!menu) std::memset(g_keys, 0, sizeof g_keys);
            menu_was = menu;
        }
        if (app_backgrounded) {
            SDL_Delay(16);
            continue;
        }
        const Uint64 tf0 = SDL_GetTicksNS();
        Uint64 t_emu_ns = 0, t_aud_ns = 0, t_draw_ns = 0, t_pres_ns = 0;
        const int due = menu ? 0 : frames_due();
#if defined(__ANDROID__) && !defined(RG_SDL2)
        if (due == 0 && !menu && !benchmark && !rec_dir) {
            SDL_Delay(1);
            continue;
        }
#endif
#ifdef FH_HAVE_GPU
        SDL_GPUCommandBuffer* gcb = gh.on() ? SDL_AcquireGPUCommandBuffer(gh.dev) : nullptr;
#endif
#ifdef RG_SDL2
        if (due == 0 && !menu && !benchmark && !rec_dir) {
            SDL_Delay(1);
            continue;
        }
        for (int k = 0; k < due && running; k++) {
            const uint16_t tmask = touch_pad.active_mask(cur_ow, cur_oh, st.touch_controls && !menu);
            const uint16_t padw = (uint16_t)(read_pad_port(pads, st, 0) & (uint16_t)~tmask);
            const bool hp1 = pads.size() >= 2;
            const uint16_t pad1 = hp1 ? read_pad_port(pads, st, 1) : 0xFFFF;
            if (k == 0) {
                // If a frame was already kicked on the previous loop, collect it; otherwise run now.
                bool had = false;
                {
                    std::unique_lock<std::mutex> lk(emu_mtx);
                    if (emu_busy || emu_has_result) {
                        emu_cv.wait(lk, [&]() { return !emu_busy; });
                        t_emu_ns += emu_last_ns;
                        emu_has_result = false;
                        had = true;
                    }
                }
                if (!had) {
                    saturn_set_pad(sat, 0, padw);
                    if (hp1) saturn_set_pad(sat, 1, pad1);
                    sat->skip_video = (due > 1);
                    const Uint64 te0 = SDL_GetTicksNS();
                    saturn_run_frame(sat);
                    t_emu_ns += SDL_GetTicksNS() - te0;
                    sat->skip_video = 0;
                }
            } else {
                saturn_set_pad(sat, 0, padw);
                if (hp1) saturn_set_pad(sat, 1, pad1);
                sat->skip_video = (k < due - 1);
                const Uint64 te0 = SDL_GetTicksNS();
                saturn_run_frame(sat);
                t_emu_ns += SDL_GetTicksNS() - te0;
                sat->skip_video = 0;
            }
            if (pad_log) std::fprintf(pad_log, "%lld %04x\n", (long long)sat->frame_count, padw);
            treader.update(sat->wram_hi, tel, padw);
            {
                const int64_t sec_off = (sat->cdb.fad >= sat->cdb.playing_start_fad)
                                            ? (int64_t)(sat->cdb.fad - sat->cdb.playing_start_fad) : 0;
                const int64_t ms = sec_off * 1000 / 150;
                subs.update(sat->cdb.playing_file, ms, st.text_lang, st.subtitles);
            }
            emu_frames++;
            emu_ms_ema += 0.15 * ((double)t_emu_ns / 1e6 - emu_ms_ema);
            const Uint64 ta0 = SDL_GetTicksNS();
            push_audio();
            t_aud_ns += SDL_GetTicksNS() - ta0;
            if (k == due - 1) {
                // Snapshot VDP2 framebuffer (~280 KB memcpy, <0.1 ms) so emu_thr can immediately
                // start the next frame while main thread runs fr.draw + SDL_RenderPresent.
                const int fw = sat->vdp2.frame_w, fh = sat->vdp2.frame_h;
                if (sat->vdp2.frame && fw > 0 && fh > 0) {
                    fr.px.resize((size_t)fw * fh);
                    std::memcpy(fr.px.data(), sat->vdp2.frame, (size_t)fw * fh * 4);
                    fr.gw = fw; fr.gh = fh; fr.live = true;
                    fr.direct_px = fr.px.data();
                }
            }
            if (sat->quit) running = false;
            if (max_frames >= 0 && emu_frames >= max_frames) running = false;
        }
        // Kick next frame asynchronously before fr.draw + SDL_RenderPresent!
        if (running && !menu && (max_frames < 0 || emu_frames + 1 <= max_frames)) {
            const uint16_t ntmask = touch_pad.active_mask(cur_ow, cur_oh, st.touch_controls && !menu);
            const uint16_t np0 = (uint16_t)(read_pad_port(pads, st, 0) & (uint16_t)~ntmask);
            const bool nhp1 = pads.size() >= 2;
            const uint16_t np1 = nhp1 ? read_pad_port(pads, st, 1) : 0xFFFF;
            emu_kick(np0, nhp1, np1);
        }
#else
        for (int k = 0; k < due && running; k++) {
            const uint16_t tmask = touch_pad.active_mask(cur_ow, cur_oh, st.touch_controls && !menu);
            const uint16_t padw = (uint16_t)(read_pad_port(pads, st, 0) & (uint16_t)~tmask);
            saturn_set_pad(sat, 0, padw);
            if (pads.size() >= 2) saturn_set_pad(sat, 1, read_pad_port(pads, st, 1));
            if (pad_log) std::fprintf(pad_log, "%lld %04x\n", (long long)sat->frame_count, padw);
#ifdef FH_HAVE_GPU
            sat->skip_video = (k < due - 1) ? 1 : (gh.on() ? 2 : 0);
#else
            sat->skip_video = (k < due - 1);
#endif
            const Uint64 te0 = SDL_GetTicksNS();
            saturn_run_frame(sat);
            t_emu_ns += SDL_GetTicksNS() - te0;
            sat->skip_video = 0;
            treader.update(sat->wram_hi, tel, padw);
            {
                const int64_t sec_off = (sat->cdb.fad >= sat->cdb.playing_start_fad)
                                            ? (int64_t)(sat->cdb.fad - sat->cdb.playing_start_fad) : 0;
                const int64_t ms = sec_off * 1000 / 150;
                subs.update(sat->cdb.playing_file, ms, st.text_lang, st.subtitles);
            }
            emu_frames++;
            emu_ms_ema += 0.15 * ((double)t_emu_ns / 1e6 - emu_ms_ema);
            const Uint64 ta0 = SDL_GetTicksNS();
            push_audio();
            t_aud_ns += SDL_GetTicksNS() - ta0;
#ifdef FH_HAVE_GPU
            if (gcb) {
                RfTelemetryHints rf_hints;
                rf_hints.valid = tel.valid;
                rf_hints.stage = tel.stage;
                rf_hints.boss_phase = tel.boss_phase;
                rf_hints.overweapon_active = tel.overweapon_active;
                rf_hints.overweapon_energy = tel.overweapon_energy;
                rf_hints.weapon_flare = tel.weapon_flare;
                rf_hints.hit_flare = tel.hit_flare;
                gh.video.set_telemetry(rf_hints);
                vlog_sync(sat);
                gh.video.render(gcb, gh.log);
                vlog_clear(gh.log);
            } else
#endif
            if (k == due - 1) {
                const bool need_tex = !tex_pack.dump_dir.empty() || (tex_pack.enabled && fs::is_directory(tex_pack.pack_dir));
                fr.set_picture(sat->vdp2.frame, sat->vdp2.frame_w, sat->vdp2.frame_h, !need_tex);
                if (need_tex) {
                    const uint64_t h = TexPack::hash_rgba(fr.px.data(), fr.gw, fr.gh);
                    tex_pack.maybe_dump(h, fr.px.data(), fr.gw, fr.gh);
                    if (const TexEntry* rep = tex_pack.lookup(h)) {
                        fr.gw = rep->w; fr.gh = rep->h;
                        fr.px = rep->rgba;
                    }
                }
            }
            if (sat->quit) running = false;
            if (max_frames >= 0 && emu_frames >= max_frames) running = false;
        }
#endif

        int ow = 0, oh = 0;
#if defined(__SWITCH__) && defined(FH_SWITCH_VULKAN)
        const bool vk_fast = sw_vk.active() && !menu && !st.bezel && st.scanlines == 0 &&
                             osd.empty() && !st.show_fps && fr.live &&
                             (fr.direct_px || !fr.px.empty()) && !rec_dir && !shot;
        if (vk_fast) {
            ow = sw_vk.output_width();
            oh = sw_vk.output_height();
            const SDL_FRect dst = fr.game_rect(ow, oh, st);
            const Uint64 tp0 = SDL_GetTicksNS();
            const uint32_t* src_px = fr.direct_px ? fr.direct_px : fr.px.data();
            sw_vk.present(src_px, fr.gw, fr.gh, fr.gw, true, dst, st.linear);
            t_pres_ns = SDL_GetTicksNS() - tp0;
        } else {
#endif
        SDL_GetCurrentRenderOutputSize(ren, &ow, &oh);
        cur_ow = ow; cur_oh = oh;
        const float t = (float)((double)(SDL_GetTicksNS() - t_start) / 1e9);
        SDL_Texture* gpu_pic = nullptr;
#ifdef FH_HAVE_GPU
        if (gcb) {
            gpu_pic = gh.picture(ren, gcb, st, fr.game_rect(ow, oh, st));
            SDL_SubmitGPUCommandBuffer(gcb);
        }
#endif
        const Uint64 td0 = SDL_GetTicksNS();
        fr.draw(ren, ow, oh, st, tel, t, gpu_pic, gpu_pic && st.scanlines > 0, &subs);
        touch_pad.render(ren, ow, oh, st.touch_controls && !menu, st.touch_opacity);
        t_draw_ns = SDL_GetTicksNS() - td0;
        if (menu) menu_ui.render(ren, ow, oh, st, FH_VERSION);
        if (!osd.empty() && SDL_GetTicksNS() < osd_until) {
            const float y = (float)oh - 24.0f;
            SDL_SetRenderDrawColor(ren, 0, 0, 0, 200);
            const SDL_FRect bg{8.0f, y - 6.0f, 8.0f * (float)osd.size() + 16.0f, 20.0f};
            SDL_RenderFillRect(ren, &bg);
            SDL_SetRenderDrawColor(ren, 255, 255, 255, 255);
            SDL_RenderDebugText(ren, 16.0f, y, osd.c_str());
        }
        if (st.show_fps) {
            SDL_SetRenderDrawColor(ren, 255, 255, 0, 255);
            SDL_RenderDebugTextFormat(ren, 8, 8, "%.1f fps  %s", fps, SDL_GetRendererName(ren));
        }
        if (max_frames >= 0 && emu_frames >= max_frames && shot) {
            // Drawn again off screen at 1920x1080, so the picture does not depend on the size
            // the desktop gave the window (tiling window managers resize it).
            SDL_Texture* tt = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, 1920, 1080);
            if (tt && SDL_SetRenderTarget(ren, tt)) {
                fr.draw(ren, 1920, 1080, st, tel, t, gpu_pic, gpu_pic && st.scanlines > 0);
                if (SDL_Surface* sf = SDL_RenderReadPixels(ren, nullptr)) { SDL_SaveBMP(sf, shot); SDL_DestroySurface(sf); }
                SDL_SetRenderTarget(ren, nullptr);
            } else if (SDL_Surface* sf = SDL_RenderReadPixels(ren, nullptr)) { SDL_SaveBMP(sf, shot); SDL_DestroySurface(sf); }
            if (tt) SDL_DestroyTexture(tt);
        }
        bool rec_now = rec_dir && presented % rec_every == 0;
        if (rec_dir && rec_fps > 0)    // one picture per 1/FPS s of wall-clock time (real-time GIFs)
            rec_now = (double)(SDL_GetTicksNS() - loop_t0) / 1e9 * rec_fps >= (double)rec_n;
        if (rec_now) {
            // the whole window as the player sees it (bezel, menu, notices), drawn off screen at a fixed size
            SDL_Texture* tt = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, rec_w, rec_h);
            if (tt && SDL_SetRenderTarget(ren, tt)) {
                fr.draw(ren, rec_w, rec_h, st, tel, t, gpu_pic, gpu_pic && st.scanlines > 0);
                if (menu) menu_ui.render(ren, rec_w, rec_h, st, FH_VERSION);
                if (!osd.empty() && SDL_GetTicksNS() < osd_until) {
                    const float y = (float)rec_h - 24.0f;
                    SDL_SetRenderDrawColor(ren, 0, 0, 0, 200);
                    const SDL_FRect bg{8.0f, y - 6.0f, 8.0f * (float)osd.size() + 16.0f, 20.0f};
                    SDL_RenderFillRect(ren, &bg);
                    SDL_SetRenderDrawColor(ren, 255, 255, 255, 255);
                    SDL_RenderDebugText(ren, 16.0f, y, osd.c_str());
                }
                if (SDL_Surface* sf = SDL_RenderReadPixels(ren, nullptr)) {
                    char path[1024];
                    std::snprintf(path, sizeof path, "%s/%06ld.bmp", rec_dir, rec_fps > 0 ? rec_n : presented / rec_every);
                    rec_n++;
                    SDL_SaveBMP(sf, path);
                    SDL_DestroySurface(sf);
                }
                SDL_SetRenderTarget(ren, nullptr);
            }
            if (tt) SDL_DestroyTexture(tt);
        }
        const Uint64 tp0 = SDL_GetTicksNS();
#if defined(__SWITCH__) && defined(FH_SWITCH_VULKAN)
        if (sw_vk.active() && sw_surf) {
            SDL_RenderPresent(ren);
            const SDL_FRect full{0, 0, (float)sw_vk.output_width(), (float)sw_vk.output_height()};
            sw_vk.present(static_cast<const uint32_t*>(sw_surf->pixels),
                          sw_surf->w, sw_surf->h, sw_surf->pitch / 4, false, full, true);
        } else {
            SDL_RenderPresent(ren);
        }
#else
        SDL_RenderPresent(ren);
#endif
        const Uint64 tp1 = SDL_GetTicksNS();
        t_pres_ns = tp1 - tp0;
#if !defined(RG_SDL2) && !defined(__ANDROID__)
        if (last_pres_end > 0) {
            const double p_ms = (double)(tp1 - last_pres_end) / 1e6;
            if (p_ms >= 5.0 && p_ms <= 40.0) period_ms_ema += 0.10 * (p_ms - period_ms_ema);
        }
        last_pres_end = tp1;
        if (due > 0) {
            const double w_ms = (double)(tp0 - t_work0) / 1e6;
            if (w_ms >= 0.0 && w_ms <= 25.0) work_ms_ema += 0.15 * (w_ms - work_ms_ema);
        }
#endif
#if defined(__SWITCH__) && defined(FH_SWITCH_VULKAN)
        }
#endif
        presented++;
        if (benchmark || av_stats) {
            static double acc_emu = 0, acc_aud = 0, acc_draw = 0, acc_pres = 0;
            static int acc_n = 0, acc_due = 0;
            acc_emu += (double)t_emu_ns / 1e6;
            acc_aud += (double)t_aud_ns / 1e6;
            acc_draw += (double)t_draw_ns / 1e6;
            acc_pres += (double)t_pres_ns / 1e6;
            acc_due += due;
            if (++acc_n >= 60) {
                std::fprintf(stderr, "PERF fps=%.1f emu=%.1fms aud=%.1fms draw=%.1fms pres=%.1fms due=%.2f\n",
                             fps, acc_emu / acc_n, acc_aud / acc_n, acc_draw / acc_n, acc_pres / acc_n,
                             (double)acc_due / acc_n);
                acc_emu = acc_aud = acc_draw = acc_pres = 0;
                acc_n = acc_due = 0;
            }
        }
        if (benchmark && ++frame_no > 60) { bench_ms += (double)(SDL_GetTicksNS() - tf0) / 1e6; bench_n++; }

        fps_frames++;
        const Uint64 now = SDL_GetTicksNS();
        if (now - fps_t0 >= 1000000000ull) { fps = fps_frames * 1e9 / (double)(now - fps_t0); fps_frames = 0; fps_t0 = now; }
    }
#ifdef RG_SDL2
    {
        std::lock_guard<std::mutex> lk(emu_mtx);
        emu_stop = true;
    }
    emu_cv.notify_one();
    if (emu_thr.joinable()) emu_thr.join();
#endif
    if (benchmark && bench_n)
        std::fprintf(stderr, "benchmark: %ld frames, %.2f ms per frame (%.0f fps) at %dx\n", bench_n, bench_ms / (double)bench_n,
                     1000.0 * (double)bench_n / bench_ms, st.render_scale);
    if (av_stats) {
        const double secs = (double)(SDL_GetTicksNS() - t_start) / 1e9;
        std::fprintf(stderr, "av: %.1f s, %ld machine frames (%.2f per s), %ld shown (%.1f per s); audio %s: "
                     "queue %.0f-%.0f ms, rate %.3f-%.3f, %ld underruns, %ld dropped frames\n", secs, emu_frames, emu_frames / secs,
                     presented, presented / secs, audio ? "on" : "off", av_qmax ? av_qmin / 176.4 : 0.0, av_qmax / 176.4,
                     av_rmax > 0.0 ? av_rmin : 1.0, av_rmax > 0.0 ? av_rmax : 1.0,
                     av_underruns, av_drops);
    }
    if (pad_log) std::fclose(pad_log);
    if (max_frames < 0) st.save("settings.ini");      // headless test runs leave the settings alone
#ifdef FH_HAVE_GPU
    gh.release();
#endif
    if (audio) SDL_DestroyAudioStream(audio);
    for (SDL_Gamepad* g : pads) SDL_CloseGamepad(g);
    touch_pad.release();
    fr.release();
    SDL_DestroyRenderer(ren);
#if defined(__SWITCH__) && defined(FH_SWITCH_VULKAN)
    if (sw_surf) SDL_FreeSurface(sw_surf);
    sw_vk.shutdown();
#endif
#ifndef RG_SDL2
    if (gpu_dev) SDL_DestroyGPUDevice((SDL_GPUDevice*)gpu_dev);
#endif
    if (win) SDL_DestroyWindow(win);
    SDL_Quit();
    native_detach(sat);
    saturn_destroy(sat);
    if (has_alt_disc) disc_close(&alt_disc_obj);
    disc_close(&disc);
    return 0;
}
