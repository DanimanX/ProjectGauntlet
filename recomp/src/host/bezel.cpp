#include "bezel.h"
#include "image.h"
#ifndef RG_SDL2
#include "rg_font8x8.h"
#endif
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

static constexpr float kPi = 3.14159265358979323846f;

// ------------------------------------------------------------------------------ layout

static bool parse_floats(const char* v, float* out, int n) {
    for (int i = 0; i < n; i++) {
        char* end;
        out[i] = std::strtof(v, &end);
        if (end == v) return false;
        v = end;
        while (*v == ',' || *v == ' ') v++;
    }
    return true;
}

bool BezelLayout::load(const std::string& ini_path) {
    FILE* f = std::fopen(ini_path.c_str(), "r");
    if (!f) return false;
    char line[512];
    bool have_window = false;
    while (std::fgets(line, sizeof line, f)) {
        char* eq = std::strchr(line, '=');
        if (line[0] == '#' || !eq) continue;
        *eq = 0;
        char* v = eq + 1;
        v[std::strcspn(v, "\r\n")] = 0;
        const std::string k = line;
        float a[4];
        if (k == "image") image = v;
        else if (k == "window" && parse_floats(v, a, 4)) { window = {a[0], a[1], a[2] + 1, a[3] + 1}; have_window = true; }
        else if (k == "panel.stage" && parse_floats(v, a, 4)) panel_stage = {a[0], a[1], a[2], a[3]};
        else if (k == "panel.weapons" && parse_floats(v, a, 4)) panel_weapons = {a[0], a[1], a[2], a[3]};
        else if (k == "panel.speed" && parse_floats(v, a, 4)) panel_speed = {a[0], a[1], a[2], a[3]};
        else if (k == "panel.craw" && parse_floats(v, a, 4)) panel_craw = {a[0], a[1], a[2], a[3]};
        else if (k == "panel.stock" && parse_floats(v, a, 4)) panel_stock = {a[0], a[1], a[2], a[3]};
        else if (k == "panel.score" && parse_floats(v, a, 4)) panel_score = {a[0], a[1], a[2], a[3]};
        else if (k == "panel.overweapon" && parse_floats(v, a, 4)) panel_overweapon = {a[0], a[1], a[2], a[3]};
        else if (k == "panel.threat" && parse_floats(v, a, 4)) panel_threat = {a[0], a[1], a[2], a[3]};
        else if (k == "panel.input" && parse_floats(v, a, 4)) panel_input = {a[0], a[1], a[2], a[3]};
        else if (k == "panel.system" && parse_floats(v, a, 4)) panel_system = {a[0], a[1], a[2], a[3]};
    }
    std::fclose(f);
    return have_window && !image.empty();
}

// ---------------------------------------------------------------------------- renderer

BezelRenderer::~BezelRenderer() { release(); }

void BezelRenderer::release() {
    if (art_tex_) { SDL_DestroyTexture(art_tex_); art_tex_ = nullptr; }
    if (glow_tex_) { SDL_DestroyTexture(glow_tex_); glow_tex_ = nullptr; }
    if (font_tex_) { SDL_DestroyTexture(font_tex_); font_tex_ = nullptr; }
    owner_ = nullptr;
}

bool BezelRenderer::load(const std::vector<std::string>& dirs, const char* name) {
    for (const std::string& d : dirs) {
        const std::string base = d.empty() ? std::string() : d + "/";
        BezelLayout lay;
        if (!lay.load(base + name + ".ini")) continue;
        int w = 0, h = 0;
        uint8_t* px = fh_image_load((base + lay.image).c_str(), &w, &h);
        if (!px) {
            std::fprintf(stderr, "bezel: cannot decode %s%s\n", base.c_str(), lay.image.c_str());
            continue;
        }
        pixels_.assign(px, px + (size_t)w * h * 4);
        fh_image_free(px);
        lay.img_w = w;
        lay.img_h = h;
        lay_ = lay;
        release();
        return true;
    }
    return false;
}

bool BezelRenderer::is_active(int out_w, int out_h, const BezelConfig& cfg) const {
    if (!cfg.enabled || !loaded() || out_w <= 0 || out_h <= 0) return false;
    return (float)out_w / (float)out_h >= 1.48f;
}

void BezelRenderer::art_rect(int out_w, int out_h, float& s, float& ox, float& oy) const {
    s = std::min((float)out_w / (float)lay_.img_w, (float)out_h / (float)lay_.img_h);
    ox = ((float)out_w - (float)lay_.img_w * s) * 0.5f;
    oy = ((float)out_h - (float)lay_.img_h * s) * 0.5f;
}

SDL_FRect BezelRenderer::compute_game_rect(int out_w, int out_h, const BezelConfig& cfg) const {
    if (!is_active(out_w, out_h, cfg)) return SDL_FRect{0, 0, (float)out_w, (float)out_h};
    float s, ox, oy;
    art_rect(out_w, out_h, s, ox, oy);
    const float wx = ox + lay_.window.x0 * s, wy = oy + lay_.window.y0 * s;
    const float ww = (lay_.window.x1 - lay_.window.x0) * s, wh = (lay_.window.y1 - lay_.window.y0) * s;
    float gw = ww, gh = ww * 0.75f;
    if (gh > wh) { gh = wh; gw = wh * (4.0f / 3.0f); }
    return SDL_FRect{std::floor(wx + (ww - gw) * 0.5f), std::floor(wy + (wh - gh) * 0.5f), std::floor(gw), std::floor(gh)};
}

void BezelRenderer::ensure_textures(SDL_Renderer* ren) {
    if (owner_ == ren && art_tex_) return;
    release();
    owner_ = ren;
    art_tex_ = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, lay_.img_w, lay_.img_h);
    if (art_tex_) {
        SDL_UpdateTexture(art_tex_, nullptr, pixels_.data(), lay_.img_w * 4);
        SDL_SetTextureScaleMode(art_tex_, SDL_SCALEMODE_LINEAR);
    }
    const int n = 64;
    std::vector<uint8_t> glow((size_t)n * n * 4);
    for (int y = 0; y < n; y++) {
        for (int x = 0; x < n; x++) {
            const float dx = ((float)x + 0.5f) / (n * 0.5f) - 1.0f;
            const float dy = ((float)y + 0.5f) / (n * 0.5f) - 1.0f;
            const float d = std::sqrt(dx * dx + dy * dy);
            const float g = std::max(0.0f, 1.0f - d);
            uint8_t* gp = &glow[((size_t)y * n + x) * 4];
            gp[0] = gp[1] = gp[2] = 255;
            gp[3] = (uint8_t)std::min(255.0f, g * g * 255.0f);
        }
    }
    glow_tex_ = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, n, n);
    if (glow_tex_) {
        SDL_UpdateTexture(glow_tex_, nullptr, glow.data(), n * 4);
        SDL_SetTextureBlendMode(glow_tex_, SDL_BLENDMODE_ADD);
        SDL_SetTextureScaleMode(glow_tex_, SDL_SCALEMODE_LINEAR);
    }
    // 16x6 padded glyph atlas (ASCII 32..127, each 8x8 inside a 10x10 cell with 1px transparent gutter)
    // Used when rendering text at non-integer or sub-1x display scales (e.g. 720p handhelds).
    const int fw = 16 * 10, fh = 6 * 10;
    std::vector<uint8_t> atlas((size_t)fw * fh * 4, 0);
    for (int ch = 32; ch < 128; ch++) {
        const int idx = ch - 32;
        const int cx = (idx % 16) * 10 + 1;
        const int cy = (idx / 16) * 10 + 1;
        const unsigned char* gl = rg_font8x8 + (size_t)ch * 8;
        for (int row = 0; row < 8; row++) {
            const unsigned char bits = gl[row];
            for (int col = 0; col < 8; col++) {
                if (!(bits & (1u << col))) continue;
                uint8_t* p = &atlas[((size_t)(cy + row) * fw + (cx + col)) * 4];
                p[0] = p[1] = p[2] = p[3] = 255;
            }
        }
    }
    font_tex_ = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, fw, fh);
    if (font_tex_) {
        SDL_UpdateTexture(font_tex_, nullptr, atlas.data(), fw * 4);
        SDL_SetTextureBlendMode(font_tex_, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(font_tex_, SDL_SCALEMODE_LINEAR);
    }
}

void BezelRenderer::render_back(SDL_Renderer* ren, int out_w, int out_h, const BezelConfig& cfg) {
    if (!is_active(out_w, out_h, cfg)) return;
    ensure_textures(ren);
    if (!art_tex_) return;
    float s, ox, oy;
    art_rect(out_w, out_h, s, ox, oy);
    SDL_FRect d{ox, oy, (float)lay_.img_w * s, (float)lay_.img_h * s};
    SDL_RenderTexture(ren, art_tex_, nullptr, &d);
}

// ------------------------------------------------------------------ M2 gadget helpers

namespace {

struct DrawCtx {
    SDL_Renderer* ren;
    SDL_Texture* glow;
    SDL_Texture* font;
    float s, ox, oy;
    std::vector<SDL_FRect> glyphs;

    float sx(float x) const { return ox + x * s; }
    float sy(float y) const { return oy + y * s; }
    float sw(float w) const { return w * s; }

    void fill(float x, float y, float w, float h, uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) const {
        SDL_SetRenderDrawColor(ren, r, g, b, a);
        SDL_FRect rc{std::floor(sx(x)), std::floor(sy(y)), std::max(1.0f, std::floor(sw(w))), std::max(1.0f, std::floor(sw(h)))};
        SDL_RenderFillRect(ren, &rc);
    }

    void box(float x, float y, float w, float h, uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) const {
        const float t = std::max(1.0f, std::floor(s));
        const float px = std::floor(sx(x)), py = std::floor(sy(y));
        const float pw = std::max(2.0f, std::floor(sw(w))), ph = std::max(2.0f, std::floor(sw(h)));
        SDL_SetRenderDrawColor(ren, r, g, b, a);
        SDL_FRect rs[4] = {
            {px, py, pw, t},
            {px, py + ph - t, pw, t},
            {px, py, t, ph},
            {px + pw - t, py, t, ph},
        };
        for (int i = 0; i < 4; i++) SDL_RenderFillRect(ren, &rs[i]);
    }

    void soft_glow(float cx, float cy, float rad, uint8_t r, uint8_t g, uint8_t b, float alpha) const {
        if (!glow || alpha <= 0.01f || rad <= 0.0f) return;
        SDL_SetTextureColorMod(glow, r, g, b);
        SDL_SetTextureAlphaMod(glow, (uint8_t)std::min(255.0f, alpha * 255.0f));
        SDL_FRect d{sx(cx - rad), sy(cy - rad), sw(rad * 2.0f), sw(rad * 2.0f)};
        SDL_RenderTexture(ren, glow, nullptr, &d);
    }

    void emit_bitmap_pass(float start_x, float start_y, float pix, float adv, const char* str,
                          uint8_t r, uint8_t g, uint8_t b, uint8_t a, bool bold) {
        const float ipix = std::round(pix);
        const bool exact_int = (pix >= 0.95f && std::fabs(pix - ipix) < 0.08f);
        if (exact_int || !font) {
            const float step = exact_int ? ipix : pix;
            const float cadv = exact_int ? (8.0f * ipix) : adv;
            glyphs.clear();
            float gx = std::round(start_x);
            const float gy = std::round(start_y);
            for (const char* p = str; *p; p++, gx += cadv) {
                const unsigned char* gl = rg_font8x8 + (size_t)(unsigned char)*p * 8;
                for (int row = 0; row < 8; row++) {
                    const unsigned char bits = gl[row];
                    if (!bits) continue;
                    const float ry0 = exact_int ? (gy + (float)row * ipix) : std::floor(gy + (float)row * step);
                    const float ry1 = exact_int ? (ry0 + ipix) : std::floor(gy + (float)(row + 1) * step);
                    const float rh = std::max(1.0f, ry1 - ry0);
                    int col = 0;
                    while (col < 8) {
                        while (col < 8 && !(bits & (1u << col))) col++;
                        if (col >= 8) break;
                        const int c0 = col;
                        while (col < 8 && (bits & (1u << col))) col++;
                        const float rx0 = exact_int ? (gx + (float)c0 * ipix) : std::floor(gx + (float)c0 * step);
                        const float rx1 = exact_int ? (gx + (float)col * ipix) : std::floor(gx + (float)col * step);
                        glyphs.push_back({rx0, ry0, std::max(1.0f, rx1 - rx0), rh});
                    }
                }
            }
            if (!glyphs.empty()) {
                SDL_SetRenderDrawColor(ren, r, g, b, a);
#ifdef RG_SDL2
                SDL_RenderFillRectsF(ren, glyphs.data(), (int)glyphs.size());
#else
                SDL_RenderFillRects(ren, glyphs.data(), (int)glyphs.size());
#endif
            }
            return;
        }
        // Anti-aliased texture atlas path for fractional / sub-1x scales (e.g. 720p handhelds).
        SDL_SetTextureColorMod(font, r, g, b);
        SDL_SetTextureAlphaMod(font, a);
        const float gw = 8.0f * pix;
        float gx = start_x;
        for (const char* p = str; *p; p++, gx += adv) {
            const int ch = (unsigned char)*p;
            if (ch < 32 || ch >= 128) continue;
            const int idx = ch - 32;
            SDL_FRect src{(float)((idx % 16) * 10 + 1), (float)((idx / 16) * 10 + 1), 8.0f, 8.0f};
            SDL_FRect dst{gx, start_y, gw, gw};
            SDL_RenderTexture(ren, font, &src, &dst);
        }
        (void)bold;
    }

    // Crisp 8x8 arcade bitmap text in 1920x1080 image coordinates (scale 1.0 => 8px, 2.0 => 16px).
    void text(float x, float y, float scale, const char* str, uint8_t r, uint8_t g, uint8_t b,
              uint8_t a = 255, bool shadow = true, bool bold = false) {
        if (!str || !*str) return;
        const float pix = scale * s;
        const float adv = 8.0f * pix;
        const float px = sx(x), py = sy(y);
        if (shadow) {
            const float sh = std::max(1.0f, std::round(s));
            emit_bitmap_pass(px + sh, py + sh, pix, adv, str, 0, 0, 0, (uint8_t)(a * 3 / 4), bold);
        }
        emit_bitmap_pass(px, py, pix, adv, str, r, g, b, a, bold);
    }

    void text_bold(float x, float y, float scale, const char* str, uint8_t r, uint8_t g, uint8_t b,
                   uint8_t a = 255, bool shadow = true) {
        text(x, y, scale, str, r, g, b, a, shadow, true);
    }

    void text_right(float rx, float y, float scale, const char* str, uint8_t r, uint8_t g, uint8_t b,
                    uint8_t a = 255, bool bold = false) {
        const float w = (float)std::strlen(str) * 8.0f * scale;
        text(rx - w, y, scale, str, r, g, b, a, true, bold);
    }

    void text_center(float cx, float y, float scale, const char* str, uint8_t r, uint8_t g, uint8_t b,
                     uint8_t a = 255, bool shadow = true, bool bold = false) {
        const float w = (float)std::strlen(str) * 8.0f * scale;
        text(cx - w * 0.5f, y, scale, str, r, g, b, a, shadow, bold);
    }

    // Miniature RVR-01 Gauntlet swept-wing fighter silhouette (24x20 px in image coords)
    void ship_icon(float cx, float cy, bool lit, uint8_t r, uint8_t g, uint8_t b) const {
        const uint8_t a = lit ? 245 : 75;
        const uint8_t wr = lit ? 215 : 52, wg = lit ? 235 : 68, wb = lit ? 250 : 88;
        // Main fuselage (pointing right like TF5 horizontal shmup!)
        fill(cx - 10, cy - 2, 21, 4, wr, wg, wb, a);
        fill(cx + 8,  cy - 1,  5, 2, r,  g,  b,  a);   // nose cone
        // Swept upper & lower wings
        fill(cx - 8,  cy - 6, 10, 4, r,  g,  b,  lit ? 215 : 55);
        fill(cx - 11, cy - 9,  6, 3, wr, wg, wb, lit ? 195 : 50);
        fill(cx - 8,  cy + 2, 10, 4, r,  g,  b,  lit ? 215 : 55);
        fill(cx - 11, cy + 6,  6, 3, wr, wg, wb, lit ? 195 : 50);
        // Cockpit canopy
        fill(cx + 1,  cy - 2,  5, 2, 255, 215, 70, lit ? 255 : 60);
        // Thruster jet
        if (lit) {
            fill(cx - 14, cy - 1, 4, 2, 80, 235, 255, 235);
            soft_glow(cx - 13, cy, 7.0f, r, g, b, 0.55f);
        }
    }
};

const char* stage_codename(uint32_t st) {
    static const char* const kNames[7] = {
        "NO BLUE",
        "WOOD",
        "HUMAN ROAD",
        "IRON BOW",
        "JUDGEMENT SWORD",
        "GUARDIAN KNIGHT",
        "FATHER",
    };
    if (st >= 1 && st <= 7) return kNames[st - 1];
    return "TACTICAL OPS";
}

void fmt_score9(uint32_t v, char* out, size_t n) {
    v %= 1000000000u;
    std::snprintf(out, n, "%03u,%03u,%03u", v / 1000000u, (v / 1000u) % 1000u, v % 1000u);
}

void fmt_rate(uint32_t v, char* out, size_t n) {
    if (v >= 1000000u) std::snprintf(out, n, "%u,%03u,%03u/S", v / 1000000u, (v / 1000u) % 1000u, v % 1000u);
    else if (v >= 1000u) std::snprintf(out, n, "%u,%03u/S", v / 1000u, v % 1000u);
    else std::snprintf(out, n, "%u/S", v);
}

bool has_panel(const BezelRect& r) { return r.x1 > r.x0 && r.y1 > r.y0; }

}  // namespace

void BezelRenderer::render_front(SDL_Renderer* ren, int out_w, int out_h, const GameTelemetry& tel,
                                 const BezelConfig& cfg, float t) {
    if (!is_active(out_w, out_h, cfg)) return;
    if (!cfg.hud && !cfg.anim) return;
    ensure_textures(ren);

    float s, ox, oy;
    art_rect(out_w, out_h, s, ox, oy);

    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    DrawCtx ctx{ren, glow_tex_, font_tex_, s, ox, oy, {}};
    ctx.glyphs.reserve(256);

    const bool live = cfg.hud && tel.valid;
    const float anim_t = cfg.anim ? t : 0.0f;

    // --------------------------------------------------------- L1: MISSION / STAGE
    if (has_panel(lay_.panel_stage)) {
        const BezelRect& p = lay_.panel_stage;
        const float x0 = p.x0 + 4, y0 = p.y0 + 4, w = (p.x1 - p.x0) - 8;
        const uint32_t stg = live ? std::clamp(tel.stage, 1u, 7u) : 1u;
        char buf[32];
        std::snprintf(buf, sizeof buf, "STAGE %02u", stg);
        ctx.text(x0, y0 + 1, 2.0f, buf, 238, 248, 255);

        // Live/Standby badge on top right
        if (live) {
            ctx.fill(p.x1 - 46, y0 + 2, 42, 16, 16, 62, 46, 225);
            ctx.box(p.x1 - 46, y0 + 2, 42, 16, 60, 235, 150, 225);
            ctx.text_center(p.x1 - 25, y0 + 6, 1.0f, "LIVE", 115, 255, 188, 255, false, true);
        } else {
            ctx.fill(p.x1 - 46, y0 + 2, 42, 16, 32, 40, 54, 185);
            ctx.box(p.x1 - 46, y0 + 2, 42, 16, 86, 110, 140, 185);
            ctx.text_center(p.x1 - 25, y0 + 6, 1.0f, "IDLE", 150, 174, 204, 255, false, true);
        }

        // Stage codename
        ctx.text_bold(x0, y0 + 26, 1.0f, stage_codename(stg), 72, 226, 255);

        // Mission timer (MM:SS)
        const uint32_t secs = live ? (tel.stage_frames / 60u) : (uint32_t)anim_t;
        std::snprintf(buf, sizeof buf, "TIME %02u:%02u", (secs / 60u) % 100u, secs % 60u);
        ctx.text_bold(x0, y0 + 44, 1.0f, buf, 196, 218, 238);
        if (live && tel.boss_phase) {
            ctx.fill(p.x1 - 46, y0 + 41, 42, 14, 130, 22, 22, 235);
            ctx.box(p.x1 - 46, y0 + 41, 42, 14, 255, 86, 72, 235);
            ctx.text_center(p.x1 - 25, y0 + 44, 1.0f, "BOSS", 255, 235, 220, 255, false, true);
        } else {
            std::snprintf(buf, sizeof buf, "PH-%u", live ? tel.stage_phase : 0u);
            ctx.text_right(p.x1 - 4, y0 + 44, 1.0f, buf, 128, 160, 192, 255, true);
        }

        // Stage timeline progress bar
        const float bar_y = y0 + 64;
        ctx.fill(x0, bar_y, w, 10, 14, 22, 34, 230);
        ctx.box(x0, bar_y, w, 10, 42, 64, 92, 220);
        const float prog = live ? std::min(1.0f, (float)tel.stage_frames / 7200.0f)
                                : (0.35f + 0.25f * std::sin(anim_t * 0.4f));
        const float fw = std::max(2.0f, (w - 4) * prog);
        if (live && tel.boss_phase)
            ctx.fill(x0 + 2, bar_y + 2, fw, 6, 255, 72, 64, 245);
        else
            ctx.fill(x0 + 2, bar_y + 2, fw, 6, 56, 214, 255, 240);
    }

    // --------------------------------------------------------- L2: ARMAMENT (5 WEAPONS)
    if (has_panel(lay_.panel_weapons)) {
        const BezelRect& p = lay_.panel_weapons;
        static const char* const kCode[5] = {"TWN", "BCK", "WAV", "FRG", "HNT"};
        static const char* const kName[5] = {"TWIN SHOT", "BACK SHOT", "WAVE", "FREE RANGE", "HUNTER"};
        static const uint8_t kCol[5][3] = {
            { 52, 226, 255},   // Twin Shot  - Cyan
            { 82, 152, 255},   // Back Shot  - Cobalt
            { 58, 236, 138},   // Wave       - Emerald
            {255, 200,  62},   // Free Range - Gold
            {242,  96, 255},   // Hunter     - Magenta
        };
        const int active_w = live ? std::clamp(tel.weapon, 0, 4) : 0;
        const uint8_t mask = live ? tel.weapon_mask : 0x1Fu;
        const float x0 = p.x0 + 4, w = (p.x1 - p.x0) - 8;
        const float slot_h = ((p.y1 - p.y0) - 8) / 5.0f;

        for (int i = 0; i < 5; i++) {
            const float ry = p.y0 + 4 + (float)i * slot_h;
            const float rh = slot_h - 6;
            const bool owned = (mask & (1u << i)) != 0;
            const bool sel = (i == active_w);
            const uint8_t cr = kCol[i][0], cg = kCol[i][1], cb = kCol[i][2];

            if (sel) {
                const float pulse = cfg.anim ? (0.85f + 0.15f * std::sin(anim_t * 5.0f)) : 1.0f;
                const float fl = live ? tel.weapon_flare : 0.0f;
                ctx.fill(x0, ry, w, rh, (uint8_t)(cr / 6 + fl * 40), (uint8_t)(cg / 6 + fl * 40), (uint8_t)(cb / 6 + fl * 40), 235);
                ctx.box(x0, ry, w, rh, cr, cg, cb, (uint8_t)(220 * pulse));
                ctx.fill(x0, ry, 5, rh, cr, cg, cb, 255);
                ctx.soft_glow(x0 + 18, ry + rh * 0.5f, 24.0f, cr, cg, cb, 0.35f * pulse + fl * 0.35f);

                // Code pill + crisp weapon name + ACTIVE/OVER badge
                ctx.fill(x0 + 10, ry + 7, 34, 16, cr, cg, cb, 240);
                ctx.text_center(x0 + 27, ry + 11, 1.0f, kCode[i], 8, 12, 18, 255, false, true);
                ctx.text_bold(x0 + 50, ry + 11, 1.0f, kName[i], 246, 252, 255);

                // Bottom micro-bar inside active weapon card
                const bool ovw = live && tel.overweapon_active;
                if (ovw) {
                    ctx.text_bold(x0 + 10, ry + rh - 15, 1.0f, "> OVER WEAPON", 255, 210, 72);
                } else {
                    ctx.text_bold(x0 + 10, ry + rh - 15, 1.0f, "> EQUIPPED", cr, cg, cb);
                }
                for (int b = 0; b < 6; b++) {
                    const float bx = p.x1 - 12 - (float)(6 - b) * 9;
                    const bool lit = (b < (ovw ? 6 : 4));
                    ctx.fill(bx, ry + rh - 15, 6, 8, lit ? (ovw ? 255 : cr) : 28, lit ? (ovw ? 190 : cg) : 40, lit ? (ovw ? 55 : cb) : 56, 235);
                }
            } else if (owned) {
                ctx.fill(x0, ry, w, rh, 13, 19, 29, 215);
                ctx.box(x0, ry, w, rh, 36, 52, 74, 210);
                ctx.fill(x0, ry, 4, rh, cr, cg, cb, 145);
                ctx.fill(x0 + 10, ry + 7, 34, 15, 22, 32, 46, 230);
                ctx.text_center(x0 + 27, ry + 11, 1.0f, kCode[i], cr, cg, cb, 220, false, true);
                ctx.text_bold(x0 + 50, ry + 11, 1.0f, kName[i], 156, 180, 204, 225);
                ctx.text(x0 + 10, ry + rh - 15, 1.0f, "STANDBY", 82, 112, 142, 210);
            } else {
                ctx.fill(x0, ry, w, rh, 10, 14, 21, 180);
                ctx.box(x0, ry, w, rh, 24, 34, 48, 175);
                ctx.fill(x0, ry, 3, rh, 36, 48, 66, 150);
                ctx.text_center(x0 + 27, ry + 11, 1.0f, kCode[i], 64, 82, 104, 185, false, false);
                ctx.text(x0 + 50, ry + 11, 1.0f, kName[i], 68, 86, 106, 175);
                ctx.text(x0 + 10, ry + rh - 15, 1.0f, "UNACQUIRED", 52, 66, 84, 165);
            }
        }
    }

    // --------------------------------------------------------- L3: THRUST / SPEED
    if (has_panel(lay_.panel_speed)) {
        const BezelRect& p = lay_.panel_speed;
        const float x0 = p.x0 + 4, y0 = p.y0 + 4, w = (p.x1 - p.x0) - 8;
        const int spd = live ? std::clamp(tel.speed, 0, 3) : 2;
        static const int kPct[4] = {25, 50, 75, 100};
        char buf[24];
        std::snprintf(buf, sizeof buf, "%d%%", kPct[spd]);
        ctx.text(x0, y0 + 5, 1.0f, "ENGINE OUTPUT", 142, 176, 208);
        ctx.text_right(p.x1 - 4, y0, 2.0f, buf, 76, 232, 255);

        const float gap = 6.0f;
        const float seg_w = (w - gap * 3.0f) / 4.0f;
        const float seg_y = y0 + 26;
        const float seg_h = (p.y1 - p.y0) - 34;
        static const char* const kLbl[4] = {"25", "50", "75", "MAX"};
        for (int i = 0; i < 4; i++) {
            const float bx = x0 + (float)i * (seg_w + gap);
            const bool lit = i <= spd;
            const bool top = (i == 3 && lit);
            if (lit) {
                ctx.fill(bx, seg_y, seg_w, seg_h, top ? 255 : 44, top ? 205 : 210, top ? 70 : 255, 235);
                ctx.fill(bx + 2, seg_y + 2, seg_w - 4, 4, 230, 252, 255, 200);
                ctx.box(bx, seg_y, seg_w, seg_h, 210, 248, 255, 230);
                ctx.text_center(bx + seg_w * 0.5f, seg_y + seg_h * 0.5f - 3.0f, 1.0f, kLbl[i], 8, 14, 22, 255, false, true);
            } else {
                ctx.fill(bx, seg_y, seg_w, seg_h, 15, 23, 35, 220);
                ctx.box(bx, seg_y, seg_w, seg_h, 34, 52, 74, 200);
                ctx.text_center(bx + seg_w * 0.5f, seg_y + seg_h * 0.5f - 3.0f, 1.0f, kLbl[i], 76, 100, 128, 210, false, true);
            }
        }
    }

    // --------------------------------------------------------- L4: CRAW SATELLITES
    if (has_panel(lay_.panel_craw)) {
        const BezelRect& p = lay_.panel_craw;
        const float x0 = p.x0 + 4, y0 = p.y0 + 4, w = (p.x1 - p.x0) - 8;
        const int craw = live ? std::clamp(tel.craw, 0, 3) : 2;
        char buf[24];
        std::snprintf(buf, sizeof buf, "%d/3", craw);
        ctx.text(x0, y0 + 5, 1.0f, "SATELLITE PODS", 142, 176, 208);
        ctx.text_right(p.x1 - 4, y0, 2.0f, buf, 72, 238, 190);

        const float gap = 6.0f;
        const float cw = (w - gap * 2.0f) / 3.0f;
        const float cy = y0 + 24;
        const float ch = (p.y1 - p.y0) - 32;
        const bool ovw = live && tel.overweapon_active;
        for (int i = 0; i < 3; i++) {
            const float bx = x0 + (float)i * (cw + gap);
            const bool on = i < craw;
            const uint8_t cr = ovw ? 255 : 58, cg = ovw ? 196 : 236, cb = ovw ? 62 : 188;
            ctx.fill(bx, cy, cw, ch, on ? (ovw ? 34 : 14) : 11, on ? (ovw ? 26 : 34) : 16, on ? (ovw ? 12 : 34) : 25, 230);
            ctx.box(bx, cy, cw, ch, on ? cr : 34, on ? cg : 48, on ? cb : 68, 225);

            // Pod core graphic (concentric square M2 icon)
            const float mx = bx + cw * 0.5f, my = cy + ch * 0.40f;
            if (on) {
                const float pulse = cfg.anim ? (0.75f + 0.25f * std::sin(anim_t * 4.0f + (float)i * 1.4f)) : 1.0f;
                ctx.soft_glow(mx, my, 18.0f, cr, cg, cb, 0.55f * pulse);
                ctx.fill(mx - 9, my - 9, 18, 18, cr, cg, cb, 220);
                ctx.fill(mx - 5, my - 5, 10, 10, 230, 255, 250, 245);
            } else {
                ctx.box(mx - 8, my - 8, 16, 16, 46, 62, 82, 180);
                ctx.fill(mx - 3, my - 3, 6, 6, 26, 36, 50, 180);
            }
            std::snprintf(buf, sizeof buf, "U-0%d", i + 1);
            ctx.text_center(bx + cw * 0.5f, cy + ch - 15, 1.0f, buf, on ? 225 : 74, on ? 248 : 94, on ? 245 : 116, 255, true, on);
        }
    }

    // --------------------------------------------------------- L5: SHIP STOCK / SHIELD
    if (has_panel(lay_.panel_stock)) {
        const BezelRect& p = lay_.panel_stock;
        const float x0 = p.x0 + 4, y0 = p.y0 + 4, w = (p.x1 - p.x0) - 8;
        const int lives = live ? std::clamp(tel.lives, 0, 9) : 3;
        const bool crit = live && (lives <= 1 || tel.hit_flare > 0.2f);
        const bool warn = live && (lives == 2);
        const uint8_t cr = crit ? 255 : (warn ? 255 : 56);
        const uint8_t cg = crit ? 72  : (warn ? 198 : 220);
        const uint8_t cb = crit ? 62  : (warn ? 58  : 255);

        char buf[32];
        ctx.text(x0, y0 + 5, 1.0f, "RVR-01 RESERVE", 142, 176, 208);
        std::snprintf(buf, sizeof buf, "x%d", lives);
        ctx.text_right(p.x1 - 4, y0, 2.0f, buf, cr, cg, cb);

        // Row of 5 vector RVR-01 fighter silhouettes
        const float row_y = y0 + 26;
        ctx.fill(x0, row_y, w, 46, 11, 16, 24, 225);
        ctx.box(x0, row_y, w, 46, 34, 50, 72, 210);
        const int slots = 5;
        const float step = w / (float)slots;
        for (int i = 0; i < slots; i++) {
            const float cx = x0 + step * ((float)i + 0.5f);
            ctx.ship_icon(cx, row_y + 23, i < lives, cr, cg, cb);
        }

        // Shield integrity status bar
        const float sy = row_y + 56;
        const char* status = crit ? "CRITICAL!" : (warn ? "CAUTION" : "NOMINAL");
        ctx.text(x0, sy, 1.0f, "INTEGRITY", 136, 166, 196);
        const bool flash = crit && cfg.anim && (std::fmod(anim_t, 0.4f) < 0.2f);
        ctx.text_right(p.x1 - 4, sy, 1.0f, status, flash ? 255 : cr, flash ? 235 : cg, flash ? 225 : cb, 255, true);

        const int segs = 10;
        const float gap = 3.0f;
        const float sw = (w - gap * (segs - 1)) / (float)segs;
        const int lit_n = std::clamp(lives * 2, 1, segs);
        for (int i = 0; i < segs; i++) {
            const bool lit = (lives > 0) && (i < lit_n);
            ctx.fill(x0 + (float)i * (sw + gap), sy + 18, sw, 14,
                     lit ? cr : 18, lit ? cg : 26, lit ? cb : 38, lit ? 240 : 190);
        }

        // Extra lives overflow note if > 5
        if (lives > 5) {
            std::snprintf(buf, sizeof buf, "+%d EXTRA STOCK", lives - 5);
            ctx.text_bold(x0, sy + 40, 1.0f, buf, 110, 240, 255);
        } else {
            ctx.text(x0, sy + 40, 1.0f, "DEFENSE: RVR-01A", 86, 118, 148);
        }
    }

    // --------------------------------------------------------- R1: SCORE & SPARKLINE
    if (has_panel(lay_.panel_score)) {
        const BezelRect& p = lay_.panel_score;
        const float x0 = p.x0 + 4, y0 = p.y0 + 4, w = (p.x1 - p.x0) - 8;
        const uint32_t sc = live ? tel.score : 165600u;
        const uint32_t hi = live ? std::max(tel.hi_score, sc) : 6000000u;
        char buf[32];

        ctx.text(x0, y0, 1.0f, "CURRENT SCORE", 156, 180, 206);
        fmt_score9(sc, buf, sizeof buf);
        ctx.text_right(p.x1 - 4, y0 + 16, 2.0f, buf, 255, 246, 214);

        ctx.text(x0, y0 + 44, 1.0f, "HI-SCORE", 136, 158, 182);
        fmt_score9(hi, buf, sizeof buf);
        ctx.text_right(p.x1 - 4, y0 + 44, 1.0f, buf, 255, 200, 74, 255, true);

        // Live Score/Sec Rate
        const uint32_t rate = live ? tel.score_delta_sec : 12400u;
        ctx.text(x0, y0 + 62, 1.0f, "SCORE RATE", 128, 162, 192);
        fmt_rate(rate, buf, sizeof buf);
        ctx.text_right(p.x1 - 4, y0 + 62, 1.0f, buf, 86, 240, 170, 255, true);

        // 32-bar M2 Score Pace Sparkline Graph
        const float gx = x0, gy = y0 + 80, gw = w, gh = (p.y1 - y0) - 86;
        ctx.fill(gx, gy, gw, gh, 7, 11, 18, 240);
        ctx.box(gx, gy, gw, gh, 36, 54, 78, 220);
        ctx.fill(gx + 2, gy + gh * 0.5f, gw - 4, 1, 24, 38, 56, 200);
        const int n = GameTelemetry::kHistLen;
        const float bw = (gw - 8.0f) / (float)n;
        for (int i = 0; i < n; i++) {
            float v = live ? tel.score_hist[i]
                           : std::max(0.08f, 0.45f + 0.35f * std::sin(anim_t * 1.8f + (float)i * 0.35f) * std::cos((float)i * 0.17f));
            v = std::clamp(v, 0.0f, 1.0f);
            const float bh = std::max(2.0f, (gh - 6.0f) * v);
            const bool hot = v >= 0.72f, mid = v >= 0.38f;
            ctx.fill(gx + 4.0f + (float)i * bw, gy + gh - 3.0f - bh, std::max(1.5f, bw - 1.5f), bh,
                     hot ? 255 : (mid ? 255 : 54), hot ? 110 : (mid ? 204 : 226), hot ? 58 : (mid ? 64 : 158), 235);
        }
    }

    // --------------------------------------------------------- R2: OVER WEAPON
    if (has_panel(lay_.panel_overweapon)) {
        const BezelRect& p = lay_.panel_overweapon;
        const float x0 = p.x0 + 4, y0 = p.y0 + 4, w = (p.x1 - p.x0) - 8;
        const float eng = live ? std::clamp(tel.overweapon_energy, 0.0f, 1.0f)
                               : (0.65f + 0.25f * std::sin(anim_t * 1.5f));
        const bool active = live ? tel.overweapon_active : (eng >= 0.75f);
        const int pct = (int)std::round(eng * 100.0f);

        char buf[24];
        if (active) {
            const bool blink = cfg.anim && (std::fmod(anim_t, 0.35f) < 0.18f);
            ctx.fill(x0, y0, 108, 18, blink ? 255 : 204, blink ? 182 : 118, 36, 240);
            ctx.text_center(x0 + 54, y0 + 5, 1.0f, "OVER DRIVE!", 10, 12, 18, 255, false, true);
        } else {
            ctx.fill(x0, y0, 88, 18, 20, 32, 48, 225);
            ctx.box(x0, y0, 88, 18, 66, 104, 140, 210);
            ctx.text_center(x0 + 44, y0 + 5, 1.0f, eng > 0.35f ? "CHARGING" : "STANDBY", 142, 204, 242, 255, false, true);
        }
        std::snprintf(buf, sizeof buf, "%d%%", pct);
        ctx.text_right(p.x1 - 4, y0, 2.0f, buf, active ? 255 : 90, active ? 205 : 228, active ? 72 : 255);

        // 16-segment horizontal color-graded reactor bar
        const float by = y0 + 30, bh = 32;
        ctx.fill(x0, by, w, bh, 8, 12, 19, 240);
        ctx.box(x0, by, w, bh, active ? 255 : 44, active ? 165 : 68, active ? 52 : 96, 230);
        const int segs = 16;
        const float gap = 2.5f;
        const float sw = (w - 8.0f - gap * (segs - 1)) / (float)segs;
        const int lit_n = (int)std::round(eng * (float)segs);
        for (int i = 0; i < segs; i++) {
            const float sx = x0 + 4.0f + (float)i * (sw + gap);
            const bool lit = i < lit_n;
            const bool hi = i >= 12, mid = i >= 7;
            uint8_t r = hi ? 255 : (mid ? 255 : 54);
            uint8_t g = hi ? 84  : (mid ? 190 : 230);
            uint8_t b = hi ? 46  : (mid ? 52  : 175);
            if (!lit) { r = 20; g = 28; b = 40; }
            ctx.fill(sx, by + 4, sw, bh - 8, r, g, b, lit ? 245 : 185);
        }

        // Weapon power level readout
        const int lv = live ? tel.weapon_level : 1;
        ctx.text(x0, by + 44, 1.0f, "POWER CLASS", 136, 166, 196);
        if (lv >= 2) ctx.text_right(p.x1 - 4, by + 44, 1.0f, "MAX OVER", 255, 200, 64, 255, true);
        else if (lv == 1) ctx.text_right(p.x1 - 4, by + 44, 1.0f, "OVER LV.1", 255, 180, 66, 255, true);
        else ctx.text_right(p.x1 - 4, by + 44, 1.0f, "STANDARD", 122, 210, 245, 255, true);

        // Subtle secondary charge rail
        ctx.fill(x0, by + 66, w, 12, 12, 18, 28, 220);
        ctx.box(x0, by + 66, w, 12, 34, 52, 74, 200);
        const float pulse_w = (w - 4) * (active ? 1.0f : eng);
        ctx.fill(x0 + 2, by + 68, std::max(2.0f, pulse_w), 8, active ? 255 : 56, active ? 156 : 196, active ? 48 : 240, 220);
    }

    // --------------------------------------------------------- R3: THREAT / BOSS MONITOR
    if (has_panel(lay_.panel_threat)) {
        const BezelRect& p = lay_.panel_threat;
        const float x0 = p.x0 + 4, y0 = p.y0 + 4, w = (p.x1 - p.x0) - 8;
        const bool alert = live && tel.boss_warning;
        const bool boss = live && tel.boss_phase;

        if (alert) {
            const bool strobe = !cfg.anim || (std::fmod(anim_t, 0.42f) < 0.24f);
            // Authentic M2 hazard-striped WARNING box
            ctx.fill(x0, y0, w, 44, strobe ? 145 : 48, strobe ? 22 : 12, strobe ? 20 : 14, 242);
            ctx.box(x0, y0, w, 44, 255, strobe ? 92 : 48, 48, 250);
            const int nst = 14;
            const float stw = w / (float)nst;
            for (int i = 0; i < nst; i++) {
                const bool yellow = ((i + (cfg.anim ? (int)(anim_t * 10.0f) : 0)) & 1) == 0;
                ctx.fill(x0 + (float)i * stw, y0 + 1, stw, 5, yellow ? 255 : 22, yellow ? 196 : 16, yellow ? 36 : 18, 240);
                ctx.fill(x0 + (float)i * stw, y0 + 38, stw, 5, yellow ? 255 : 22, yellow ? 196 : 16, yellow ? 36 : 18, 240);
            }
            const char* msg = boss ? "BOSS ALERT" : "CRITICAL!";
            ctx.text_center(x0 + w * 0.5f, y0 + 14, 2.0f, msg, 255, strobe ? 245 : 180, strobe ? 210 : 120);
            ctx.soft_glow(x0 + w * 0.5f, y0 + 22, 56.0f, 255, 56, 42, strobe ? 0.34f : 0.10f);
        } else {
            ctx.fill(x0, y0, w, 44, 12, 18, 28, 230);
            ctx.box(x0, y0, w, 44, 36, 56, 80, 215);
            ctx.text(x0 + 10, y0 + 9, 1.0f, "SECTOR STATUS", 118, 152, 186);
            ctx.text_bold(x0 + 10, y0 + 25, 1.0f, live ? "HOSTILES ACTIVE" : "SCANNING...", live ? 76 : 124, live ? 236 : 166, live ? 188 : 200);
        }

        // Combat intensity meter
        const float my = y0 + 56;
        const float threat = alert ? 1.0f : (live ? std::clamp(tel.overweapon_energy, 0.15f, 0.95f) : 0.25f);
        ctx.text(x0, my, 1.0f, "THREAT INDEX", 140, 168, 196);
        ctx.text_right(p.x1 - 4, my, 1.0f, alert ? "EXTREME" : (threat > 0.6f ? "HIGH" : "NORMAL"),
                       alert ? 255 : (threat > 0.6f ? 255 : 78),
                       alert ? 74  : (threat > 0.6f ? 186 : 220),
                       alert ? 66  : (threat > 0.6f ? 58  : 245), 255, true);
        const int segs = 12;
        const float gap = 3.0f;
        const float sw = (w - gap * (segs - 1)) / (float)segs;
        const int lit_n = (int)std::round(threat * (float)segs);
        for (int i = 0; i < segs; i++) {
            const bool lit = i < lit_n;
            const bool red = i >= 8, amb = i >= 4;
            ctx.fill(x0 + (float)i * (sw + gap), my + 16, sw, 18,
                     lit ? (red ? 255 : (amb ? 255 : 58)) : 18,
                     lit ? (red ? 68  : (amb ? 184 : 216)) : 26,
                     lit ? (red ? 58  : (amb ? 48  : 245)) : 38, lit ? 240 : 185);
        }
        ctx.text_bold(x0, my + 44, 1.0f, boss ? "ENGAGE CORE TARGET" : "RADAR LOCK: NOMINAL",
                      boss ? 255 : 92, boss ? 132 : 128, boss ? 110 : 160);
    }

    // --------------------------------------------------------- R4: M2 INPUT MONITOR
    if (has_panel(lay_.panel_input)) {
        const BezelRect& p = lay_.panel_input;
        const float x0 = p.x0 + 4, y0 = p.y0 + 4, w = (p.x1 - p.x0) - 8;
        // Saturn active-low pad word: R=8000 L=4000 D=2000 U=1000 St=0800 A=0400 C=0200 B=0100 R=0080 X=0040 Y=0020 Z=0010 L=0008
        const uint16_t pressed = (uint16_t)~tel.pad_bits;
        const bool b_up    = (pressed & 0x1000u) != 0;
        const bool b_down  = (pressed & 0x2000u) != 0;
        const bool b_left  = (pressed & 0x4000u) != 0;
        const bool b_right = (pressed & 0x8000u) != 0;
        const bool b_start = (pressed & 0x0800u) != 0;
        const bool b_a     = (pressed & 0x0400u) != 0;
        const bool b_b     = (pressed & 0x0100u) != 0;
        const bool b_c     = (pressed & 0x0200u) != 0;
        const bool b_x     = (pressed & 0x0040u) != 0;
        const bool b_y     = (pressed & 0x0020u) != 0;
        const bool b_z     = (pressed & 0x0010u) != 0;
        const bool b_l     = (pressed & 0x0008u) != 0;
        const bool b_r     = (pressed & 0x0080u) != 0;

        auto draw_btn = [&](float bx, float by, float bw, float bh, const char* lbl, bool on,
                            uint8_t cr, uint8_t cg, uint8_t cb) {
            ctx.fill(bx, by, bw, bh, on ? cr : 18, on ? cg : 26, on ? cb : 38, on ? 250 : 225);
            ctx.box(bx, by, bw, bh, on ? 255 : 54, on ? 255 : 76, on ? 255 : 104, 235);
            if (on) ctx.soft_glow(bx + bw * 0.5f, by + bh * 0.5f, std::max(bw, bh) * 0.9f, cr, cg, cb, 0.55f);
            ctx.text_center(bx + bw * 0.5f, by + (bh - 8.0f) * 0.5f, 1.0f, lbl,
                            on ? 8 : 170, on ? 12 : 194, on ? 18 : 218, 255, !on, true);
        };

        // Top L / R shoulder triggers + START
        draw_btn(x0,            y0 + 2, 74, 20, "L",  b_l,     70, 210, 255);
        draw_btn(p.x1 - 4 - 74, y0 + 2, 74, 20, "R",  b_r,     70, 210, 255);
        draw_btn(x0 + 81,       y0 + 4, 38, 16, "ST", b_start, 255, 210, 72);

        // Left: 8-way M2 Arcade Stick / D-Pad gate
        const float scx = x0 + 46, scy = y0 + 104;
        ctx.fill(scx - 42, scy - 42, 84, 84, 10, 15, 23, 235);
        ctx.box(scx - 42, scy - 42, 84, 84, 42, 62, 88, 220);
        // Crosshair axes inside gate
        ctx.fill(scx - 36, scy - 1, 72, 2, 26, 40, 58, 200);
        ctx.fill(scx - 1, scy - 36, 2, 72, 26, 40, 58, 200);
        // 4 cardinal directional arrows/pads
        ctx.fill(scx - 7, scy - 36, 14, 10, b_up    ? 72 : 24, b_up    ? 236 : 36, b_up    ? 255 : 54, 240);
        ctx.fill(scx - 7, scy + 26, 14, 10, b_down  ? 72 : 24, b_down  ? 236 : 36, b_down  ? 255 : 54, 240);
        ctx.fill(scx - 36, scy - 7, 10, 14, b_left  ? 72 : 24, b_left  ? 236 : 36, b_left  ? 255 : 54, 240);
        ctx.fill(scx + 26, scy - 7, 10, 14, b_right ? 72 : 24, b_right ? 236 : 36, b_right ? 255 : 54, 240);

        // Moving arcade ball-top stick!
        float dx = (float)(b_right ? 1 : 0) - (float)(b_left ? 1 : 0);
        float dy = (float)(b_down ? 1 : 0) - (float)(b_up ? 1 : 0);
        const bool moved = (dx != 0.0f || dy != 0.0f);
        if (dx != 0.0f && dy != 0.0f) { dx *= 0.7071f; dy *= 0.7071f; }
        const float kx = scx + dx * 20.0f, ky = scy + dy * 20.0f;
        if (moved) {
            ctx.fill(std::min(scx, kx) - 2, std::min(scy, ky) - 2,
                     std::fabs(kx - scx) + 4, std::fabs(ky - scy) + 4, 140, 170, 200, 190);
        }
        ctx.fill(kx - 11, ky - 11, 22, 22, moved ? 255 : 54, moved ? 78 : 168, moved ? 72 : 235, 250);
        ctx.box(kx - 11, ky - 11, 22, 22, 235, 248, 255, 235);
        ctx.fill(kx - 5, ky - 6, 6, 5, 255, 245, 245, 200);
        if (moved) ctx.soft_glow(kx, ky, 22.0f, 255, 82, 74, 0.65f);

        // Right: Classic Sega Saturn 6-button layout (X Y Z top, A B C bottom)
        const float bx0 = x0 + 98;
        const float bsz_top = 27.0f, bsz_bot = 29.0f, bgap = 5.0f;
        draw_btn(bx0 + 0 * (bsz_top + bgap), y0 + 62, bsz_top, 24, "X", b_x,  76, 220, 255);
        draw_btn(bx0 + 1 * (bsz_top + bgap), y0 + 58, bsz_top, 24, "Y", b_y, 255, 206,  64);
        draw_btn(bx0 + 2 * (bsz_top + bgap), y0 + 54, bsz_top, 24, "Z", b_z, 242, 102, 255);

        draw_btn(bx0 + 0 * (bsz_bot + bgap), y0 + 104, bsz_bot, 28, "A", b_a,  62, 236, 148);
        draw_btn(bx0 + 1 * (bsz_bot + bgap), y0 + 100, bsz_bot, 28, "B", b_b, 255, 196,  62);
        draw_btn(bx0 + 2 * (bsz_bot + bgap), y0 + 96,  bsz_bot, 28, "C", b_c,  64, 218, 255);

        // Legend strip along bottom of Input Monitor
        ctx.fill(x0, y0 + 162, w, 34, 11, 16, 24, 225);
        ctx.box(x0, y0 + 162, w, 34, 32, 48, 68, 210);
        ctx.text(x0 + 8, y0 + 168, 1.0f, "A:OVW  B:SHOT  C:SPD", 138, 174, 208);
        ctx.text(x0 + 8, y0 + 182, 1.0f, "L/R:WEAPON  X/Z:SWAP", 102, 140, 174);
    }

    // --------------------------------------------------------- R5: SYSTEM STATUS
    if (has_panel(lay_.panel_system)) {
        const BezelRect& p = lay_.panel_system;
        const float x0 = p.x0 + 4, y0 = p.y0 + 4, w = (p.x1 - p.x0) - 8;
        char buf[32];

        ctx.text(x0, y0 + 4, 1.0f, "RAM FEED", 122, 152, 182);
        ctx.text_right(p.x1 - 4, y0 + 4, 1.0f, live ? "LOCKED" : "STANDBY", live ? 76 : 230, live ? 240 : 185, live ? 168 : 72, 255, true);

        ctx.text(x0, y0 + 24, 1.0f, "VIDEO", 122, 152, 182);
        ctx.text_right(p.x1 - 4, y0 + 24, 1.0f, "4:3 60HZ", 196, 222, 246, 255, true);

        ctx.text(x0, y0 + 44, 1.0f, "AUDIO", 122, 152, 182);
        ctx.text_right(p.x1 - 4, y0 + 44, 1.0f, "44.1K PI", 196, 222, 246, 255, true);

        ctx.text(x0, y0 + 64, 1.0f, "FRAME", 122, 152, 182);
        std::snprintf(buf, sizeof buf, "%07u", live ? (tel.stage_frames % 10000000u) : ((uint32_t)(anim_t * 60.0f) % 10000000u));
        ctx.text_right(p.x1 - 4, y0 + 64, 1.0f, buf, 96, 214, 255, 255, true);

        // Live M2 system activity equalizer / heartbeat strip
        const float ey = y0 + 92, eh = (p.y1 - y0) - 100;
        ctx.fill(x0, ey, w, eh, 8, 12, 19, 235);
        ctx.box(x0, ey, w, eh, 34, 52, 74, 210);
        const int bars = 16;
        const float bw = (w - 8.0f) / (float)bars;
        for (int i = 0; i < bars; i++) {
            const float ph = anim_t * 3.8f + (float)i * 0.55f;
            const float amp = live ? (0.30f + 0.60f * std::fabs(std::sin(ph)) * (0.4f + 0.6f * tel.overweapon_energy))
                                   : (0.18f + 0.25f * std::fabs(std::sin(ph * 0.6f)));
            const float bh = std::max(2.0f, (eh - 6.0f) * amp);
            ctx.fill(x0 + 4.0f + (float)i * bw, ey + eh - 3.0f - bh, std::max(2.0f, bw - 2.0f), bh,
                     54, 196, 242, live ? 220 : 140);
        }
    }

    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
}

void draw_scanlines(SDL_Renderer* ren, const SDL_FRect& r, int lines, int strength) {
    if (strength <= 0 || lines <= 0) return;
    const float lh = r.h / (float)lines;
    if (lh < 2.0f) return;
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, strength == 1 ? 70 : 140);
    const float gap = std::max(1.0f, std::floor(lh * 0.4f));
    for (int i = 0; i < lines; i++) {
        SDL_FRect g{r.x, std::floor(r.y + (float)(i + 1) * lh - gap), r.w, gap};
        SDL_RenderFillRect(ren, &g);
    }
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
}
