// Nintendo Switch Vulkan presenter using Turbo Switch Vulkan (Mesa 26.2.3 NVK / libvulkan.a)
// over libnx NWindow (VK_NN_vi_surface). Hardware-scales Saturn/UI frames on Tegra X1 GM20B.
#pragma once
#if defined(__SWITCH__) && defined(FH_SWITCH_VULKAN)

#include <cstdint>
#include "sdl_compat.h"

class SwitchVkPresenter {
public:
    SwitchVkPresenter() = default;
    ~SwitchVkPresenter();

    SwitchVkPresenter(const SwitchVkPresenter&) = delete;
    SwitchVkPresenter& operator=(const SwitchVkPresenter&) = delete;

    // Initializes Turbo Switch Vulkan instance, VI surface, device and swapchain.
    // Returns false if Vulkan cannot be initialized (caller should fall back to SDL2).
    bool init(bool immediate_present = false);
    void shutdown();

    bool active() const { return active_; }
    int output_width() const { return out_w_; }
    int output_height() const { return out_h_; }

    // Presents a 32-bit pixel buffer to the Switch swapchain using GPU vkCmdBlitImage.
    // If is_xrgb is true, input pixels are 0x00RRGGBB (VDP2 native) and swizzled to RGBA8.
    // If is_xrgb is false, input pixels are already RGBA8 / SDL_PIXELFORMAT_ABGR8888.
    void present(const uint32_t* pixels, int src_w, int src_h, int src_pitch_px,
                 bool is_xrgb, const SDL_FRect& dst_rect, bool linear);

private:
    struct Impl;
    Impl* impl_ = nullptr;
    bool active_ = false;
    int out_w_ = 1280;
    int out_h_ = 720;
};

#endif
