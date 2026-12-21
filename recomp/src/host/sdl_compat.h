// SDL3 <-> SDL2 compatibility for the host. The host is written against the SDL3 API; with -DRG_SDL2 (handhelds whose
// firmware ships a working libSDL2 for the GPU, e.g. Knulli/muOS on Mali, where SDL3 has no usable video driver) this
// header maps the few differing calls onto SDL2 (>= 2.0.12; SDL_RenderSetVSync from 2.0.18 is looked up at run time). Without RG_SDL2 it only includes SDL3.
#pragma once
#ifndef RG_SDL2
#include <SDL3/SDL.h>
#ifdef RG_SDL_MAIN
#include <SDL3/SDL_main.h>
#endif
#define RG_EV_PAD_WHICH(e)      ((e).gdevice.which)
#define RG_EV_BTN(e)            ((e).gbutton.button)
#define RG_EV_BTN_WHICH(e)      ((e).gbutton.which)
#define RG_EV_KEY(e)            ((e).key.key)
#define RG_EV_SCANCODE(e)       ((e).key.scancode)
#define RG_EV_AXIS(e)           ((e).gaxis.axis)
#define RG_EV_AXIS_VALUE(e)     ((e).gaxis.value)
#define RG_WINDOW_FULLSCREEN    SDL_WINDOW_FULLSCREEN
static inline SDL_AudioStream* rg_audio_open(int hz) {
    SDL_AudioSpec spec{SDL_AUDIO_S16, 2, hz};
    SDL_AudioStream* s = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    if (s) SDL_ResumeAudioStreamDevice(s);
    return s;
}
// Menu / pause: stop the device so the queued audio is kept instead of playing out and underrunning.
static inline void rg_audio_pause(SDL_AudioStream* s, bool pause) {
    if (pause) SDL_PauseAudioStreamDevice(s); else SDL_ResumeAudioStreamDevice(s);
}
// Synthetic events for --events test scripts.
static inline SDL_Event rg_key_event(SDL_Scancode sc, bool down) {
    SDL_Event e{};
    e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key.scancode = sc;
    e.key.key = SDL_GetKeyFromScancode(sc, SDL_KMOD_NONE, false);
    e.key.down = down;
    return e;
}
static inline SDL_Event rg_pad_event(int button, bool down) {
    SDL_Event e{};
    e.type = down ? SDL_EVENT_GAMEPAD_BUTTON_DOWN : SDL_EVENT_GAMEPAD_BUTTON_UP;
    e.gbutton.button = (Uint8)button;
    e.gbutton.down = down;
    return e;
}
// Drop the queued audio (after loading a save state).
static inline void rg_audio_clear(SDL_AudioStream* s) { SDL_ClearAudioStream(s); }
#else
#include <SDL.h>
#ifdef RG_SDL_MAIN
#include <SDL_main.h>
#endif
#include <cstdarg>
#ifndef __SWITCH__
#include <dlfcn.h>
#endif
#include <cstdio>
#include <chrono>
#include <cstring>
#include <thread>
#include <vector>
#include "rg_font8x8.h"

#define RG_EV_PAD_WHICH(e)      ((e).cdevice.which)
#define RG_EV_BTN(e)            ((e).cbutton.button)
#define RG_EV_BTN_WHICH(e)      ((e).cbutton.which)
#define RG_EV_KEY(e)            ((e).key.keysym.sym)
#define RG_EV_SCANCODE(e)       ((e).key.keysym.scancode)
#define RG_EV_AXIS(e)           ((e).caxis.axis)
#define RG_EV_AXIS_VALUE(e)     ((e).caxis.value)
#define SDL_EVENT_GAMEPAD_AXIS_MOTION SDL_CONTROLLERAXISMOTION
#define RG_WINDOW_FULLSCREEN    SDL_WINDOW_FULLSCREEN_DESKTOP
#define SDL_SCANCODE_COUNT      SDL_NUM_SCANCODES

// ---- types / constants -------------------------------------------------------------------------------------------
typedef SDL_GameController SDL_Gamepad;
typedef SDL_GameControllerButton SDL_GamepadButton;
typedef SDL_GameControllerAxis SDL_GamepadAxis;
#define SDL_INIT_GAMEPAD SDL_INIT_GAMECONTROLLER
#define SDL_EVENT_QUIT SDL_QUIT
#define SDL_EVENT_GAMEPAD_ADDED SDL_CONTROLLERDEVICEADDED
#define SDL_EVENT_GAMEPAD_REMOVED SDL_CONTROLLERDEVICEREMOVED
#define SDL_EVENT_GAMEPAD_BUTTON_DOWN SDL_CONTROLLERBUTTONDOWN
#define SDL_EVENT_GAMEPAD_BUTTON_UP SDL_CONTROLLERBUTTONUP
#define SDL_EVENT_KEY_DOWN SDL_KEYDOWN
#ifndef SDL_EVENT_KEY_UP
#define SDL_EVENT_KEY_UP SDL_KEYUP
#endif
#define SDL_GAMEPAD_BUTTON_SOUTH SDL_CONTROLLER_BUTTON_A
#define SDL_GAMEPAD_BUTTON_EAST SDL_CONTROLLER_BUTTON_B
#define SDL_GAMEPAD_BUTTON_WEST SDL_CONTROLLER_BUTTON_X
#define SDL_GAMEPAD_BUTTON_NORTH SDL_CONTROLLER_BUTTON_Y
#define SDL_GAMEPAD_BUTTON_BACK SDL_CONTROLLER_BUTTON_BACK
#define SDL_GAMEPAD_BUTTON_START SDL_CONTROLLER_BUTTON_START
#define SDL_GAMEPAD_BUTTON_GUIDE SDL_CONTROLLER_BUTTON_GUIDE
#define SDL_GAMEPAD_BUTTON_DPAD_UP SDL_CONTROLLER_BUTTON_DPAD_UP
#define SDL_GAMEPAD_BUTTON_DPAD_DOWN SDL_CONTROLLER_BUTTON_DPAD_DOWN
#define SDL_GAMEPAD_BUTTON_DPAD_LEFT SDL_CONTROLLER_BUTTON_DPAD_LEFT
#define SDL_GAMEPAD_BUTTON_DPAD_RIGHT SDL_CONTROLLER_BUTTON_DPAD_RIGHT
#define SDL_GAMEPAD_BUTTON_LEFT_SHOULDER SDL_CONTROLLER_BUTTON_LEFTSHOULDER
#define SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER SDL_CONTROLLER_BUTTON_RIGHTSHOULDER
#define SDL_GAMEPAD_AXIS_LEFTX SDL_CONTROLLER_AXIS_LEFTX
#define SDL_GAMEPAD_AXIS_LEFTY SDL_CONTROLLER_AXIS_LEFTY
#ifndef SDL_GAMEPAD_AXIS_LEFT_TRIGGER
#define SDL_GAMEPAD_AXIS_LEFT_TRIGGER SDL_CONTROLLER_AXIS_TRIGGERLEFT
#define SDL_GAMEPAD_AXIS_RIGHT_TRIGGER SDL_CONTROLLER_AXIS_TRIGGERRIGHT
#endif
#define SDL_GAMEPAD_BUTTON_LEFT_STICK SDL_CONTROLLER_BUTTON_LEFTSTICK
#define SDL_GAMEPAD_BUTTON_RIGHT_STICK SDL_CONTROLLER_BUTTON_RIGHTSTICK
#define SDL_SCALEMODE_NEAREST SDL_ScaleModeNearest
#define SDL_SCALEMODE_LINEAR SDL_ScaleModeLinear
#define SDLK_P SDLK_p
#define SDLK_Q SDLK_q
#define SDLK_E SDLK_e
#ifndef SDL_clamp
#define SDL_clamp(x, a, b) (((x) < (a)) ? (a) : (((x) > (b)) ? (b) : (x)))
#endif

// ---- functions with the same name but a different signature: wrap first, then redirect ----------------------------
static inline SDL_Window* rg_create_window(const char* title, int w, int h, Uint32 flags) {
    return SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h, flags);
}
// SDL_RenderSetVSync only exists from SDL 2.0.18; old firmwares (ArkOS: 2.0.14) lack it, so it is resolved at run time and,
// when missing, the renderer is created with vsync on (the handheld profile always runs with vsync).
typedef int (*rg_vsync_fn)(SDL_Renderer*, int);
static inline rg_vsync_fn rg_vsync_ptr(void) {
#ifdef __SWITCH__
    return SDL_RenderSetVSync;
#else
    static const rg_vsync_fn f = (rg_vsync_fn)dlsym(RTLD_DEFAULT, "SDL_RenderSetVSync");
    return f;
#endif
}
static inline int rg_set_vsync(SDL_Renderer* r, int on) {
    if (rg_vsync_fn f = rg_vsync_ptr()) return f(r, on);
    return on ? 0 : -1;                                  // fixed at creation: on
}
static inline SDL_Renderer* rg_create_renderer(SDL_Window* win, const char* name) {
    int idx = -1;
    Uint32 flags = SDL_RENDERER_ACCELERATED;
    if (name) {
        const int n = SDL_GetNumRenderDrivers();
        for (int i = 0; i < n; i++) {
            SDL_RendererInfo info;
            if (SDL_GetRenderDriverInfo(i, &info) == 0 && !std::strcmp(info.name, name)) idx = i;
        }
        if (idx < 0) { SDL_SetError("render driver '%s' not available", name); return nullptr; }
        flags = std::strcmp(name, "software") == 0 ? SDL_RENDERER_SOFTWARE : 0;
    }
    if (!rg_vsync_ptr()) flags |= SDL_RENDERER_PRESENTVSYNC;
    return SDL_CreateRenderer(win, idx, flags);
}
static inline int rg_set_fullscreen(SDL_Window* w, bool on) { return SDL_SetWindowFullscreen(w, on ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0); }
static inline SDL_Surface* rg_read_pixels(SDL_Renderer* r) {
    int w = 0, h = 0;
    SDL_GetRendererOutputSize(r, &w, &h);
    SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
    if (s && SDL_RenderReadPixels(r, nullptr, SDL_PIXELFORMAT_ARGB8888, s->pixels, s->pitch) != 0) { SDL_FreeSurface(s); s = nullptr; }
    return s;
}
#define SDL_CreateWindow(t, w, h, f) rg_create_window(t, w, h, f)
#define SDL_CreateRenderer(w, n) rg_create_renderer(w, n)
#define SDL_SetWindowFullscreen(w, on) rg_set_fullscreen(w, on)
#define SDL_RenderReadPixels(r, rect) rg_read_pixels(r)
#define SDL_Init(f) (SDL_Init(f) == 0)
#define SDL_RenderFillRect SDL_RenderFillRectF
#define SDL_RenderLine SDL_RenderDrawLineF
#define SDL_DestroySurface SDL_FreeSurface
#define SDL_GetCurrentRenderOutputSize SDL_GetRendererOutputSize
#define SDL_SetRenderVSync(r, v) rg_set_vsync(r, v)

// ---- functions that only exist in SDL3 ---------------------------------------------------------------------------
static inline Uint64 SDL_GetTicksNS(void) {
    static const Uint64 f = SDL_GetPerformanceFrequency();
    const Uint64 c = SDL_GetPerformanceCounter();
    return (Uint64)((double)c * 1e9 / (double)f);
}
static inline void SDL_DelayNS(Uint64 ns) { std::this_thread::sleep_for(std::chrono::nanoseconds(ns)); }
static inline int SDL_GetNumRenderDriversCompat(void) { return SDL_GetNumRenderDrivers(); }
static inline const char* SDL_GetRenderDriver(int i) {
    static char names[16][32];
    SDL_RendererInfo info;
    if (i < 0 || i >= 16 || SDL_GetRenderDriverInfo(i, &info) != 0) return nullptr;
    std::snprintf(names[i], sizeof names[i], "%s", info.name);
    return names[i];
}
static inline const char* SDL_GetRendererName(SDL_Renderer* r) {
    static char name[32];
    SDL_RendererInfo info;
    if (SDL_GetRendererInfo(r, &info) != 0) return nullptr;
    std::snprintf(name, sizeof name, "%s", info.name);
    return name;
}
static inline int SDL_SetRenderScale(SDL_Renderer* r, float x, float y) { return SDL_RenderSetScale(r, x, y); }
static inline int SDL_RenderTexture(SDL_Renderer* r, SDL_Texture* t, const SDL_FRect* src, const SDL_FRect* dst) {
    if (src) {
        SDL_Rect sr{(int)src->x, (int)src->y, (int)src->w, (int)src->h};
        return SDL_RenderCopyF(r, t, &sr, dst);
    }
    return SDL_RenderCopyF(r, t, nullptr, dst);
}
static inline void SDL_RenderDebugText(SDL_Renderer* r, float x, float y, const char* s) {
    static std::vector<SDL_FRect> rects;
    rects.clear();
    for (; *s; s++, x += 8.0f) {
        const unsigned char* g = rg_font8x8 + (size_t)(unsigned char)*s * 8;
        for (int row = 0; row < 8; row++)
            for (int col = 0; col < 8; col++)
                if (g[row] & (1 << col)) rects.push_back(SDL_FRect{x + (float)col, y + (float)row, 1.0f, 1.0f});
    }
    if (!rects.empty()) SDL_RenderFillRectsF(r, rects.data(), (int)rects.size());
}
static inline void SDL_RenderDebugTextFormat(SDL_Renderer* r, float x, float y, const char* fmt, ...) {
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    SDL_RenderDebugText(r, x, y, buf);
}
static inline SDL_JoystickID SDL_GetGamepadID(SDL_Gamepad* g) { return SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(g)); }
static inline SDL_Gamepad* SDL_OpenGamepad(int index) { return SDL_GameControllerOpen(index); }
static inline void SDL_CloseGamepad(SDL_Gamepad* g) { SDL_GameControllerClose(g); }
static inline const char* SDL_GetGamepadName(SDL_Gamepad* g) { return SDL_GameControllerName(g); }
static inline Uint8 SDL_GetGamepadButton(SDL_Gamepad* g, SDL_GamepadButton b) { return SDL_GameControllerGetButton(g, b); }
static inline Sint16 SDL_GetGamepadAxis(SDL_Gamepad* g, SDL_GamepadAxis a) { return SDL_GameControllerGetAxis(g, a); }

// ---- audio: SDL2 has no rate-adjustable device stream, so queue linearly resampled S16 stereo ----------------------
struct RgAudio {
    SDL_AudioDeviceID dev = 0;
    double ratio = 1.0, pos = 0.0;
    int16_t prev[2] = {0, 0};
    std::vector<int16_t> buf;
};
#define SDL_AudioStream RgAudio
static inline RgAudio* rg_audio_open(int hz) {
    SDL_AudioSpec want, have;
    SDL_zero(want);
    want.freq = hz; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 512;
    const SDL_AudioDeviceID dev = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
    if (!dev) return nullptr;
    RgAudio* a = new RgAudio;
    a->dev = dev;
    a->buf.reserve(4096);
    SDL_PauseAudioDevice(dev, 0);
    return a;
}
static inline int SDL_GetAudioStreamQueued(RgAudio* a) { return (int)SDL_GetQueuedAudioSize(a->dev); }
static inline void rg_audio_pause(RgAudio* a, bool pause) { SDL_PauseAudioDevice(a->dev, pause ? 1 : 0); }
static inline void rg_audio_clear(RgAudio* a) {
    SDL_ClearQueuedAudio(a->dev);
    a->pos = 0.0;
    a->prev[0] = a->prev[1] = 0;
}
static inline SDL_Event rg_key_event(SDL_Scancode sc, bool down) {
    SDL_Event e{};
    e.type = down ? SDL_KEYDOWN : SDL_KEYUP;
    e.key.keysym.scancode = sc;
    e.key.keysym.sym = SDL_GetKeyFromScancode(sc);
    e.key.state = down ? SDL_PRESSED : SDL_RELEASED;
    return e;
}
static inline SDL_Event rg_pad_event(int button, bool down) {
    SDL_Event e{};
    e.type = down ? SDL_CONTROLLERBUTTONDOWN : SDL_CONTROLLERBUTTONUP;
    e.cbutton.button = (Uint8)button;
    e.cbutton.state = down ? SDL_PRESSED : SDL_RELEASED;
    return e;
}
static inline void SDL_SetAudioStreamFrequencyRatio(RgAudio* a, float r) {
    if (r < 0.70f) r = 0.70f;
    else if (r > 1.20f) r = 1.20f;
    a->ratio = (double)r;
}
static inline void SDL_PutAudioStreamData(RgAudio* a, const void* data, int bytes) {
    const int16_t* in = (const int16_t*)data;
    const int frames = bytes / 4;
    if (frames <= 0) return;
    const double ratio = a->ratio;
    // Fast exact 1:1 bypass when ratio is unity and fractional phase is zero
    if (ratio == 1.0 && a->pos == 0.0) {
        a->prev[0] = in[(size_t)(frames - 1) * 2];
        a->prev[1] = in[(size_t)(frames - 1) * 2 + 1];
        SDL_QueueAudio(a->dev, data, (Uint32)(frames * 4));
        return;
    }
    const size_t est = (size_t)((double)frames / ratio) + 8;
    a->buf.resize(est * 2);
    int16_t* dst = a->buf.data();
    size_t out_n = 0;
    const int16_t p0 = a->prev[0], p1 = a->prev[1];
    double pos = a->pos;
    while (pos < (double)frames) {   // ratio > 1 consumes input faster = plays faster (same meaning as SDL3)
        const int i = (int)pos;
        const float f = (float)(pos - (double)i);
        float l0, r0, l1, r1;
        if (i == 0) {
            l0 = (float)p0; r0 = (float)p1;
            l1 = (float)in[0]; r1 = (float)in[1];
        } else {
            const size_t idx0 = (size_t)(i - 1) * 2;
            l0 = (float)in[idx0]; r0 = (float)in[idx0 + 1];
            if (i < frames) {
                l1 = (float)in[idx0 + 2]; r1 = (float)in[idx0 + 3];
            } else {
                l1 = l0; r1 = r0;
            }
        }
        if (out_n >= est) {
            a->buf.resize((out_n + 64) * 2);
            dst = a->buf.data();
        }
        dst[out_n * 2 + 0] = (int16_t)(l0 + (l1 - l0) * f);
        dst[out_n * 2 + 1] = (int16_t)(r0 + (r1 - r0) * f);
        out_n++;
        pos += ratio;
    }
    a->pos = pos - (double)frames;
    a->prev[0] = in[(size_t)(frames - 1) * 2];
    a->prev[1] = in[(size_t)(frames - 1) * 2 + 1];
    if (out_n > 0) SDL_QueueAudio(a->dev, dst, (Uint32)(out_n * 4));
}
static inline void SDL_DestroyAudioStream(RgAudio* a) { SDL_CloseAudioDevice(a->dev); delete a; }
#endif
