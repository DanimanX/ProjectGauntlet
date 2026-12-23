#include "touch_pad.h"
#include <algorithm>
#include <cmath>
#include <cstring>

static constexpr float kPi = 3.14159265358979323846f;

void TouchPad::clear() {
    fingers_.clear();
    stick_dx_ = 0.0f;
    stick_dy_ = 0.0f;
}

TouchPad::Layout TouchPad::compute_layout(int ow_i, int oh_i) {
    Layout L{};
    const float ow = (float)std::max(1, ow_i);
    const float oh = (float)std::max(1, oh_i);
    L.ow = ow;
    L.oh = oh;

    const float unit = std::min(oh, ow * 0.5625f);
    const float pad_margin_x = unit * 0.045f;
    const float pad_margin_y = unit * 0.075f;

    // Left: classic Sega Saturn circular rolling 8-way D-pad disc
    L.dpad_r = unit * 0.195f;
    L.dpad_cx = pad_margin_x + L.dpad_r;
    L.dpad_cy = oh - pad_margin_y - L.dpad_r;

    // Right: authentic Sega Saturn Model 2 arched 6-button layout (A/B/C larger bottom, X/Y/Z upper)
    const float r_abc = unit * 0.084f;
    const float r_xyz = unit * 0.068f;
    const float step_x = r_abc * 2.15f;
    const float right_edge = ow - pad_margin_x;

    // Bottom row: A (left-low), B (mid-arched up), C (right-higher)
    const float cx_c = right_edge - r_abc * 1.05f;
    const float cx_b = cx_c - step_x;
    const float cx_a = cx_b - step_x;
    const float cy_a = oh - pad_margin_y - r_abc * 1.15f;
    const float cy_b = cy_a - r_abc * 0.58f;
    const float cy_c = cy_b - r_abc * 0.44f;

    // Top row: X, Y, Z arched above A, B, C with slight rightward Saturn slant
    const float row_gap = r_abc + r_xyz + unit * 0.045f;
    const float slant_x = r_abc * 0.24f;
    const float cx_x = cx_a + slant_x;
    const float cx_y = cx_b + slant_x;
    const float cx_z = cx_c + slant_x;
    const float cy_x = cy_a - row_gap;
    const float cy_y = cy_b - row_gap;
    const float cy_z = cy_c - row_gap;

    L.face[0] = {SB_A, "A", cx_a, cy_a, r_abc, 65, 165, 255};
    L.face[1] = {SB_B, "B", cx_b, cy_b, r_abc, 60, 220, 175};
    L.face[2] = {SB_C, "C", cx_c, cy_c, r_abc, 255, 185, 55};
    L.face[3] = {SB_X, "X", cx_x, cy_x, r_xyz, 95, 205, 255};
    L.face[4] = {SB_Y, "Y", cx_y, cy_y, r_xyz, 255, 210, 85};
    L.face[5] = {SB_Z, "Z", cx_z, cy_z, r_xyz, 255, 95, 95};

    // Shoulder triggers (L top-left, R top-right) + START & MENU pills (top-center)
    const float sh_w = unit * 0.24f;
    const float sh_h = unit * 0.095f;
    const float sh_y = unit * 0.045f;
    L.pills[0] = {SB_L, "L", pad_margin_x, sh_y, sh_w, sh_h, 110, 195, 255};
    L.pills[1] = {SB_R, "R", ow - pad_margin_x - sh_w, sh_y, sh_w, sh_h, 110, 195, 255};

    const float pill_w = unit * 0.175f;
    const float pill_h = unit * 0.072f;
    const float pill_gap = unit * 0.035f;
    const float center_x = ow * 0.5f;
    L.pills[2] = {SB_START, "START", center_x - pill_w - pill_gap * 0.5f, sh_y, pill_w, pill_h, 255, 200, 75};
    L.pills[3] = {-1, "MENU", center_x + pill_gap * 0.5f, sh_y, pill_w, pill_h, 90, 210, 255};

    return L;
}

static bool point_in_rect(float px, float py, float x, float y, float w, float h, float pad = 0.0f) {
    return px >= x - pad && px <= x + w + pad && py >= y - pad && py <= y + h + pad;
}

TouchPadEvents TouchPad::handle_event(const SDL_Event& e, int ow, int oh, bool visible, bool menu_open) {
    TouchPadEvents ev{};
#ifdef RG_SDL2
    const bool is_down = (e.type == SDL_FINGERDOWN);
    const bool is_motion = (e.type == SDL_FINGERMOTION);
    const bool is_up = (e.type == SDL_FINGERUP);
#else
    const bool is_down = (e.type == SDL_EVENT_FINGER_DOWN);
    const bool is_motion = (e.type == SDL_EVENT_FINGER_MOTION);
    const bool is_up = (e.type == SDL_EVENT_FINGER_UP || e.type == SDL_EVENT_FINGER_CANCELED);
#endif
    if (!is_down && !is_motion && !is_up) return ev;

#ifdef RG_SDL2
    const int64_t fid = (int64_t)e.tfinger.fingerId;
#else
    const int64_t fid = (int64_t)e.tfinger.fingerID;
#endif
    const float nx = e.tfinger.x;
    const float ny = e.tfinger.y;
    const Layout L = compute_layout(ow, oh);
    const float px = nx * L.ow;
    const float py = ny * L.oh;

    if (is_down) {
        // When touch controls are hidden during gameplay, a 2-finger tap opens the in-game menu
        // so players can always re-enable touch buttons or change settings without a gamepad.
        if (!visible && !menu_open) {
            fingers_.push_back({fid, nx, ny, false});
            if (fingers_.size() >= 2) {
                ev.open_menu = true;
                clear();
            }
            return ev;
        }
        if (visible && !menu_open) {
            const RectBtn& m = L.pills[3];
            if (point_in_rect(px, py, m.x, m.y, m.w, m.h, m.h * 0.25f)) {
                ev.open_menu = true;
                clear();
                return ev;
            }
        }
        const float dx = px - L.dpad_cx;
        const float dy = py - L.dpad_cy;
        const bool on_dpad = (dx * dx + dy * dy) <= (L.dpad_r * 1.45f) * (L.dpad_r * 1.45f);
        auto it = std::find_if(fingers_.begin(), fingers_.end(), [&](const Finger& f) { return f.id == fid; });
        if (it != fingers_.end()) {
            it->x = nx; it->y = ny; it->is_dpad = on_dpad;
        } else {
            fingers_.push_back({fid, nx, ny, on_dpad});
        }
    } else if (is_motion) {
        for (Finger& f : fingers_) {
            if (f.id == fid) { f.x = nx; f.y = ny; break; }
        }
    } else if (is_up) {
        fingers_.erase(std::remove_if(fingers_.begin(), fingers_.end(),
                                      [&](const Finger& f) { return f.id == fid; }),
                       fingers_.end());
    }
    return ev;
}

uint16_t TouchPad::active_mask(int ow, int oh, bool visible) const {
    stick_dx_ = 0.0f;
    stick_dy_ = 0.0f;
    if (!visible || fingers_.empty()) return 0;

    const Layout L = compute_layout(ow, oh);
    uint16_t on = 0;

    for (const Finger& f : fingers_) {
        const float px = f.x * L.ow;
        const float py = f.y * L.oh;

        if (f.is_dpad) {
            const float dx = px - L.dpad_cx;
            const float dy = py - L.dpad_cy;
            const float dist = std::sqrt(dx * dx + dy * dy);
            const float norm = std::min(1.0f, dist / std::max(1.0f, L.dpad_r));
            if (dist > 1e-3f) {
                stick_dx_ = (dx / dist) * norm;
                stick_dy_ = (dy / dist) * norm;
            }
            if (dist >= L.dpad_r * 0.18f) {
                // 8-way Saturn rolling pad: 45-degree sectors with generous diagonal zones
                const float ang = std::atan2(dy, dx); // -pi..pi, 0=right, pi/2=down
                const float deg = ang * (180.0f / kPi);
                if (deg > -67.5f && deg < 67.5f) on |= kSatButtons[SB_RIGHT].bit;
                if (deg > 112.5f || deg < -112.5f) on |= kSatButtons[SB_LEFT].bit;
                if (deg > 22.5f && deg < 157.5f) on |= kSatButtons[SB_DOWN].bit;
                if (deg < -22.5f && deg > -157.5f) on |= kSatButtons[SB_UP].bit;
            }
            continue;
        }

        // Check shoulder & START pills (skip index 3 = MENU)
        bool hit_pill = false;
        for (int i = 0; i < 3; i++) {
            const RectBtn& p = L.pills[i];
            if (point_in_rect(px, py, p.x, p.y, p.w, p.h, p.h * 0.22f)) {
                on |= kSatButtons[p.id].bit;
                hit_pill = true;
            }
        }
        if (hit_pill) continue;

        // Check 6 Saturn face buttons (generous 1.24x touch radius for comfortable thumb rolling)
        for (int i = 0; i < 6; i++) {
            const CircleBtn& b = L.face[i];
            const float dx = px - b.cx;
            const float dy = py - b.cy;
            const float hr = b.r * 1.24f;
            if (dx * dx + dy * dy <= hr * hr) {
                on |= kSatButtons[b.btn].bit;
            }
        }
    }
    return on;
}

void TouchPad::release() {
    if (circle_tex_) { SDL_DestroyTexture(circle_tex_); circle_tex_ = nullptr; }
    if (ring_tex_) { SDL_DestroyTexture(ring_tex_); ring_tex_ = nullptr; }
    if (pill_tex_) { SDL_DestroyTexture(pill_tex_); pill_tex_ = nullptr; }
    cached_ren_ = nullptr;
}

static SDL_Texture* make_rgba_tex(SDL_Renderer* ren, int w, int h, const std::vector<uint32_t>& px) {
    SDL_Texture* t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, w, h);
    if (!t) return nullptr;
    SDL_UpdateTexture(t, nullptr, px.data(), w * 4);
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    const char* rname = SDL_GetRendererName(ren);
    const bool is_sw = (rname && std::strcmp(rname, "software") == 0);
    SDL_SetTextureScaleMode(t, is_sw ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);
    return t;
}

void TouchPad::ensure_textures(SDL_Renderer* ren) const {
    if (cached_ren_ == ren && circle_tex_ && ring_tex_ && pill_tex_) return;
    if (circle_tex_) { SDL_DestroyTexture(circle_tex_); circle_tex_ = nullptr; }
    if (ring_tex_) { SDL_DestroyTexture(ring_tex_); ring_tex_ = nullptr; }
    if (pill_tex_) { SDL_DestroyTexture(pill_tex_); pill_tex_ = nullptr; }
    cached_ren_ = ren;

    // 1. Smooth anti-aliased filled disc (128x128) with subtle dome shading
    constexpr int kDiscSz = 128;
    std::vector<uint32_t> disc((size_t)kDiscSz * kDiscSz, 0);
    const float c = (float)kDiscSz * 0.5f;
    const float r = c - 1.5f;
    for (int y = 0; y < kDiscSz; y++) {
        for (int x = 0; x < kDiscSz; x++) {
            const float dx = ((float)x + 0.5f) - c;
            const float dy = ((float)y + 0.5f) - c;
            const float d = std::sqrt(dx * dx + dy * dy);
            const float cov = std::clamp(r - d + 0.75f, 0.0f, 1.0f);
            if (cov > 0.0f) {
                const uint8_t a = (uint8_t)std::lround(cov * 255.0f);
                // Subtle top-left highlight for tactile Saturn button depth
                const float hl = std::clamp(1.0f - (dy / r) * 0.08f, 0.88f, 1.0f);
                const uint8_t s = (uint8_t)std::lround(hl * 255.0f);
                disc[(size_t)y * kDiscSz + (size_t)x] = ((uint32_t)a << 24) | ((uint32_t)s << 16) | ((uint32_t)s << 8) | s;
            }
        }
    }
    circle_tex_ = make_rgba_tex(ren, kDiscSz, kDiscSz, disc);

    // 2. Crisp anti-aliased circular bezel ring (128x128)
    std::vector<uint32_t> ring((size_t)kDiscSz * kDiscSz, 0);
    const float r_out = c - 1.5f;
    const float r_in = r_out - 4.5f;
    for (int y = 0; y < kDiscSz; y++) {
        for (int x = 0; x < kDiscSz; x++) {
            const float dx = ((float)x + 0.5f) - c;
            const float dy = ((float)y + 0.5f) - c;
            const float d = std::sqrt(dx * dx + dy * dy);
            const float cov = std::min(std::clamp(r_out - d + 0.75f, 0.0f, 1.0f),
                                       std::clamp(d - r_in + 0.75f, 0.0f, 1.0f));
            if (cov > 0.0f) {
                const uint8_t a = (uint8_t)std::lround(cov * 255.0f);
                ring[(size_t)y * kDiscSz + (size_t)x] = ((uint32_t)a << 24) | 0x00FFFFFFu;
            }
        }
    }
    ring_tex_ = make_rgba_tex(ren, kDiscSz, kDiscSz, ring);

    // 3. Smooth anti-aliased rounded capsule pill (128x64)
    constexpr int kPillW = 128, kPillH = 64;
    std::vector<uint32_t> pill((size_t)kPillW * kPillH, 0);
    const float pr = (float)kPillH * 0.5f - 1.5f;
    const float pcx0 = (float)kPillH * 0.5f;
    const float pcx1 = (float)kPillW - (float)kPillH * 0.5f;
    const float pcy = (float)kPillH * 0.5f;
    for (int y = 0; y < kPillH; y++) {
        for (int x = 0; x < kPillW; x++) {
            const float fx = (float)x + 0.5f;
            const float fy = (float)y + 0.5f;
            const float cx_clamped = std::clamp(fx, pcx0, pcx1);
            const float dx = fx - cx_clamped;
            const float dy = fy - pcy;
            const float d = std::sqrt(dx * dx + dy * dy);
            const float cov = std::clamp(pr - d + 0.75f, 0.0f, 1.0f);
            if (cov > 0.0f) {
                const uint8_t a = (uint8_t)std::lround(cov * 255.0f);
                pill[(size_t)y * kPillW + (size_t)x] = ((uint32_t)a << 24) | 0x00FFFFFFu;
            }
        }
    }
    pill_tex_ = make_rgba_tex(ren, kPillW, kPillH, pill);
}

void TouchPad::draw_filled_circle(SDL_Renderer* ren, float cx, float cy, float r,
                                  uint8_t cr, uint8_t cg, uint8_t cb, uint8_t ca) const {
    if (r < 1.0f || ca == 0 || !circle_tex_) return;
    SDL_SetTextureColorMod(circle_tex_, cr, cg, cb);
    SDL_SetTextureAlphaMod(circle_tex_, ca);
    const SDL_FRect dst{cx - r, cy - r, r * 2.0f, r * 2.0f};
    SDL_RenderTexture(ren, circle_tex_, nullptr, &dst);
}

void TouchPad::draw_circle_ring(SDL_Renderer* ren, float cx, float cy, float r,
                                uint8_t cr, uint8_t cg, uint8_t cb, uint8_t ca) const {
    if (r < 2.0f || ca == 0 || !ring_tex_) return;
    SDL_SetTextureColorMod(ring_tex_, cr, cg, cb);
    SDL_SetTextureAlphaMod(ring_tex_, ca);
    const SDL_FRect dst{cx - r, cy - r, r * 2.0f, r * 2.0f};
    SDL_RenderTexture(ren, ring_tex_, nullptr, &dst);
}

void TouchPad::draw_rounded_pill(SDL_Renderer* ren, float x, float y, float w, float h,
                                 uint8_t cr, uint8_t cg, uint8_t cb, uint8_t ca) const {
    if (w < 2.0f || h < 2.0f || ca == 0 || !pill_tex_) return;
    SDL_SetTextureColorMod(pill_tex_, cr, cg, cb);
    SDL_SetTextureAlphaMod(pill_tex_, ca);
    const SDL_FRect dst{x, y, w, h};
    SDL_RenderTexture(ren, pill_tex_, nullptr, &dst);
}

static void draw_centered_label(SDL_Renderer* ren, float cx, float cy, const char* text, float scale,
                                uint8_t cr, uint8_t cg, uint8_t cb, uint8_t ca) {
    const float sc = std::max(1.0f, std::floor(scale));
    SDL_SetRenderScale(ren, sc, sc);
    SDL_SetRenderDrawColor(ren, cr, cg, cb, ca);
    const float tw = 8.0f * (float)std::strlen(text);
    SDL_RenderDebugText(ren, cx / sc - tw * 0.5f, cy / sc - 4.0f, text);
    SDL_SetRenderScale(ren, 1.0f, 1.0f);
}

void TouchPad::render(SDL_Renderer* ren, int ow, int oh, bool visible, int opacity_pct) const {
    if (!visible || ow <= 0 || oh <= 0) return;

    ensure_textures(ren);

    const float alpha_mul = std::clamp((float)opacity_pct / 100.0f, 0.15f, 1.0f);
    auto A = [&](int base) -> uint8_t {
        return (uint8_t)std::clamp((int)std::lround((float)base * alpha_mul), 0, 255);
    };

    const Layout L = compute_layout(ow, oh);
    const uint16_t held = active_mask(ow, oh, true);

    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);

    // 1. Sega Saturn 8-way circular rolling D-pad disc
    const bool up = (held & kSatButtons[SB_UP].bit) != 0;
    const bool dn = (held & kSatButtons[SB_DOWN].bit) != 0;
    const bool lf = (held & kSatButtons[SB_LEFT].bit) != 0;
    const bool rt = (held & kSatButtons[SB_RIGHT].bit) != 0;
    const bool any_dir = up || dn || lf || rt;

    // Outer recessed Saturn well + metallic rim
    draw_filled_circle(ren, L.dpad_cx, L.dpad_cy, L.dpad_r * 1.04f, 10, 14, 22, A(145));
    draw_filled_circle(ren, L.dpad_cx, L.dpad_cy, L.dpad_r * 0.94f, 24, 30, 44, A(165));
    draw_circle_ring(ren, L.dpad_cx, L.dpad_cy, L.dpad_r * 1.02f,
                     any_dir ? 75 : 95, any_dir ? 210 : 120, any_dir ? 255 : 155, A(any_dir ? 240 : 175));

    // Saturn floating cross ridges
    const float arm_w = L.dpad_r * 0.34f;
    const float arm_l = L.dpad_r * 0.80f;
    SDL_SetRenderDrawColor(ren, 42, 52, 72, A(210));
    SDL_FRect vbar{L.dpad_cx - arm_w * 0.5f, L.dpad_cy - arm_l, arm_w, arm_l * 2.0f};
    SDL_FRect hbar{L.dpad_cx - arm_l, L.dpad_cy - arm_w * 0.5f, arm_l * 2.0f, arm_w};
    SDL_RenderFillRect(ren, &vbar);
    SDL_RenderFillRect(ren, &hbar);

    // Directional active glow pads
    const float seg = L.dpad_r * 0.44f;
    if (up) {
        SDL_SetRenderDrawColor(ren, 65, 215, 255, A(230));
        SDL_FRect r{L.dpad_cx - arm_w * 0.42f, L.dpad_cy - arm_l + 2.0f, arm_w * 0.84f, seg};
        SDL_RenderFillRect(ren, &r);
    }
    if (dn) {
        SDL_SetRenderDrawColor(ren, 65, 215, 255, A(230));
        SDL_FRect r{L.dpad_cx - arm_w * 0.42f, L.dpad_cy + arm_l - seg - 2.0f, arm_w * 0.84f, seg};
        SDL_RenderFillRect(ren, &r);
    }
    if (lf) {
        SDL_SetRenderDrawColor(ren, 65, 215, 255, A(230));
        SDL_FRect r{L.dpad_cx - arm_l + 2.0f, L.dpad_cy - arm_w * 0.42f, seg, arm_w * 0.84f};
        SDL_RenderFillRect(ren, &r);
    }
    if (rt) {
        SDL_SetRenderDrawColor(ren, 65, 215, 255, A(230));
        SDL_FRect r{L.dpad_cx + arm_l - seg - 2.0f, L.dpad_cy - arm_w * 0.42f, seg, arm_w * 0.84f};
        SDL_RenderFillRect(ren, &r);
    }

    // Center pivot concave dimple + live thumb indicator
    draw_filled_circle(ren, L.dpad_cx, L.dpad_cy, L.dpad_r * 0.22f, 16, 20, 30, A(200));
    if (any_dir) {
        const float tx = L.dpad_cx + stick_dx_ * L.dpad_r * 0.62f;
        const float ty = L.dpad_cy + stick_dy_ * L.dpad_r * 0.62f;
        draw_filled_circle(ren, tx, ty, L.dpad_r * 0.16f, 120, 235, 255, A(235));
    }

    // 2. Sega Saturn 6 arched face buttons (A/B/C + X/Y/Z)
    for (int i = 0; i < 6; i++) {
        const CircleBtn& b = L.face[i];
        const bool down = (held & kSatButtons[b.btn].bit) != 0;
        const float r = down ? b.r * 0.94f : b.r;
        // Outer dark collar
        draw_filled_circle(ren, b.cx, b.cy, r * 1.06f, 10, 14, 22, A(150));
        // Button body
        if (down) {
            draw_filled_circle(ren, b.cx, b.cy, r * 0.96f, b.cr, b.cg, b.cb, A(225));
        } else {
            draw_filled_circle(ren, b.cx, b.cy, r * 0.96f,
                               (uint8_t)(b.cr / 5 + 18), (uint8_t)(b.cg / 5 + 22), (uint8_t)(b.cb / 5 + 30), A(175));
        }
        // Colored Saturn bezel ring
        draw_circle_ring(ren, b.cx, b.cy, r * 0.98f,
                         b.cr, b.cg, b.cb, A(down ? 255 : 215));
        const float lsc = std::max(1.0f, r / 18.0f);
        draw_centered_label(ren, b.cx, b.cy, b.label, lsc,
                            down ? 12 : 240, down ? 18 : 246, down ? 26 : 255, A(down ? 255 : 235));
    }

    // 3. Shoulder triggers (L, R) and top-center pills (START, MENU)
    for (int i = 0; i < 4; i++) {
        const RectBtn& p = L.pills[i];
        const bool down = (p.id >= 0) && ((held & kSatButtons[p.id].bit) != 0);
        if (down) {
            draw_rounded_pill(ren, p.x, p.y, p.w, p.h, p.cr, p.cg, p.cb, A(220));
        } else {
            draw_rounded_pill(ren, p.x, p.y, p.w, p.h, 18, 24, 36, A(160));
        }
        // Top & bottom border highlight
        SDL_SetRenderDrawColor(ren, p.cr, p.cg, p.cb, A(down ? 255 : 195));
        SDL_FRect top{p.x + p.h * 0.35f, p.y, std::max(0.0f, p.w - p.h * 0.70f), 2.0f};
        SDL_FRect bot{p.x + p.h * 0.35f, p.y + p.h - 2.0f, std::max(0.0f, p.w - p.h * 0.70f), 2.0f};
        SDL_RenderFillRect(ren, &top);
        SDL_RenderFillRect(ren, &bot);

        const float lsc = std::max(1.0f, p.h / 20.0f);
        draw_centered_label(ren, p.x + p.w * 0.5f, p.y + p.h * 0.5f, p.label, lsc,
                            down ? 12 : 235, down ? 18 : 242, down ? 28 : 255, A(down ? 255 : 225));
    }

    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
}
