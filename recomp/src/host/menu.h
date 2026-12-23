#pragma once
#include "sdl_compat.h"
#include "settings.h"

struct MenuAction {
    bool close_menu = false;
    bool quit_app = false;
    bool toggle_fullscreen = false;
    bool video_changed = false;     // renderer must rebuild (scale, HD textures)
    bool machine_changed = false;   // CD speed, audio/text language, CD-DA replacement changed
};

// Tabbed in-game menu: [ VIDEO ] [ AUDIO ] [ BEZEL ] [ INPUT ] [ SYSTEM ]
class MenuUI {
public:
    static constexpr int kNumTabs = 5;
    static constexpr int kInputTab = 3;
    int tab = 0;
    int sel = 0;                    // -1 = tab bar focused
    int capture = -1;               // INPUT tab: Saturn button waiting for a key or pad input

    void open() { sel = 0; capture = -1; }
    void next_tab();
    void prev_tab();
    MenuAction handle_key(SDL_Keycode k, Settings& st);
    MenuAction handle_tap(float nx, float ny, int ow, int oh, Settings& st);
    void render(SDL_Renderer* ren, int ow, int oh, const Settings& st, const char* version) const;

private:
    int item_count(int t) const;
};
