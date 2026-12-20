#pragma once
// Saturn pad buttons and what drives them: one keyboard key and one gamepad input each,
// set in the INPUT tab of the menu and kept in settings.ini as key_<name>=<SDL scancode name>
// and pad_<name>=<gamepad input name>. The left stick always drives the D-pad as well.
#include <cstdint>
#include <cstring>

enum SatButton { SB_UP, SB_DOWN, SB_LEFT, SB_RIGHT, SB_START, SB_A, SB_B, SB_C, SB_X, SB_Y, SB_Z, SB_L, SB_R, SB_COUNT };

struct SatButtonInfo {
    const char* name;       // settings.ini key suffix
    const char* label;      // shown in the menu
    uint16_t bit;           // Saturn standard pad bit (active low on the wire)
    const char* key;        // default keyboard key (SDL scancode name)
    const char* pad;        // default gamepad input
};

inline const SatButtonInfo kSatButtons[SB_COUNT] = {
    {"up", "Up", 0x1000, "Up", "up"},
    {"down", "Down", 0x2000, "Down", "down"},
    {"left", "Left", 0x4000, "Left", "left"},
    {"right", "Right", 0x8000, "Right", "right"},
    {"start", "Start", 0x0800, "Return", "start"},
    {"a", "A", 0x0400, "Z", "south"},
    {"b", "B", 0x0100, "X", "east"},
    {"c", "C", 0x0200, "C", "r1"},
    {"x", "X", 0x0040, "A", "west"},
    {"y", "Y", 0x0020, "S", "north"},
    {"z", "Z", 0x0010, "D", "l1"},
    {"l", "L", 0x0008, "Q", "l2"},
    {"r", "R", 0x0080, "W", "r2"},
};

// Gamepad inputs by number: 0..14 are SDL gamepad buttons (same order in SDL2 and SDL3),
// kPadL2 / kPadR2 the analogue triggers, kPadNone unbound.
constexpr int kPadL2 = 100, kPadR2 = 101, kPadNone = -1;

inline const char* const kPadNames[15] = {"south", "east", "west", "north", "back", "guide", "start",
                                          "lstick", "rstick", "l1", "r1", "up", "down", "left", "right"};

inline const char* pad_input_name(int p) {
    if (p >= 0 && p < 15) return kPadNames[p];
    if (p == kPadL2) return "l2";
    if (p == kPadR2) return "r2";
    return "none";
}

inline int pad_input_from_name(const char* s) {
    for (int i = 0; i < 15; i++) if (!std::strcmp(s, kPadNames[i])) return i;
    if (!std::strcmp(s, "l2")) return kPadL2;
    if (!std::strcmp(s, "r2")) return kPadR2;
    return kPadNone;
}
