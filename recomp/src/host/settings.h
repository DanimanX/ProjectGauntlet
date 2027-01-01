#pragma once
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include "input_map.h"

// settings.ini: key=value lines, '#' comments. Same format as the other recomp hosts.
struct Settings {
    std::string disc;              // .cue / .iso of the user's own disc
    std::string alt_disc;          // optional secondary disc for JP/EN audio overlay (e.g. Undub + USA)
    std::string bios;              // the user's own Saturn BIOS ROM; empty = look for one (see find_bios), "hle" = built-in
    int window_scale = 3;          // initial window height = 240 * window_scale
    int render_scale = 1;          // internal resolution multiplier 1..8 (GPU video: VDP1/VDP2 redrawn at N x)
    int render_mode = 0;           // 0 = Original, 1 = HD PBR, 2 = Ray Tracing, 3 = Path Tracing
    int rt_quality = 1;            // 0 = Low, 1 = Medium, 2 = High
    int tex_tier = 0;              // 0 = 1080p (2K atlas), 1 = 2K (4K atlas), 2 = 4K (4K atlas 512px)
    int output_res = 0;            // 0 = Native Scale, 1 = 1080p, 2 = 2K (1440p), 3 = 4K (2160p)
    bool pbr_auto_materials = true;// heuristic PBR materials + procedural normal/roughness
    int bloom = 50;                // 0..100 % emissive & highlight bloom
    int exposure = 100;            // 50..200 % exposure (0.5x..2.0x)
    int aspect = 0;                // 0 = 4:3 (with 16:9 bezel), 1 = integer, 2 = full screen (fill), 3 = 16:9 widescreen
    bool linear = false;
    bool show_fps = false;
#ifdef __ANDROID__
    bool fullscreen = true;
    int volume = 100;              // 0..100
    int boost_db = 12;             // 0..24 dB before the soft limiter
    bool audio_remaster = false;   // Original SCSP mix or Remaster DSP
    bool cdda_replace = true;      // use music/trackNN.flac|ogg|wav when present instead of the disc's CD-DA
    int audio_lang = 0;            // 0 = Japanese (default), 1 = English
    int text_lang = 0;             // 0 = English (default), 1 = Japanese
    bool subtitles = true;         // show subtitles (English by default) during voiced FMVs / cutscenes
    bool hd_textures = false;      // live xBR on VDP1 sprites / VDP2 tiles + textures/ PNG packs
    bool fmv_upscale = true;       // smooth upscale + deblock of Cinepak movies
    bool fast_cd = true;           // serve CD reads instantly (off = original seek/read timing)
    bool bezel = false;            // 16:9 illustrated RVR-01 Gauntlet cockpit bezel (toggleable in BEZEL tab)
    bool bezel_anim = true;        // shield core, weapon LEDs, reactor, plasma particles
    bool bezel_hud = true;         // live RAM telemetry panels (weapons, CRAW, speed, Over Weapon)
    int scanlines = 0;             // 0 = Off, 1 = Subtle, 2 = Strong
    bool touch_controls = true;    // Sega Saturn virtual touch controller overlay (toggleable in INPUT tab)
    int touch_opacity = 65;        // 25..100 % opacity for touch controller overlay
#else
    bool fullscreen = false;
    int volume = 100;              // 0..100
    int boost_db = 12;             // 0..24 dB before the soft limiter
    bool audio_remaster = true;    // Original SCSP mix or Remaster DSP
    bool cdda_replace = true;      // use music/trackNN.flac|ogg|wav when present instead of the disc's CD-DA
    int audio_lang = 0;            // 0 = Japanese (default), 1 = English
    int text_lang = 0;             // 0 = English (default), 1 = Japanese
    bool subtitles = true;         // show subtitles (English by default) during voiced FMVs / cutscenes
    bool hd_textures = false;      // live xBR on VDP1 sprites / VDP2 tiles + textures/ PNG packs
    bool fmv_upscale = true;       // smooth upscale + deblock of Cinepak movies
    bool fast_cd = true;           // serve CD reads instantly (off = original seek/read timing)
    bool bezel = true;             // 16:9 illustrated RVR-01 Gauntlet cockpit bezel
    bool bezel_anim = true;        // shield core, weapon LEDs, reactor, plasma particles
    bool bezel_hud = true;         // live RAM telemetry panels (weapons, CRAW, speed, Over Weapon)
    int scanlines = 0;             // 0 = Off, 1 = Subtle, 2 = Strong
    bool touch_controls = false;   // Sega Saturn virtual touch controller overlay (toggleable in INPUT tab)
    int touch_opacity = 65;        // 25..100 % opacity for touch controller overlay
#endif
    std::string renderer = "auto"; // auto | gpu (GPU video, Vulkan) | vulkan | direct3d12 | metal | opengl | opengles2 | software
    std::string key[SB_COUNT];     // keyboard key per Saturn button (SDL scancode name, "" = none)
    int pad[SB_COUNT];             // gamepad input per Saturn button (input_map.h)

    Settings() { reset_bindings(); }
    void reset_bindings() {
        for (int i = 0; i < SB_COUNT; i++) { key[i] = kSatButtons[i].key; pad[i] = pad_input_from_name(kSatButtons[i].pad); }
    }

    void reset_defaults() {
        std::string d = disc, ad = alt_disc, b = bios;
        *this = Settings{};
        disc = d;
        alt_disc = ad;
        bios = b;
    }

    static int clampi(int v, int lo, int hi, int def) { return (v < lo || v > hi) ? def : v; }

    void load(const char* path) {
        FILE* f = std::fopen(path, "r");
        if (!f) return;
        char line[1200];
        while (std::fgets(line, sizeof line, f)) {
            char* eq = std::strchr(line, '=');
            if (line[0] == '#' || !eq) continue;
            *eq = 0;
            char* v = eq + 1;
            v[std::strcspn(v, "\r\n")] = 0;
            std::string k = line;
            const int iv = std::atoi(v);
            if (k == "disc") disc = v;
            else if (k == "alt_disc") alt_disc = v;
            else if (k == "bios") bios = v;
            else if (k == "window_scale") window_scale = iv;
            else if (k == "render_scale") render_scale = iv;
            else if (k == "render_mode") render_mode = iv;
            else if (k == "rt_quality") rt_quality = iv;
            else if (k == "tex_tier") tex_tier = iv;
            else if (k == "output_res") output_res = iv;
            else if (k == "pbr_auto_materials") pbr_auto_materials = iv != 0;
            else if (k == "bloom") bloom = iv;
            else if (k == "exposure") exposure = iv;
            else if (k == "aspect") aspect = iv;
            else if (k == "linear") linear = iv != 0;
            else if (k == "show_fps") show_fps = iv != 0;
            else if (k == "fullscreen") fullscreen = iv != 0;
            else if (k == "volume") volume = iv;
            else if (k == "boost_db") boost_db = iv;
            else if (k == "audio_remaster") audio_remaster = iv != 0;
            else if (k == "cdda_replace") cdda_replace = iv != 0;
            else if (k == "audio_lang") audio_lang = iv;
            else if (k == "text_lang") text_lang = iv;
            else if (k == "subtitles") subtitles = iv != 0;
            else if (k == "hd_textures") hd_textures = iv != 0;
            else if (k == "fmv_upscale") fmv_upscale = iv != 0;
            else if (k == "fast_cd") fast_cd = iv != 0;
            else if (k == "bezel") bezel = iv != 0;
            else if (k == "bezel_anim") bezel_anim = iv != 0;
            else if (k == "bezel_hud") bezel_hud = iv != 0;
            else if (k == "scanlines") scanlines = iv;
            else if (k == "touch_controls") touch_controls = iv != 0;
            else if (k == "touch_opacity") touch_opacity = iv;
            else if (k == "renderer") renderer = v;
            else if (k.rfind("key_", 0) == 0 || k.rfind("pad_", 0) == 0) {
                for (int b = 0; b < SB_COUNT; b++) {
                    if (k.compare(4, std::string::npos, kSatButtons[b].name)) continue;
                    if (k[0] == 'k') key[b] = v; else pad[b] = pad_input_from_name(v);
                }
            }
        }
        std::fclose(f);
        render_scale = clampi(render_scale, 1, 8, 1);
        render_mode = clampi(render_mode, 0, 3, 0);
        rt_quality = clampi(rt_quality, 0, 2, 1);
        tex_tier = clampi(tex_tier, 0, 2, 0);
        output_res = clampi(output_res, 0, 3, 0);
        bloom = clampi(bloom, 0, 100, 50);
        exposure = clampi(exposure, 50, 200, 100);
        window_scale = clampi(window_scale, 1, 8, 3);
        volume = clampi(volume, 0, 100, 100);
        boost_db = clampi(boost_db, 0, 24, 12);
        aspect = clampi(aspect, 0, 3, 0);
        audio_lang = clampi(audio_lang, 0, 1, 0);
        text_lang = clampi(text_lang, 0, 1, 0);
        scanlines = clampi(scanlines, 0, 2, 0);
        touch_opacity = clampi(touch_opacity, 25, 100, 65);
    }

    void save(const char* path) const {
        FILE* f = std::fopen(path, "w");
        if (!f) return;
        std::fprintf(f,
            "# ProjectGauntlet (Thunder Force V recomp) settings\n"
            "disc=%s\nalt_disc=%s\nbios=%s\nwindow_scale=%d\nrender_scale=%d\n"
            "render_mode=%d\nrt_quality=%d\ntex_tier=%d\noutput_res=%d\npbr_auto_materials=%d\nbloom=%d\nexposure=%d\n"
            "aspect=%d\nlinear=%d\nshow_fps=%d\nfullscreen=%d\n"
            "volume=%d\nboost_db=%d\naudio_remaster=%d\ncdda_replace=%d\n"
            "audio_lang=%d\ntext_lang=%d\nsubtitles=%d\n"
            "hd_textures=%d\nfmv_upscale=%d\nfast_cd=%d\n"
            "bezel=%d\nbezel_anim=%d\nbezel_hud=%d\nscanlines=%d\ntouch_controls=%d\ntouch_opacity=%d\nrenderer=%s\n",
            disc.c_str(), alt_disc.c_str(), bios.c_str(), window_scale, render_scale,
            render_mode, rt_quality, tex_tier, output_res, pbr_auto_materials, bloom, exposure,
            aspect, linear, show_fps, fullscreen,
            volume, boost_db, audio_remaster, cdda_replace,
            audio_lang, text_lang, subtitles,
            hd_textures, fmv_upscale, fast_cd,
            bezel, bezel_anim, bezel_hud, scanlines, touch_controls, touch_opacity, renderer.c_str());
        std::fprintf(f, "# controls: key_<button>=SDL key name (empty = none), pad_<button>=south east west north\n"
                        "# back guide start lstick rstick l1 r1 l2 r2 up down left right none\n");
        for (int b = 0; b < SB_COUNT; b++) std::fprintf(f, "key_%s=%s\n", kSatButtons[b].name, key[b].c_str());
        for (int b = 0; b < SB_COUNT; b++) std::fprintf(f, "pad_%s=%s\n", kSatButtons[b].name, pad_input_name(pad[b]));
        std::fclose(f);
    }
};
