#include "subtitles.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>

namespace fs = std::filesystem;

static std::string basename_upper(const char* path) {
    if (!path || !*path) return {};
    std::string s(path);
    const size_t slash = s.find_last_of("/\\");
    if (slash != std::string::npos) s = s.substr(slash + 1);
    const size_t semi = s.find(';');
    if (semi != std::string::npos) s.resize(semi);
    for (char& c : s) c = (char)std::toupper((unsigned char)c);
    return s;
}

static std::string strip_ext(const std::string& s) {
    const size_t dot = s.find_last_of('.');
    return dot == std::string::npos ? s : s.substr(0, dot);
}

static int64_t parse_srt_time(const char* p) {
    int h = 0, m = 0, s = 0, ms = 0;
    if (std::sscanf(p, "%d:%d:%d,%d", &h, &m, &s, &ms) == 4 ||
        std::sscanf(p, "%d:%d:%d.%d", &h, &m, &s, &ms) == 4) {
        return (((int64_t)h * 60 + m) * 60 + s) * 1000 + ms;
    }
    return -1;
}

bool SubtitleEngine::load_srt(const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "r");
    if (!f) return false;
    cues_.clear();
    char line[512];
    SubtitleCue cue;
    bool in_cue = false;
    auto flush = [&]() {
        if (in_cue && (!cue.line1.empty() || !cue.line2.empty())) cues_.push_back(cue);
        cue = SubtitleCue{};
        in_cue = false;
    };
    while (std::fgets(line, sizeof line, f)) {
        line[std::strcspn(line, "\r\n")] = 0;
        if (line[0] == '\0') { flush(); continue; }
        const char* arrow = std::strstr(line, "-->");
        if (arrow) {
            flush();
            cue.start_ms = parse_srt_time(line);
            const char* rhs = arrow + 3;
            while (*rhs == ' ') rhs++;
            cue.end_ms = parse_srt_time(rhs);
            in_cue = (cue.start_ms >= 0 && cue.end_ms > cue.start_ms);
            continue;
        }
        if (!in_cue) continue;
        if (cue.line1.empty()) cue.line1 = line;
        else if (cue.line2.empty()) cue.line2 = line;
    }
    flush();
    std::fclose(f);
    return !cues_.empty();
}

void SubtitleEngine::load_builtin_opening(int text_lang) {
    cues_.clear();
    if (text_lang != 0) return;  // English subtitles by default
    // English translation of the opening theme "Yuzurenai Negai" (Unyielding Wish)
    // played during the intro Cinepak movie (OPENING.CPK / OP.CPK / GAME_00.CPK).
    cues_ = {
        { 5000, 10500, "An unyielding wish held close to my heart,", "I want to keep gazing straight ahead" },
        { 11000, 16500, "Because I cannot stop moving forward,", "I will break through the trembling sky" },
        { 17000, 23000, "Even when the wind blows fierce and cold,", "the light of Cephiro calls out to us" },
        { 23500, 29500, "With courage, friendship, and a steadfast heart,", "we will protect this world together" },
        { 30000, 36500, "Beyond the tears and endless trials,", "a brand-new tomorrow is waiting" },
        { 37000, 44000, "Magic Knights of Legend, awaken!", "" },
    };
}

void SubtitleEngine::load_for(const std::string& name, int text_lang) {
    cues_.clear();
    if (name.empty()) return;
    const char* lang_dir = text_lang == 0 ? "en" : "ja";
    const std::string stem = strip_ext(name);
    std::string stem_lo = stem;
    for (char& c : stem_lo) c = (char)std::tolower((unsigned char)c);

    std::error_code ec;
    for (const std::string& d : search_dirs) {
        for (const std::string& cand : {
                 (fs::path(d) / lang_dir / (stem + ".srt")).string(),
                 (fs::path(d) / lang_dir / (stem_lo + ".srt")).string(),
                 (fs::path(d) / (stem + ".srt")).string(),
                 (fs::path(d) / (stem_lo + ".srt")).string(),
             }) {
            if (fs::is_regular_file(cand, ec) && load_srt(cand)) return;
        }
    }
    if (name.find("OP") != std::string::npos || name.find("OPEN") != std::string::npos ||
        name == "GAME_00.CPK" || name == "TITLE.CPK") {
        load_builtin_opening(text_lang);
    }
}

void SubtitleEngine::update(const char* filename, int64_t time_ms, int text_lang, bool enabled) {
    cur1_.clear();
    cur2_.clear();
    if (!enabled || !filename || !*filename) return;
    const std::string name = basename_upper(filename);
    const std::string key = std::to_string(text_lang) + ":" + name;
    if (key != loaded_key_) {
        loaded_key_ = key;
        load_for(name, text_lang);
    }
    for (const SubtitleCue& c : cues_) {
        if (time_ms >= c.start_ms && time_ms <= c.end_ms) {
            cur1_ = c.line1;
            cur2_ = c.line2;
            break;
        }
    }
}

void SubtitleEngine::render(SDL_Renderer* ren, const SDL_FRect& dst) const {
    if (cur1_.empty() && cur2_.empty()) return;
    const int k = std::max(1, (int)(dst.h / 240.0f));
    const float fk = (float)k;
    const int lines = cur2_.empty() ? 1 : 2;
    const size_t max_chars = std::max(cur1_.size(), cur2_.size());
    const float box_w = std::min(dst.w - 16.0f, (float)max_chars * 8.0f * fk + 24.0f);
    const float line_h = 11.0f * fk;
    const float box_h = (float)lines * line_h + 10.0f * fk;
    const float bx = dst.x + (dst.w - box_w) * 0.5f;
    const float by = dst.y + dst.h - box_h - 10.0f * fk;

    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 185);
    SDL_FRect bg{bx, by, box_w, box_h};
    SDL_RenderFillRect(ren, &bg);

    SDL_SetRenderScale(ren, fk, fk);
    SDL_SetRenderDrawColor(ren, 255, 255, 240, 255);
    auto draw_centered = [&](const std::string& s, float y) {
        if (s.empty()) return;
        const float tw = (float)s.size() * 8.0f;
        const float tx = (dst.x + dst.w * 0.5f) / fk - tw * 0.5f;
        SDL_RenderDebugText(ren, tx, y / fk, s.c_str());
    };
    draw_centered(cur1_, by + 5.0f * fk);
    if (!cur2_.empty()) draw_centered(cur2_, by + 5.0f * fk + line_h);
    SDL_SetRenderScale(ren, 1.0f, 1.0f);
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
}
