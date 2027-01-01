#include "menu.h"
#include "saturn_video.h"
#include <algorithm>
#include <cstdio>
#include <cstring>

int MenuUI::item_count(int t) const {
    switch (t) {
    case 0: return 13;  // VIDEO: render mode, output res, tex tier, quality, auto-PBR, bloom, exposure, HD tex, scale, FMV, aspect, fullscreen, FPS
    case 1: return 4;   // AUDIO: engine, volume, boost, CD music
    case 2: return 4;   // BEZEL: bezel, animation, telemetry, scanlines
    case 3: return SB_COUNT + 3;   // INPUT: touch pad toggle, opacity, one row per Saturn button, reset bindings
    case 4: return 4;   // SYSTEM: fast CD, save & resume, defaults, quit
    default: return 1;
    }
}

void MenuUI::next_tab() { tab = (tab + 1) % kNumTabs; sel = std::min(sel, item_count(tab) - 1); }
void MenuUI::prev_tab() { tab = (tab + kNumTabs - 1) % kNumTabs; sel = std::min(sel, item_count(tab) - 1); }

MenuAction MenuUI::handle_key(SDL_Keycode k, Settings& st) {
    MenuAction act;
    const int n = item_count(tab);
    if (k == SDLK_Q || k == SDLK_PAGEUP) { prev_tab(); return act; }
    if (k == SDLK_E || k == SDLK_PAGEDOWN) { next_tab(); return act; }
    if (k == SDLK_UP) { sel = sel <= -1 ? n - 1 : sel - 1; return act; }
    if (k == SDLK_DOWN) { sel = sel >= n - 1 ? -1 : sel + 1; return act; }

    const int d = (k == SDLK_RIGHT) - (k == SDLK_LEFT);
    if (sel == -1) {
        if (d < 0) prev_tab();
        else if (d > 0) next_tab();
        else if (k == SDLK_RETURN) sel = 0;
        return act;
    }
    if (d == 0 && k != SDLK_RETURN) return act;
    const int step = d ? d : 1;
    const bool enter = k == SDLK_RETURN;

    if (tab == 0) {
        if (sel == 0) { st.render_mode = (st.render_mode + step + 4) % 4; act.video_changed = true; }
        else if (sel == 1) { st.output_res = (st.output_res + step + 4) % 4; act.video_changed = true; }
        else if (sel == 2) { st.tex_tier = (st.tex_tier + step + 3) % 3; act.video_changed = true; act.machine_changed = true; }
        else if (sel == 3) { st.rt_quality = (st.rt_quality + step + 3) % 3; act.video_changed = true; }
        else if (sel == 4) { st.pbr_auto_materials = !st.pbr_auto_materials; act.video_changed = true; }
        else if (sel == 5) { st.bloom = SDL_clamp(st.bloom + (enter ? 10 : step * 10), 0, 100); act.video_changed = true; }
        else if (sel == 6) { st.exposure = SDL_clamp(st.exposure + (enter ? 10 : step * 10), 50, 200); act.video_changed = true; }
        else if (sel == 7) { st.hd_textures = !st.hd_textures; act.video_changed = true; act.machine_changed = true; }
        else if (sel == 8) { st.render_scale = (st.render_scale - 1 + step + 8) % 8 + 1; act.video_changed = true; }
        else if (sel == 9) { st.fmv_upscale = !st.fmv_upscale; act.video_changed = true; }
        else if (sel == 10) st.aspect = (st.aspect + step + 4) % 4;
        else if (sel == 11) { st.fullscreen = !st.fullscreen; act.toggle_fullscreen = true; }
        else if (sel == 12) st.show_fps = !st.show_fps;
    } else if (tab == 1) {
        if (sel == 0) st.audio_remaster = !st.audio_remaster;
        else if (sel == 1) st.volume = SDL_clamp(st.volume + (enter ? 0 : step * 10), 0, 100);
        else if (sel == 2) st.boost_db = SDL_clamp(st.boost_db + (enter ? 0 : step * 3), 0, 24);
        else if (sel == 3) { st.cdda_replace = !st.cdda_replace; act.machine_changed = true; }
    } else if (tab == 2) {
        if (sel == 0) st.bezel = !st.bezel;
        else if (sel == 1) st.bezel_anim = !st.bezel_anim;
        else if (sel == 2) st.bezel_hud = !st.bezel_hud;
        else if (sel == 3) st.scanlines = (st.scanlines + step + 3) % 3;
    } else if (tab == kInputTab) {
        if (sel == 0) st.touch_controls = !st.touch_controls;
        else if (sel == 1) st.touch_opacity = SDL_clamp(st.touch_opacity + (enter ? 15 : step * 10), 25, 100);
        else if (enter && sel >= 2 && sel < SB_COUNT + 2) capture = sel - 2;
        else if (enter && sel == SB_COUNT + 2) st.reset_bindings();
    } else if (tab == 4) {
        if (sel == 0) { st.fast_cd = !st.fast_cd; act.machine_changed = true; }
        else if (sel == 1 && enter) { st.save("settings.ini"); act.close_menu = true; }
        else if (sel == 2 && enter) { st.reset_defaults(); act.video_changed = true; act.machine_changed = true; }
        else if (sel == 3 && enter) { st.save("settings.ini"); act.quit_app = true; }
    }
    return act;
}

MenuAction MenuUI::handle_tap(float nx, float ny, int ow, int oh, Settings& st) {
    MenuAction act;
    if (ow <= 0 || oh <= 0) return act;
    const int k = SDL_max(1, SDL_min(ow / 420, oh / 240));
    const float lw = (float)ow / (float)k, lh = (float)oh / (float)k;
    const float lx = nx * lw, ly = ny * lh;
    const float pw = std::min(lw * 0.86f, 380.0f), ph = std::min(lh * 0.86f, 222.0f);
    const float px = (lw - pw) * 0.5f, py = (lh - ph) * 0.5f;

    // Tap outside the menu panel closes the menu cleanly
    if (lx < px || lx > px + pw || ly < py || ly > py + ph) {
        capture = -1;
        st.save("settings.ini");
        act.close_menu = true;
        return act;
    }

    // Tab bar hit test
    const float tab_y = py + 24.0f, tab_h = 16.0f, tab_w = (pw - 24.0f) / (float)kNumTabs;
    if (ly >= tab_y - 3.0f && ly <= tab_y + tab_h + 3.0f && lx >= px + 12.0f && lx <= px + pw - 12.0f) {
        const int t = SDL_clamp((int)((lx - (px + 12.0f)) / tab_w), 0, kNumTabs - 1);
        tab = t;
        sel = 0;
        capture = -1;
        return act;
    }

    // Row hit test
    const int n = item_count(tab);
    const float row_h = tab == kInputTab ? 8.5f : (n >= 10 ? 10.4f : (n >= 8 ? 15.0f : 17.0f));
    const float y0 = tab_y + tab_h + (tab == kInputTab ? 5.0f : (n >= 10 ? 5.0f : (n >= 8 ? 10.0f : 12.0f)));
    const float hl_y = tab == kInputTab ? 1.0f : (n >= 10 ? 1.2f : 3.0f);
    if (ly >= y0 - hl_y && ly <= y0 - hl_y + (float)n * row_h) {
        const int idx = SDL_clamp((int)((ly - (y0 - hl_y)) / row_h), 0, n - 1);
        sel = idx;
        capture = -1;
        // Left third decreases/steps back; right two-thirds toggles/increases/activates
        const bool left_side = (lx < px + pw * 0.38f);
        if (tab == 0 && (sel <= 3 || sel == 5 || sel == 6 || sel == 8))
            return handle_key(left_side ? SDLK_LEFT : SDLK_RIGHT, st);
        if (tab == 1 && (sel == 1 || sel == 2)) return handle_key(left_side ? SDLK_LEFT : SDLK_RIGHT, st);
        if (tab == kInputTab && sel == 1) return handle_key(left_side ? SDLK_LEFT : SDLK_RIGHT, st);
        return handle_key(SDLK_RETURN, st);
    }
    return act;
}

void MenuUI::render(SDL_Renderer* ren, int ow, int oh, const Settings& st, const char* version) const {
    const int k = SDL_max(1, SDL_min(ow / 420, oh / 240));
    const float lw = (float)ow / (float)k, lh = (float)oh / (float)k;

    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(ren, 12, 4, 8, 220);
    SDL_FRect full{0, 0, (float)ow, (float)oh};
    SDL_RenderFillRect(ren, &full);
    SDL_SetRenderScale(ren, (float)k, (float)k);

    auto centered = [&](float y, const char* t) {
        SDL_RenderDebugText(ren, (lw - 8.0f * (float)std::strlen(t)) * 0.5f, y, t);
    };

    const float pw = std::min(lw * 0.86f, 380.0f), ph = std::min(lh * 0.86f, 222.0f);
    const float px = (lw - pw) * 0.5f, py = (lh - ph) * 0.5f;
    SDL_SetRenderDrawColor(ren, 28, 8, 14, 248);
    SDL_FRect panel{px, py, pw, ph};
    SDL_RenderFillRect(ren, &panel);
    // Metallic cobalt-cyan frame with RVR-01 Gauntlet accent bar along the top.
    SDL_SetRenderDrawColor(ren, 72, 195, 245, 255);
    SDL_FRect fr[4] = {{px, py, pw, 1}, {px, py + ph - 1, pw, 1}, {px, py, 1, ph}, {px + pw - 1, py, 1, ph}};
    for (const SDL_FRect& r : fr) SDL_RenderFillRect(ren, &r);
    static const uint8_t kAccent[3][3] = {{45, 195, 255}, {65, 120, 255}, {255, 165, 45}};
    for (int i = 0; i < 3; i++) {
        SDL_SetRenderDrawColor(ren, kAccent[i][0], kAccent[i][1], kAccent[i][2], 255);
        SDL_FRect b{px + 1 + (pw - 2) * (float)i / 3.0f, py + 1, (pw - 2) / 3.0f, 2};
        SDL_RenderFillRect(ren, &b);
    }

    char title[64];
    std::snprintf(title, sizeof title, "THUNDER FORCE V  %s", version ? version : "");
    SDL_SetRenderDrawColor(ren, 215, 244, 255, 255);
    centered(py + 9.0f, title);

    static const char* const kTabs[kNumTabs] = {"VIDEO", "AUDIO", "BEZEL", "INPUT", "SYSTEM"};
    const float tab_y = py + 24.0f, tab_h = 16.0f, tab_w = (pw - 24.0f) / (float)kNumTabs;
    for (int t = 0; t < kNumTabs; ++t) {
        const float tx = px + 12.0f + (float)t * tab_w;
        const bool active = t == tab, focused = active && sel == -1;
        if (focused) SDL_SetRenderDrawColor(ren, 170, 40, 40, 255);
        else if (active) SDL_SetRenderDrawColor(ren, 92, 24, 30, 255);
        else SDL_SetRenderDrawColor(ren, 44, 14, 20, 220);
        SDL_FRect tr{tx + 2.0f, tab_y, tab_w - 4.0f, tab_h};
        SDL_RenderFillRect(ren, &tr);
        if (active) {
            SDL_SetRenderDrawColor(ren, 230, 180, 80, 255);
            SDL_FRect u{tx + 2.0f, tab_y + tab_h - 2.0f, tab_w - 4.0f, 2.0f};
            SDL_RenderFillRect(ren, &u);
        }
        SDL_SetRenderDrawColor(ren, active ? 255 : 170, active ? 245 : 140, active ? 225 : 130, 255);
        SDL_RenderDebugText(ren, tx + (tab_w - 8.0f * (float)std::strlen(kTabs[t])) * 0.5f, tab_y + 4.0f, kTabs[t]);
    }

    static const char* const kAspects[] = {"4:3 Original", "Integer", "Full Screen", "16:9 Widescreen"};
    static const char* const kScan[] = {"Off", "Subtle", "Strong"};
    static const char* const kRenderModes[] = {"Original", "HD PBR", "Ray Tracing", "Path Tracing"};
    static const char* const kOutRes[] = {"Native Scale", "1080p (Full HD)", "2K (1440p QHD)", "4K (2160p UHD)"};
    static const char* const kTexTier[] = {"1080p (2K Atlas)", "2K (4K Atlas)", "4K (4K Ultra)"};
    static const char* const kQual[] = {"Low (Fast 60+)", "Medium (60 FPS)", "High (Ultra)"};
    char lines[SB_COUNT + 3][72];
    const char* help = "";
    const char* const kTabHelp = "Left/Right or Q/E (L1/R1) to switch tabs";
    const int n = item_count(tab);

    if (tab == 0) {
        const int sc = st.render_scale;
        std::snprintf(lines[0],  72, "Render Mode       < %s >", kRenderModes[st.render_mode]);
        std::snprintf(lines[1],  72, "Output Res        < %s >", kOutRes[st.output_res]);
        std::snprintf(lines[2],  72, "PBR Texture Tier  < %s >", kTexTier[st.tex_tier]);
        std::snprintf(lines[3],  72, "RT/PT Quality     < %s >", kQual[st.rt_quality]);
        std::snprintf(lines[4],  72, "PBR Auto-Mat      < %s >", st.pbr_auto_materials ? "On" : "Off");
        std::snprintf(lines[5],  72, "Bloom / Glow      < %d%% >", st.bloom);
        std::snprintf(lines[6],  72, "Exposure          < %.1fx >", (float)st.exposure / 100.0f);
        std::snprintf(lines[7],  72, "HD Textures       < %s >", st.hd_textures ? "ON (PBR Pack)" : "Off (Original)");
        std::snprintf(lines[8],  72, "VDP1/2 Base Res   < %dx (%dx%d) >", sc, SAT_WIDTH * sc, SAT_HEIGHT * sc);
        std::snprintf(lines[9],  72, "FMV Upscale       < %s >", st.fmv_upscale ? "On" : "Off");
        std::snprintf(lines[10], 72, "Aspect Ratio      < %s >", kAspects[st.aspect]);
        std::snprintf(lines[11], 72, "Fullscreen        < %s >", st.fullscreen ? "On" : "Off");
        std::snprintf(lines[12], 72, "FPS Overlay       < %s >", st.show_fps ? "On" : "Off");
        static const char* const kHelp[13] = {
            "Re:Frame GPU pipeline (F8 toggle, F9 cycle)", "Target output: Native, 1080p, 2K, or 4K",
            "HD PBR pack tier: textures/1080p, 2k, or 4k", "Adaptive RT/PT ray budget for locked 60 FPS",
            "Heuristic metallic/ocean PBR & wave normals", "Selective HDR emissive & anamorphic bloom",
            "ACES filmic tonemap exposure", "Load per-sprite textures/ PBR replacement packs",
            "Saturn VDP1/VDP2 base render scale (1x-8x)", "Smooth the movies at 2x and above",
            "Full Screen fills display (bezel off)", "Toggle fullscreen (F11)",
            "Show live FPS and GPU backend"};
        help = sel >= 0 ? kHelp[sel] : kTabHelp;
    } else if (tab == 1) {
        std::snprintf(lines[0], 72, "Audio Engine      < %s >", st.audio_remaster ? "REMASTER (DSP)" : "Original (SCSP)");
        std::snprintf(lines[1], 72, "Master Volume     < %d%% >", st.volume);
        std::snprintf(lines[2], 72, "Audio Boost       < +%d dB >", st.boost_db);
        std::snprintf(lines[3], 72, "CD Music          < %s >", st.cdda_replace ? "Replacement" : "Disc");
        static const char* const kHelp[4] = {
            "Original SCSP mix or Remaster DSP", "Master output volume",
            "Gain before the soft limiter", "Use music/trackNN.flac|ogg|wav if present"};
        help = sel >= 0 ? kHelp[sel] : kTabHelp;
    } else if (tab == 2) {
        std::snprintf(lines[0], 72, "16:9 Bezel        < %s >", st.bezel ? "On" : "Off");
        std::snprintf(lines[1], 72, "Bezel Animation   < %s >", st.bezel_anim ? "On" : "Off");
        std::snprintf(lines[2], 72, "Cockpit Telemetry < %s >", st.bezel_hud ? "On" : "Off");
        std::snprintf(lines[3], 72, "CRT Scanlines     < %s >", kScan[st.scanlines]);
        static const char* const kHelp[4] = {
            "M2 ShotTriggers gadget bezel (hides on 4:3)", "Live animations, Over Drive pulse, boss strobe",
            "Live RAM gadgets (weapons, speed, score, pad)", "CRT beam and mask (GPU) or scanlines"};
        help = sel >= 0 ? kHelp[sel] : kTabHelp;
    } else if (tab == kInputTab) {
        std::snprintf(lines[0], 72, "Saturn Touch Pad  < %s >", st.touch_controls ? "On" : "Off");
        std::snprintf(lines[1], 72, "Touch Opacity     < %d%% >", st.touch_opacity);
        for (int b = 0; b < SB_COUNT; b++) {
            const char* kn = st.key[b].empty() ? "-" : st.key[b].c_str();
            if (b == capture) std::snprintf(lines[b + 2], 72, "%-6s  press a key or pad button...", kSatButtons[b].label);
            else std::snprintf(lines[b + 2], 72, "%-6s  Key %-11.11s Pad %s", kSatButtons[b].label, kn, pad_input_name(st.pad[b]));
        }
        std::snprintf(lines[SB_COUNT + 2], 72, "Reset Bindings");
        help = capture >= 0 ? "Esc cancels, Backspace clears the key"
             : sel == 0 ? "Show/hide Saturn pad (2-finger tap: menu)"
             : sel == 1 ? "Adjust on-screen Saturn touch pad opacity"
             : sel == SB_COUNT + 2 ? "Back to the default keys and buttons"
             : sel >= 2 ? "Enter/South, then the new key or button" : kTabHelp;
    } else {
        std::snprintf(lines[0], 72, "Fast CD Loading   < %s >", st.fast_cd ? "On" : "Off (original)");
        std::snprintf(lines[1], 72, "Save Settings & Resume");
        std::snprintf(lines[2], 72, "Reset Defaults");
        std::snprintf(lines[3], 72, "Quit");
        static const char* const kHelp[4] = {
            "Serve disc reads instantly", "Write settings.ini and resume",
            "Restore default settings", "Save settings and exit"};
        help = sel >= 0 ? kHelp[sel] : kTabHelp;
    }

    const float row_h = tab == kInputTab ? 8.5f : (n >= 10 ? 10.4f : (n >= 8 ? 15.0f : 17.0f));
    const float y0 = tab_y + tab_h + (tab == kInputTab ? 5.0f : (n >= 10 ? 5.0f : (n >= 8 ? 10.0f : 12.0f)));
    const float hl_h = tab == kInputTab ? 8.5f : (n >= 10 ? 9.8f : (n >= 8 ? 14.0f : 15.0f));
    const float hl_y = tab == kInputTab ? 1.0f : (n >= 10 ? 1.2f : 3.0f);
    for (int i = 0; i < n; ++i) {
        const float y = y0 + (float)i * row_h;
        if (i == sel) {
            SDL_SetRenderDrawColor(ren, 86, 22, 30, 245);
            SDL_FRect hl{px + 14.0f, y - hl_y, pw - 28.0f, hl_h};
            SDL_RenderFillRect(ren, &hl);
            SDL_SetRenderDrawColor(ren, 240, 190, 80, 255);
            SDL_FRect ind{px + 14.0f, y - hl_y, 3.0f, hl_h};
            SDL_RenderFillRect(ren, &ind);
        }
        SDL_SetRenderDrawColor(ren, i == sel ? 255 : 205, i == sel ? 228 : 180, i == sel ? 150 : 170, 255);
        SDL_RenderDebugText(ren, px + 24.0f, y, lines[i]);
    }
    SDL_SetRenderDrawColor(ren, 235, 190, 110, 255);
    centered(py + ph - 28.0f, help);
    SDL_SetRenderDrawColor(ren, 160, 130, 130, 255);
    centered(py + ph - 14.0f, "Q/E or L1/R1: Tabs  Arrows: Move  Esc: Close");
    SDL_SetRenderScale(ren, 1.0f, 1.0f);
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
}
