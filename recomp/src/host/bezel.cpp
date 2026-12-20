#include "bezel.h"
#include "image.h"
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
        else if (k == "core.shield" && parse_floats(v, a, 3)) core_shield = {a[0], a[1], a[2]};
        else if (k == "weapon.0" && parse_floats(v, a, 3)) weapon[0] = {a[0], a[1], a[2]};
        else if (k == "weapon.1" && parse_floats(v, a, 3)) weapon[1] = {a[0], a[1], a[2]};
        else if (k == "weapon.2" && parse_floats(v, a, 3)) weapon[2] = {a[0], a[1], a[2]};
        else if (k == "weapon.3" && parse_floats(v, a, 3)) weapon[3] = {a[0], a[1], a[2]};
        else if (k == "weapon.4" && parse_floats(v, a, 3)) weapon[4] = {a[0], a[1], a[2]};
        else if (k == "craw.0" && parse_floats(v, a, 3)) craw[0] = {a[0], a[1], a[2]};
        else if (k == "craw.1" && parse_floats(v, a, 3)) craw[1] = {a[0], a[1], a[2]};
        else if (k == "craw.2" && parse_floats(v, a, 3)) craw[2] = {a[0], a[1], a[2]};
        else if (k == "core.overweapon" && parse_floats(v, a, 3)) core_overweapon = {a[0], a[1], a[2]};
        else if (k == "bar.telemetry" && parse_floats(v, a, 4)) bar_telemetry = {a[0], a[1], a[2], a[3]};
        else if (k == "beacon.boss" && parse_floats(v, a, 3)) beacon_boss = {a[0], a[1], a[2]};
        else if (k == "sparks.left" && parse_floats(v, a, 4)) sparks_left = {a[0], a[1], a[2], a[3]};
        else if (k == "sparks.right" && parse_floats(v, a, 4)) sparks_right = {a[0], a[1], a[2], a[3]};
    }
    std::fclose(f);
    return have_window && !image.empty();
}

// ---------------------------------------------------------------------------- renderer

BezelRenderer::~BezelRenderer() { release(); }

void BezelRenderer::release() {
    if (art_tex_) { SDL_DestroyTexture(art_tex_); art_tex_ = nullptr; }
    if (glow_tex_) { SDL_DestroyTexture(glow_tex_); glow_tex_ = nullptr; }
    if (ring_tex_) { SDL_DestroyTexture(ring_tex_); ring_tex_ = nullptr; }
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
    const int n = 128;
    std::vector<uint8_t> glow((size_t)n * n * 4), ring((size_t)n * n * 4);
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            const float dx = ((float)x + 0.5f) / (n * 0.5f) - 1.0f, dy = ((float)y + 0.5f) / (n * 0.5f) - 1.0f;
            const float d = std::sqrt(dx * dx + dy * dy);
            const float g = std::max(0.0f, 1.0f - d);
            const float ga = g * g;
            const float rd = (d - 0.86f) / 0.07f;
            const float ra = d < 1.0f ? std::exp(-rd * rd) + 0.18f * std::max(0.0f, 1.0f - std::fabs(d - 0.62f) / 0.03f) : 0.0f;
            uint8_t* gp = &glow[((size_t)y * n + x) * 4];
            uint8_t* rp = &ring[((size_t)y * n + x) * 4];
            gp[0] = gp[1] = gp[2] = 255; gp[3] = (uint8_t)std::min(255.0f, ga * 255.0f);
            rp[0] = rp[1] = rp[2] = 255; rp[3] = (uint8_t)std::min(255.0f, ra * 255.0f);
        }
    glow_tex_ = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, n, n);
    ring_tex_ = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, n, n);
    for (SDL_Texture* t : {glow_tex_, ring_tex_}) if (t) {
        SDL_UpdateTexture(t, nullptr, t == glow_tex_ ? glow.data() : ring.data(), n * 4);
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_ADD);
        SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR);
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

static float hash01(int i, int c) {
    uint32_t h = (uint32_t)i * 0x9E3779B1u ^ (uint32_t)c * 0x85EBCA77u;
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
    return (float)(h & 0xFFFFFF) / 16777216.0f;
}

void BezelRenderer::render_front(SDL_Renderer* ren, int out_w, int out_h, const GameTelemetry& tel,
                                 const BezelConfig& cfg, float t) {
    if (!is_active(out_w, out_h, cfg) || !cfg.anim) return;
    ensure_textures(ren);
    if (!glow_tex_ || !ring_tex_) return;
    float s, ox, oy;
    art_rect(out_w, out_h, s, ox, oy);
    auto blit = [&](SDL_Texture* tex, float x, float y, float r, uint8_t cr, uint8_t cg, uint8_t cb, float a) {
        if (a <= 0.004f || r <= 0.0f) return;
        SDL_SetTextureColorMod(tex, cr, cg, cb);
        SDL_SetTextureAlphaMod(tex, (uint8_t)std::min(255.0f, a * 255.0f));
        SDL_FRect d{ox + (x - r) * s, oy + (y - r) * s, 2 * r * s, 2 * r * s};
        SDL_RenderTexture(ren, tex, nullptr, &d);
    };

    const bool live = cfg.hud && tel.valid;

    // 1. Top-left: RVR-01 Gauntlet Ship / Shield Core
    if (lay_.core_shield.r > 0) {
        const BezelCircle& c = lay_.core_shield;
        const float pulse = 0.5f + 0.5f * std::sin(t * 2.4f);
        uint8_t cr = 50, cg = 220, cb = 255;
        float a = 0.35f + 0.25f * pulse;
        if (live) {
            if (tel.lives <= 1 || tel.hit_flare > 0.2f) {
                cr = 255; cg = 55; cb = 40;
                a = (std::fmod(t, 0.45f) < 0.22f) ? 0.92f : 0.18f;
            } else if (tel.lives == 2) {
                cr = 80; cg = 210; cb = 255;
                a = 0.48f + 0.25f * pulse;
            } else {
                cr = 40; cg = 245; cb = 255;
                a = 0.60f + 0.25f * pulse;
            }
        }
        blit(glow_tex_, c.x, c.y, c.r * 1.45f, cr, cg, cb, a * 0.65f);
        blit(glow_tex_, c.x, c.y, c.r * 0.72f, 220, 250, 255, a * 0.45f);
        blit(ring_tex_, c.x, c.y, c.r * (0.95f + 0.06f * pulse), cr, cg, cb, a * 0.75f);
        // Life pips orbiting the lower arc of the shield core
        const int pips = live ? std::clamp(tel.lives, 0, 5) : 3;
        for (int p = 0; p < pips; p++) {
            const float ang = kPi * 0.28f + ((float)p - (float)(pips - 1) * 0.5f) * 0.30f;
            const float px = c.x + std::cos(ang) * c.r * 1.12f;
            const float py = c.y + std::sin(ang) * c.r * 1.12f;
            blit(glow_tex_, px, py, 7.5f, cr, cg, cb, 0.90f);
            blit(glow_tex_, px, py, 3.5f, 255, 255, 255, 0.95f);
        }
    }

    // 2. Middle-left: 5 Weapon Array Hexagonal Sockets
    // Twin Shot (Cyan), Back Shot (Cobalt), Wave (Emerald), Free Range (Gold), Hunter (Magenta)
    static const uint8_t kWepCol[5][3] = {
        { 50, 230, 255},
        { 70, 140, 255},
        { 55, 240, 130},
        {255, 195,  55},
        {240,  85, 255}
    };
    const int active_wep = live ? std::clamp(tel.weapon, 0, 4) : ((int)(t * 0.5f) % 5);
    const uint8_t wep_mask = live ? tel.weapon_mask : 0x1Fu;
    for (int i = 0; i < 5; i++) {
        const BezelCircle& w = lay_.weapon[i];
        if (w.r <= 0) continue;
        const bool owned = (wep_mask & (1u << i)) != 0;
        const bool sel = (i == active_wep);
        const float pulse = 0.5f + 0.5f * std::sin(t * 3.5f + (float)i * 0.9f);
        float a = sel ? (0.78f + 0.22f * pulse) : (owned ? 0.26f : 0.06f);
        if (sel && live && tel.weapon_flare > 0.05f) a = std::min(1.0f, a + tel.weapon_flare * 0.5f);
        blit(glow_tex_, w.x, w.y, w.r * (sel ? 1.55f : 0.95f), kWepCol[i][0], kWepCol[i][1], kWepCol[i][2], a * 0.85f);
        if (sel) {
            blit(glow_tex_, w.x, w.y, w.r * 0.65f, 255, 255, 255, 0.72f + 0.25f * pulse);
            blit(ring_tex_, w.x, w.y, w.r * (1.15f + 0.12f * pulse), kWepCol[i][0], kWepCol[i][1], kWepCol[i][2], 0.90f);
        }
    }

    // 3. Bottom-left: 3 CRAW Satellite Unit Sockets
    const int craw_n = live ? std::clamp(tel.craw, 0, 3) : 2;
    for (int i = 0; i < 3; i++) {
        const BezelCircle& cr = lay_.craw[i];
        if (cr.r <= 0) continue;
        const bool active = i < craw_n;
        const float pulse = 0.5f + 0.5f * std::sin(t * 3.0f + (float)i * 2.1f);
        const float a = active ? (0.65f + 0.30f * pulse) : 0.12f;
        blit(glow_tex_, cr.x, cr.y, cr.r * (active ? 1.35f : 0.85f), 70, 230, 255, a * 0.75f);
        if (active) {
            blit(glow_tex_, cr.x, cr.y, cr.r * 0.55f, 220, 255, 255, 0.75f);
            blit(ring_tex_, cr.x, cr.y, cr.r * (1.05f + 0.10f * pulse), 100, 240, 255, 0.80f);
        }
    }

    // 4. Top-right: Over Weapon Plasma Reactor Core
    if (lay_.core_overweapon.r > 0) {
        const BezelCircle& c = lay_.core_overweapon;
        const float energy = live ? std::clamp(tel.overweapon_energy, 0.15f, 1.0f) : (0.55f + 0.35f * std::sin(t * 1.4f));
        const bool surge = live && tel.overweapon_active;
        const float pulse = 0.5f + 0.5f * std::sin(t * (surge ? 6.0f : 2.0f));
        // Outer amber-gold plasma aura + inner cyan-white core
        blit(glow_tex_, c.x, c.y, c.r * (1.35f + 0.35f * energy), 255, 160, 45, (0.30f + 0.55f * energy) * (0.8f + 0.2f * pulse));
        blit(glow_tex_, c.x, c.y, c.r * (0.70f + 0.25f * energy), surge ? 255 : 90, surge ? 235 : 220, surge ? 180 : 255, 0.45f + 0.45f * energy);
        blit(ring_tex_, c.x, c.y, c.r * (0.95f + 0.08f * pulse), 255, 195, 75, 0.35f + 0.55f * energy);
        if (surge) {
            const float ph = std::fmod(t * 2.2f, 1.0f);
            blit(ring_tex_, c.x, c.y, c.r * (0.9f + 0.75f * ph), 255, 240, 190, (1.0f - ph) * 0.85f);
        }
    }

    // 5. Middle-right: Vertical Tactical Telemetry Bar Bay (Speed + Reactor Power LEDs)
    const BezelRect& b = lay_.bar_telemetry;
    if (b.x1 > b.x0 && b.y1 > b.y0) {
        SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
        const float bw = (b.x1 - b.x0) * s;
        const float bh = (b.y1 - b.y0) * s;
        const float bx = ox + b.x0 * s;
        const float by = oy + b.y0 * s;
        const int segs = 12;
        const float seg_h = bh / (float)segs;
        const float speed_frac = live ? ((float)(tel.speed + 1) / 4.0f) : (0.5f + 0.25f * std::sin(t * 1.1f));
        const float pwr_frac = live ? tel.overweapon_energy : (0.6f + 0.3f * std::cos(t * 1.7f));
        const int spd_lit = (int)std::round(speed_frac * (float)segs);
        const int pwr_lit = (int)std::round(pwr_frac * (float)segs);
        const float col_w = bw * 0.38f;
        const float gap_x = bw * 0.08f;
        for (int i = 0; i < segs; i++) {
            const float sy = by + bh - (float)(i + 1) * seg_h + seg_h * 0.14f;
            const float sh = std::max(2.0f, seg_h * 0.72f);
            // Left bar: Ship Speed (Cyan -> Bright White-Cyan)
            if (i < spd_lit) {
                SDL_SetRenderDrawColor(ren, 50, 215, 255, 225);
            } else {
                SDL_SetRenderDrawColor(ren, 20, 48, 65, 110);
            }
            SDL_FRect r1{bx + gap_x, sy, col_w, sh};
            SDL_RenderFillRect(ren, &r1);
            // Right bar: Over Weapon / Reactor Energy (Green -> Amber -> Red-Orange at top)
            if (i < pwr_lit) {
                const bool high = i >= 9, mid = i >= 5;
                SDL_SetRenderDrawColor(ren, high ? 255 : (mid ? 255 : 65), high ? 85 : (mid ? 185 : 235), high ? 45 : (mid ? 50 : 140), 230);
            } else {
                SDL_SetRenderDrawColor(ren, 45, 32, 22, 110);
            }
            SDL_FRect r2{bx + bw - gap_x - col_w, sy, col_w, sh};
            SDL_RenderFillRect(ren, &r2);
        }
    }

    // 6. Bottom-right: Octagonal Boss / Threat Warning Beacon
    if (lay_.beacon_boss.r > 0) {
        const BezelCircle& c = lay_.beacon_boss;
        const bool alert = live && tel.boss_warning;
        const float strobe = alert ? ((std::fmod(t, 0.36f) < 0.18f) ? 1.0f : 0.12f)
                                   : (0.14f + 0.10f * std::sin(t * 1.6f));
        blit(glow_tex_, c.x, c.y, c.r * (alert ? 1.65f : 1.05f), 255, alert ? 45 : 130, alert ? 30 : 40, strobe * 0.90f);
        if (alert) {
            blit(glow_tex_, c.x, c.y, c.r * 0.65f, 255, 220, 180, strobe * 0.85f);
            blit(ring_tex_, c.x, c.y, c.r * 1.25f, 255, 70, 40, strobe * 0.90f);
        }
    }

    // 7. Ambient plasma conduit particles (cyan on left, amber/cyan on right)
    auto draw_sparks = [&](const BezelRect& r, bool right_side) {
        if (r.x1 <= r.x0) return;
        for (int i = 0; i < 18; i++) {
            const int seed = i + (right_side ? 100 : 0);
            const float span = r.y1 - r.y0;
            const float speed = 35.0f + 55.0f * hash01(seed, 0);
            const float life = std::fmod(t * speed + hash01(seed, 1) * span, span);
            const float y = right_side ? (r.y0 + life) : (r.y1 - life);
            const float x = r.x0 + (r.x1 - r.x0) * hash01(seed, 2) + 8.0f * std::sin(t * 1.4f + (float)i);
            const float fade = std::sin(life / span * kPi);
            const float tw = 0.55f + 0.45f * std::sin(t * 4.5f + (float)seed * 2.3f);
            if (right_side && (i & 1))
                blit(glow_tex_, x, y, 4.5f + 4.5f * hash01(seed, 3), 255, 170, 60, 0.55f * fade * tw);
            else
                blit(glow_tex_, x, y, 4.5f + 4.5f * hash01(seed, 3), 70, 220, 255, 0.55f * fade * tw);
        }
    };
    draw_sparks(lay_.sparks_left, false);
    draw_sparks(lay_.sparks_right, true);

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
