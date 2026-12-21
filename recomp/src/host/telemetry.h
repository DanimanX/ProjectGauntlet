#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>

// Live Thunder Force V (Sega Saturn, T-1811G) game state read from High Work RAM
// (0x06000000, big-endian) every frame for M2 ShotTriggers-style functional side gadgets.
//
// Verified RAM offsets (Stage 1 "No Blue" live dumps + GAME.BIN HUD renderer at 0x06039F5C):
//   0x0608BE0C (u32): Current stage number (1..7)
//   0x0608BE18 (u32): Stage section / phase (0=normal, >=3=boss encounter)
//   0x0608BE1C (u32): Player score
//   0x0608BE20 (u32): Hi-score / extend threshold (default 6,000,000)
//   0x0608BE24 (u32): Stage frame counter (60 Hz)
//   0x060C57DC (u16): HUD lives ("LEFT"), 0xFFFF when not in gameplay
//   0x060C57DE (u16): Active weapon level (0=Normal, 1+=Over Weapon / Powered)
//   0x060C57E0 (u16): Active weapon index (0=Twin Shot, 1=Back Shot, 2=Wave, 3=Free Range, 4=Hunter)
//   0x060BCF36 (u16): Ship speed velocity step (~0x47=25%, 0x60=50%, 0x79=75%, 0x92=100%)
//   0x060C57FC (u16): CRAW / Over Weapon pod mirror
//   0x060BCF1E (u16): CRAW / power-up state
struct GameTelemetry {
    static constexpr int kHistLen = 32;

    bool valid = false;
    int lives = 3;                  // 0..9
    int weapon = 0;                 // 0..4 (Twin, Back, Wave, Free Range, Hunter)
    int weapon_level = 0;           // 0..3
    uint8_t weapon_mask = 0x03;     // bitmask of owned weapons (Twin + Back always available)
    int speed = 2;                  // 0..3 (25%, 50%, 75%, 100%)
    int craw = 0;                   // 0..3 active CRAW satellite units
    bool overweapon_active = false; // Over Weapon firing / surge active
    float overweapon_energy = 0.0f; // 0..1 reactor energy level
    bool boss_warning = false;      // threat / boss / critical alert
    bool boss_phase = false;        // true when stage_phase indicates boss fight
    uint32_t score = 0;
    uint32_t hi_score = 6000000;
    uint32_t score_delta_sec = 0;   // recent score/sec combat rate
    uint32_t stage = 1;
    uint32_t stage_phase = 0;
    uint32_t stage_frames = 0;
    float weapon_flare = 0.0f;      // 0..1 flash on weapon switch or score surge
    float hit_flare = 0.0f;         // 0..1 red alert flash when losing a life
    float score_hist[kHistLen] = {}; // 0..1 normalized recent score-rate sparkline (oldest..newest)
    uint16_t pad_bits = 0xFFFF;     // Saturn standard pad word (active low) for live M2 input gadget
};

class TelemetryReader {
public:
    static constexpr uint32_t kStage       = 0x08BE0C;
    static constexpr uint32_t kStagePhase  = 0x08BE18;
    static constexpr uint32_t kScore       = 0x08BE1C;
    static constexpr uint32_t kHiScore     = 0x08BE20;
    static constexpr uint32_t kStageFrames = 0x08BE24;
    static constexpr uint32_t kHudLives    = 0x0C57DC;
    static constexpr uint32_t kHudWepLv    = 0x0C57DE;
    static constexpr uint32_t kHudWeapon   = 0x0C57E0;
    static constexpr uint32_t kHudCraw     = 0x0C57FC;
    static constexpr uint32_t kCrawState   = 0x0BCF1E;
    static constexpr uint32_t kShipSpeed   = 0x0BCF36;

    static uint16_t rd16(const uint8_t* p, uint32_t off) {
        return (uint16_t)((uint16_t)p[off] << 8 | p[off + 1]);
    }
    static uint32_t rd32(const uint8_t* p, uint32_t off) {
        return ((uint32_t)p[off] << 24) | ((uint32_t)p[off + 1] << 16) |
               ((uint32_t)p[off + 2] << 8) | p[off + 3];
    }

    void update(const uint8_t* wram_hi, GameTelemetry& t, uint16_t pad_word = 0xFFFF) {
        GameTelemetry n;
        n.pad_bits = pad_word;
        const uint16_t lives_raw = rd16(wram_hi, kHudLives);
        const uint16_t wep_raw   = rd16(wram_hi, kHudWeapon);
        const uint16_t lv_raw    = rd16(wram_hi, kHudWepLv);
        const uint16_t spd_vel   = rd16(wram_hi, kShipSpeed);
        const uint32_t stage_raw = rd32(wram_hi, kStage);
        const uint32_t phase_raw = rd32(wram_hi, kStagePhase);
        const uint32_t score_raw = rd32(wram_hi, kScore);
        const uint32_t hisc_raw  = rd32(wram_hi, kHiScore);
        const uint32_t sframes   = rd32(wram_hi, kStageFrames);
        const uint16_t craw_raw  = rd16(wram_hi, kCrawState);
        const uint16_t hcraw_raw = rd16(wram_hi, kHudCraw);

        // Active gameplay check: HUD lives/weapon initialized (not 0xFFFF) and stage in 1..7.
        const bool in_stage = (lives_raw <= 20) && (wep_raw <= 6) && (stage_raw >= 1 && stage_raw <= 10) && (sframes > 0);
        n.valid = in_stage;
        if (in_stage) {
            n.lives = (int)lives_raw;
            n.weapon = (int)(wep_raw <= 4 ? wep_raw : (wep_raw % 5));
            n.weapon_level = (int)(lv_raw <= 3 ? lv_raw : 0);
            if (spd_vel >= 0x86) n.speed = 3;
            else if (spd_vel >= 0x6D) n.speed = 2;
            else if (spd_vel >= 0x54) n.speed = 1;
            else if (spd_vel > 0) n.speed = 0;
            else n.speed = 1;
            n.stage = stage_raw;
            n.stage_phase = phase_raw;
            n.score = score_raw;
            n.hi_score = std::max(score_raw, (hisc_raw >= 100000 && hisc_raw <= 99999999) ? hisc_raw : 6000000u);
            n.stage_frames = sframes;

            // Track weapons acquired/used during the run (Twin Shot & Back Shot always owned)
            owned_mask_ |= (uint8_t)(1u << n.weapon);
            n.weapon_mask = (uint8_t)(owned_mask_ | 0x03u);

            // CRAW units (0..3)
            int c = (int)(craw_raw & 0x03u);
            if (c == 0 && hcraw_raw <= 3) c = (int)hcraw_raw;
            if (n.weapon_level > 0 && c == 0) c = 1;
            n.craw = std::clamp(c, 0, 3);

            // Detect weapon switch, score surge (combat activity), or life loss
            uint32_t delta = 0;
            if (was_valid_) {
                if (n.weapon != prev_weapon_) weapon_flare_ = 1.0f;
                if (n.score > prev_score_) {
                    delta = n.score - prev_score_;
                    combat_energy_ = std::min(1.0f, combat_energy_ + (delta >= 5000 ? 0.35f : 0.14f));
                    if (delta >= 10000) weapon_flare_ = 0.85f;
                }
                if (n.lives < prev_lives_) hit_flare_ = 1.0f;
            } else {
                owned_mask_ = 0x03u | (uint8_t)(1u << n.weapon);
                n.weapon_mask = owned_mask_;
            }

            // Accumulate score sparkline (shift every 15 frames = 0.25 s)
            bucket_score_ += delta;
            if (++bucket_frames_ >= 15) {
                const uint32_t per_sec = bucket_score_ * 4u;
                last_rate_sec_ = per_sec;
                const float norm = std::min(1.0f, (float)per_sec / 40000.0f);
                std::memmove(hist_, hist_ + 1, (GameTelemetry::kHistLen - 1) * sizeof(float));
                hist_[GameTelemetry::kHistLen - 1] = norm;
                bucket_score_ = 0;
                bucket_frames_ = 0;
            }
            n.score_delta_sec = last_rate_sec_;
            std::memcpy(n.score_hist, hist_, sizeof hist_);

            combat_energy_ *= 0.985f;
            weapon_flare_  *= 0.92f;
            hit_flare_     *= 0.95f;

            n.overweapon_active = (n.weapon_level > 0) || (combat_energy_ > 0.65f);
            n.overweapon_energy = n.weapon_level > 0 ? 1.0f : (0.20f + 0.80f * combat_energy_);
            n.boss_phase = (phase_raw >= 3);
            n.boss_warning = n.boss_phase || (n.lives <= 1) || (hit_flare_ > 0.15f);
            n.weapon_flare = weapon_flare_;
            n.hit_flare = hit_flare_;

            prev_weapon_ = n.weapon;
            prev_score_ = n.score;
            prev_lives_ = n.lives;
        } else {
            combat_energy_ *= 0.95f;
            weapon_flare_  *= 0.90f;
            hit_flare_     *= 0.90f;
            std::memcpy(n.score_hist, hist_, sizeof hist_);
        }
        was_valid_ = in_stage;
        t = n;
    }

    void reset() {
        was_valid_ = false;
        owned_mask_ = 0x03;
        combat_energy_ = 0.0f;
        weapon_flare_ = 0.0f;
        hit_flare_ = 0.0f;
        bucket_score_ = 0;
        bucket_frames_ = 0;
        last_rate_sec_ = 0;
        std::memset(hist_, 0, sizeof hist_);
    }

private:
    bool was_valid_ = false;
    uint8_t owned_mask_ = 0x03;
    int prev_weapon_ = 0, prev_lives_ = 3;
    uint32_t prev_score_ = 0;
    uint32_t bucket_score_ = 0, bucket_frames_ = 0, last_rate_sec_ = 0;
    float combat_energy_ = 0.0f, weapon_flare_ = 0.0f, hit_flare_ = 0.0f;
    float hist_[GameTelemetry::kHistLen] = {};
};
