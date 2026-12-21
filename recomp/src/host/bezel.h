#pragma once
#include "sdl_compat.h"
#include "telemetry.h"
#include <string>
#include <vector>

struct BezelConfig {
    bool enabled = true;
    bool anim = true;       // live animations, surge pulse, boss warning strobe
    bool hud = true;        // live RAM telemetry gadgets (M2 ShotTriggers style)
    int scanlines = 0;      // 0 = Off, 1 = Subtle, 2 = Strong
};

struct BezelRect { float x0, y0, x1, y1; };

// Layout read from gauntlet_16x9.ini next to the artwork. Coordinates are in image pixels.
struct BezelLayout {
    std::string image;
    int img_w = 0, img_h = 0;
    BezelRect window{0, 0, 0, 0};

    // Left wing M2 gadget bays
    BezelRect panel_stage{0, 0, 0, 0};
    BezelRect panel_weapons{0, 0, 0, 0};
    BezelRect panel_speed{0, 0, 0, 0};
    BezelRect panel_craw{0, 0, 0, 0};
    BezelRect panel_stock{0, 0, 0, 0};

    // Right wing M2 gadget bays
    BezelRect panel_score{0, 0, 0, 0};
    BezelRect panel_overweapon{0, 0, 0, 0};
    BezelRect panel_threat{0, 0, 0, 0};
    BezelRect panel_input{0, 0, 0, 0};
    BezelRect panel_system{0, 0, 0, 0};

    bool load(const std::string& ini_path);
};

// 16:9 M2 ShotTriggers-style functional gadget bezel for Thunder Force V (RVR-01 Gauntlet).
class BezelRenderer {
public:
    BezelRenderer() = default;
    ~BezelRenderer();
    BezelRenderer(const BezelRenderer&) = delete;
    BezelRenderer& operator=(const BezelRenderer&) = delete;

    bool load(const std::vector<std::string>& dirs, const char* name);
    bool loaded() const { return !pixels_.empty(); }

    bool is_active(int out_w, int out_h, const BezelConfig& cfg) const;
    SDL_FRect compute_game_rect(int out_w, int out_h, const BezelConfig& cfg) const;

    void render_back(SDL_Renderer* ren, int out_w, int out_h, const BezelConfig& cfg);
    void render_front(SDL_Renderer* ren, int out_w, int out_h, const GameTelemetry& tel,
                      const BezelConfig& cfg, float time_s);

    void release();

private:
    BezelLayout lay_;
    std::vector<uint8_t> pixels_;
    SDL_Texture* art_tex_ = nullptr;
    SDL_Texture* glow_tex_ = nullptr;
    SDL_Texture* font_tex_ = nullptr;
    SDL_Renderer* owner_ = nullptr;

    void ensure_textures(SDL_Renderer* ren);
    void art_rect(int out_w, int out_h, float& s, float& ox, float& oy) const;
};

void draw_scanlines(SDL_Renderer* ren, const SDL_FRect& r, int lines, int strength);
