#pragma once
#include "sdl_compat.h"
#include <cstdint>
#include <string>
#include <vector>

struct SubtitleCue {
    int64_t start_ms = 0;
    int64_t end_ms = 0;
    std::string line1;
    std::string line2;
};

// Real-time subtitle engine for voiced FMVs and cutscenes.
// Loads external .srt files from subtitles/en/<NAME>.srt or subtitles/ja/<NAME>.srt
// and includes built-in English subtitles for the Japanese opening theme FMV.
class SubtitleEngine {
public:
    std::vector<std::string> search_dirs = {"subtitles", "."};

    // Update active file & playback time (milliseconds from start of current CD file).
    void update(const char* filename, int64_t time_ms, int text_lang, bool enabled);

    // Draw the active subtitle bar at the bottom of `dst` (game viewport).
    void render(SDL_Renderer* ren, const SDL_FRect& dst) const;

    const std::string& active_line1() const { return cur1_; }
    const std::string& active_line2() const { return cur2_; }

private:
    std::string loaded_key_;
    std::vector<SubtitleCue> cues_;
    std::string cur1_, cur2_;

    void load_for(const std::string& name, int text_lang);
    bool load_srt(const std::string& path);
    void load_builtin_opening(int text_lang);
};
