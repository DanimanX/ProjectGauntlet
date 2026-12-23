#pragma once
#include "sdl_compat.h"
#include "input_map.h"
#include <cstdint>
#include <vector>

// Authentic Sega Saturn Model 2 translucent touch controller overlay (8-way rolling D-pad,
// 6 arched face buttons A/B/C/X/Y/Z, L/R shoulder triggers, Start, and Menu pill).
// Can be toggled on/off at runtime via Settings::touch_controls (Menu -> INPUT -> Saturn Touch Pad).
struct TouchPadEvents {
    bool open_menu = false;
};

class TouchPad {
public:
    // Handle SDL finger down/motion/up events (normalized 0..1 coordinates).
    // Returns events like Menu button tap or 2-finger tap (when touch pad is hidden).
    TouchPadEvents handle_event(const SDL_Event& e, int ow, int oh, bool visible, bool menu_open);

    // Clear all held fingers (e.g., when opening menu or losing focus).
    void clear();

    // Active-high mask of Saturn button bits currently held by touch (kSatButtons[b].bit).
    uint16_t active_mask(int ow, int oh, bool visible) const;

    // Draw the Sega Saturn virtual controller overlay.
    void render(SDL_Renderer* ren, int ow, int oh, bool visible, int opacity_pct) const;

    // Release cached GPU textures before destroying the SDL_Renderer.
    void release();

private:
    struct Finger {
        int64_t id = 0;
        float x = 0.0f;   // normalized 0..1
        float y = 0.0f;
        bool is_dpad = false;
    };
    struct CircleBtn {
        SatButton btn;
        const char* label;
        float cx, cy, r;
        uint8_t cr, cg, cb;   // accent tint
    };
    struct RectBtn {
        int id;               // SatButton or -1 for MENU
        const char* label;
        float x, y, w, h;
        uint8_t cr, cg, cb;
    };
    struct Layout {
        float ow = 1.0f, oh = 1.0f;
        float dpad_cx = 0, dpad_cy = 0, dpad_r = 0;
        CircleBtn face[6];    // A, B, C, X, Y, Z
        RectBtn pills[4];     // L, R, START, MENU
    };

    std::vector<Finger> fingers_;
    mutable float stick_dx_ = 0.0f;
    mutable float stick_dy_ = 0.0f;
    mutable SDL_Renderer* cached_ren_ = nullptr;
    mutable SDL_Texture* circle_tex_ = nullptr;
    mutable SDL_Texture* ring_tex_ = nullptr;
    mutable SDL_Texture* pill_tex_ = nullptr;

    static Layout compute_layout(int ow, int oh);
    void ensure_textures(SDL_Renderer* ren) const;
    void draw_filled_circle(SDL_Renderer* ren, float cx, float cy, float r,
                            uint8_t cr, uint8_t cg, uint8_t cb, uint8_t ca) const;
    void draw_circle_ring(SDL_Renderer* ren, float cx, float cy, float r,
                          uint8_t cr, uint8_t cg, uint8_t cb, uint8_t ca) const;
    void draw_rounded_pill(SDL_Renderer* ren, float x, float y, float w, float h,
                           uint8_t cr, uint8_t cg, uint8_t cb, uint8_t ca) const;
};
