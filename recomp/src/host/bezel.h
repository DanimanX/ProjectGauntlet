#pragma once
#include "sdl_compat.h"
#include "telemetry.h"
#include <string>
#include <vector>

struct BezelConfig {
    bool enabled = true;
    bool anim = true;       // cockpit cores, weapon LEDs, reactor, particles
    bool hud = true;        // live RAM telemetry panels (weapons, speed, CRAW, Over Weapon, alert)
    int scanlines = 0;      // 0 = Off, 1 = Subtle, 2 = Strong
};

struct BezelCircle { float x, y, r; };
struct BezelRect { float x0, y0, x1, y1; };

// Layout read from gauntlet_16x9.ini next to the artwork. Coordinates are in image pixels.
struct BezelLayout {
    std::string image;
    int img_w = 0, img_h = 0;
    BezelRect window{0, 0, 0, 0};
    BezelCircle core_shield{};            // Left top: RVR-01 Gauntlet ship / shield core
    BezelCircle weapon[5]{};              // Left middle: 5 weapon sockets
    BezelCircle craw[3]{};                // Left bottom: 3 CRAW satellite sockets
    BezelCircle core_overweapon{};        // Right top: Over Weapon plasma reactor
    BezelRect bar_telemetry{0, 0, 0, 0};  // Right middle: vertical tactical gauge bay
    BezelCircle beacon_boss{};            // Right bottom: boss / threat warning beacon
    BezelRect sparks_left{0, 0, 0, 0}, sparks_right{0, 0, 0, 0};
    bool load(const std::string& ini_path);
};

// 16:9 illustrated Thunder Force V (RVR-01 Gauntlet) cockpit bezel with live functional panels.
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
    SDL_Texture* ring_tex_ = nullptr;
    SDL_Renderer* owner_ = nullptr;

    void ensure_textures(SDL_Renderer* ren);
    void art_rect(int out_w, int out_h, float& s, float& ox, float& oy) const;
};

void draw_scanlines(SDL_Renderer* ren, const SDL_FRect& r, int lines, int strength);
