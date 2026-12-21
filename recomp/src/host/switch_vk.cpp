// Nintendo Switch Vulkan presenter backed by Turbo Switch Vulkan (Mesa 26.2.3 NVK).
#if defined(__SWITCH__) && defined(FH_SWITCH_VULKAN)

#include "switch_vk.h"

#include <switch.h>
#define VK_USE_PLATFORM_VI_NN 1
#include <vulkan/vulkan.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

constexpr uint32_t kFramesInFlight = 2;
constexpr uint32_t kMaxUploadW = 1280;
constexpr uint32_t kMaxUploadH = 720;
constexpr VkDeviceSize kStagingBytes = (VkDeviceSize)kMaxUploadW * kMaxUploadH * 4;

uint32_t find_mem_type(const VkPhysicalDeviceMemoryProperties& mp, uint32_t type_bits, VkMemoryPropertyFlags req) {
    for (uint32_t i = 0; i < mp.memoryTypeCount; i++) {
        if ((type_bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & req) == req) return i;
    }
    return UINT32_MAX;
}

void cmd_barrier_image(VkCommandBuffer cmd, VkImage img, VkImageLayout old_l, VkImageLayout new_l,
                       VkAccessFlags src_acc, VkAccessFlags dst_acc,
                       VkPipelineStageFlags src_stg, VkPipelineStageFlags dst_stg) {
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.oldLayout = old_l;
    b.newLayout = new_l;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    b.srcAccessMask = src_acc;
    b.dstAccessMask = dst_acc;
    vkCmdPipelineBarrier(cmd, src_stg, dst_stg, 0, 0, nullptr, 0, nullptr, 1, &b);
}

}  // namespace

struct SwitchVkPresenter::Impl {
    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice pdev = VK_NULL_HANDLE;
    VkPhysicalDeviceMemoryProperties mem_props{};
    VkDevice dev = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    uint32_t qfam = 0;
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    VkExtent2D extent{1280, 720};
    bool immediate = false;

    std::vector<VkImage> sw_imgs;

    VkCommandPool pool = VK_NULL_HANDLE;
    VkCommandBuffer cmds[kFramesInFlight]{};
    VkFence fences[kFramesInFlight]{};
    VkSemaphore sem_acq[kFramesInFlight]{};
    VkSemaphore sem_ren[kFramesInFlight]{};
    uint32_t frame_idx = 0;

    // Persistent upload resources (staging buffer + device-local RGBA8 source image)
    VkBuffer staging_buf = VK_NULL_HANDLE;
    VkDeviceMemory staging_mem = VK_NULL_HANDLE;
    uint32_t* staging_ptr = nullptr;

    VkImage upload_img = VK_NULL_HANDLE;
    VkDeviceMemory upload_mem = VK_NULL_HANDLE;
    int upload_w = 0;
    int upload_h = 0;

    bool create_swapchain() {
        VkSurfaceCapabilitiesKHR caps{};
        if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(pdev, surface, &caps) != VK_SUCCESS) return false;
        extent = (caps.currentExtent.width != UINT32_MAX && caps.currentExtent.width > 0)
                     ? caps.currentExtent
                     : VkExtent2D{1280, 720};

        VkSwapchainCreateInfoKHR swci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        swci.surface = surface;
        swci.minImageCount = std::max(3u, caps.minImageCount);
        if (caps.maxImageCount > 0 && swci.minImageCount > caps.maxImageCount)
            swci.minImageCount = caps.maxImageCount;
        swci.imageFormat = VK_FORMAT_R8G8B8A8_UNORM;
        swci.imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
        swci.imageExtent = extent;
        swci.imageArrayLayers = 1;
        swci.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        swci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        swci.preTransform = caps.currentTransform;
        swci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        swci.presentMode = immediate ? VK_PRESENT_MODE_IMMEDIATE_KHR : VK_PRESENT_MODE_FIFO_KHR;
        swci.clipped = VK_TRUE;
        swci.oldSwapchain = swapchain;

        VkSwapchainKHR next_sc = VK_NULL_HANDLE;
        if (vkCreateSwapchainKHR(dev, &swci, nullptr, &next_sc) != VK_SUCCESS) return false;
        if (swapchain) vkDestroySwapchainKHR(dev, swapchain, nullptr);
        swapchain = next_sc;

        uint32_t n = 0;
        vkGetSwapchainImagesKHR(dev, swapchain, &n, nullptr);
        sw_imgs.resize(n);
        vkGetSwapchainImagesKHR(dev, swapchain, &n, sw_imgs.data());
        return n > 0;
    }

    bool ensure_upload_image(int w, int h) {
        if (upload_img && upload_w == w && upload_h == h) return true;
        vkDeviceWaitIdle(dev);
        if (upload_img) { vkDestroyImage(dev, upload_img, nullptr); upload_img = VK_NULL_HANDLE; }
        if (upload_mem) { vkFreeMemory(dev, upload_mem, nullptr); upload_mem = VK_NULL_HANDLE; }

        VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ici.imageType = VK_IMAGE_TYPE_2D;
        ici.format = VK_FORMAT_R8G8B8A8_UNORM;
        ici.extent = {(uint32_t)w, (uint32_t)h, 1};
        ici.mipLevels = 1;
        ici.arrayLayers = 1;
        ici.samples = VK_SAMPLE_COUNT_1_BIT;
        ici.tiling = VK_IMAGE_TILING_OPTIMAL;
        ici.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        if (vkCreateImage(dev, &ici, nullptr, &upload_img) != VK_SUCCESS) return false;

        VkMemoryRequirements mr{};
        vkGetImageMemoryRequirements(dev, upload_img, &mr);
        uint32_t mt = find_mem_type(mem_props, mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (mt == UINT32_MAX) mt = find_mem_type(mem_props, mr.memoryTypeBits, 0);
        VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        mai.allocationSize = mr.size;
        mai.memoryTypeIndex = mt;
        if (vkAllocateMemory(dev, &mai, nullptr, &upload_mem) != VK_SUCCESS) return false;
        if (vkBindImageMemory(dev, upload_img, upload_mem, 0) != VK_SUCCESS) return false;
        upload_w = w;
        upload_h = h;
        return true;
    }
};

SwitchVkPresenter::~SwitchVkPresenter() { shutdown(); }

bool SwitchVkPresenter::init(bool immediate_present) {
    shutdown();
    NWindow* nw = nwindowGetDefault();
    if (!nw || !nwindowIsValid(nw)) {
        std::fprintf(stderr, "switch_vk: NWindow not valid\n");
        return false;
    }

    auto* m = new Impl;
    m->immediate = immediate_present;

    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = "ProjectGauntlet";
    app.applicationVersion = VK_MAKE_VERSION(0, 0, 4);
    app.pEngineName = "ProjectGauntlet";
    app.engineVersion = VK_MAKE_VERSION(0, 0, 4);
    app.apiVersion = VK_API_VERSION_1_3;

    const char* inst_exts[] = {VK_KHR_SURFACE_EXTENSION_NAME, VK_NN_VI_SURFACE_EXTENSION_NAME};
    VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ici.pApplicationInfo = &app;
    ici.enabledExtensionCount = 2;
    ici.ppEnabledExtensionNames = inst_exts;

    if (vkCreateInstance(&ici, nullptr, &m->instance) != VK_SUCCESS) {
        std::fprintf(stderr, "switch_vk: vkCreateInstance failed\n");
        delete m;
        return false;
    }

    uint32_t pdev_count = 0;
    vkEnumeratePhysicalDevices(m->instance, &pdev_count, nullptr);
    if (pdev_count == 0) {
        std::fprintf(stderr, "switch_vk: no Vulkan physical device\n");
        vkDestroyInstance(m->instance, nullptr);
        delete m;
        return false;
    }
    pdev_count = 1;
    vkEnumeratePhysicalDevices(m->instance, &pdev_count, &m->pdev);
    vkGetPhysicalDeviceMemoryProperties(m->pdev, &m->mem_props);

    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(m->pdev, &props);
    std::fprintf(stderr, "switch_vk: GPU %s (Turbo Switch Vulkan / NVK)\n", props.deviceName);

    auto pfnCreateViSurface = reinterpret_cast<PFN_vkCreateViSurfaceNN>(
        vkGetInstanceProcAddr(m->instance, "vkCreateViSurfaceNN"));
    VkViSurfaceCreateInfoNN sci{VK_STRUCTURE_TYPE_VI_SURFACE_CREATE_INFO_NN};
    sci.window = nw;
    if (!pfnCreateViSurface || pfnCreateViSurface(m->instance, &sci, nullptr, &m->surface) != VK_SUCCESS) {
        std::fprintf(stderr, "switch_vk: vkCreateViSurfaceNN failed\n");
        vkDestroyInstance(m->instance, nullptr);
        delete m;
        return false;
    }

    float qprio = 1.0f;
    VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qci.queueFamilyIndex = 0;
    qci.queueCount = 1;
    qci.pQueuePriorities = &qprio;

    const char* dev_exts[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;
    dci.enabledExtensionCount = 1;
    dci.ppEnabledExtensionNames = dev_exts;

    if (vkCreateDevice(m->pdev, &dci, nullptr, &m->dev) != VK_SUCCESS) {
        std::fprintf(stderr, "switch_vk: vkCreateDevice failed\n");
        vkDestroySurfaceKHR(m->instance, m->surface, nullptr);
        vkDestroyInstance(m->instance, nullptr);
        delete m;
        return false;
    }
    vkGetDeviceQueue(m->dev, 0, 0, &m->queue);

    impl_ = m;
    if (!m->create_swapchain()) {
        std::fprintf(stderr, "switch_vk: swapchain creation failed\n");
        shutdown();
        return false;
    }

    VkCommandPoolCreateInfo cpci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    cpci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    cpci.queueFamilyIndex = 0;
    if (vkCreateCommandPool(m->dev, &cpci, nullptr, &m->pool) != VK_SUCCESS) { shutdown(); return false; }

    VkCommandBufferAllocateInfo cbai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    cbai.commandPool = m->pool;
    cbai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cbai.commandBufferCount = kFramesInFlight;
    if (vkAllocateCommandBuffers(m->dev, &cbai, m->cmds) != VK_SUCCESS) { shutdown(); return false; }

    VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    VkSemaphoreCreateInfo smci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    for (uint32_t i = 0; i < kFramesInFlight; i++) {
        if (vkCreateFence(m->dev, &fci, nullptr, &m->fences[i]) != VK_SUCCESS ||
            vkCreateSemaphore(m->dev, &smci, nullptr, &m->sem_acq[i]) != VK_SUCCESS ||
            vkCreateSemaphore(m->dev, &smci, nullptr, &m->sem_ren[i]) != VK_SUCCESS) {
            shutdown();
            return false;
        }
    }

    // Persistent host-coherent staging buffer (benefits from Turbo v10 NVKMD_MEM_NO_ZERO + WC fast upload)
    VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bci.size = kStagingBytes;
    bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vkCreateBuffer(m->dev, &bci, nullptr, &m->staging_buf) != VK_SUCCESS) { shutdown(); return false; }

    VkMemoryRequirements mr{};
    vkGetBufferMemoryRequirements(m->dev, m->staging_buf, &mr);
    uint32_t mt = find_mem_type(m->mem_props, mr.memoryTypeBits,
                                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (mt == UINT32_MAX) { shutdown(); return false; }
    VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    mai.allocationSize = mr.size;
    mai.memoryTypeIndex = mt;
    if (vkAllocateMemory(m->dev, &mai, nullptr, &m->staging_mem) != VK_SUCCESS ||
        vkBindBufferMemory(m->dev, m->staging_buf, m->staging_mem, 0) != VK_SUCCESS ||
        vkMapMemory(m->dev, m->staging_mem, 0, kStagingBytes, 0, reinterpret_cast<void**>(&m->staging_ptr)) != VK_SUCCESS) {
        shutdown();
        return false;
    }

    out_w_ = (int)m->extent.width;
    out_h_ = (int)m->extent.height;
    active_ = true;
    return true;
}

void SwitchVkPresenter::present(const uint32_t* pixels, int src_w, int src_h, int src_pitch_px,
                                bool is_xrgb, const SDL_FRect& dst_rect, bool linear) {
    if (!active_ || !impl_ || !pixels || src_w <= 0 || src_h <= 0) return;
    Impl* m = impl_;
    if (src_w > (int)kMaxUploadW) src_w = (int)kMaxUploadW;
    if (src_h > (int)kMaxUploadH) src_h = (int)kMaxUploadH;
    if (!m->ensure_upload_image(src_w, src_h)) return;

    const uint32_t fi = m->frame_idx;
    vkWaitForFences(m->dev, 1, &m->fences[fi], VK_TRUE, UINT64_MAX);

    uint32_t img_idx = 0;
    VkResult ar = vkAcquireNextImageKHR(m->dev, m->swapchain, UINT64_MAX, m->sem_acq[fi], VK_NULL_HANDLE, &img_idx);
    if (ar == VK_ERROR_OUT_OF_DATE_KHR) {
        vkDeviceWaitIdle(m->dev);
        if (m->create_swapchain()) {
            out_w_ = (int)m->extent.width;
            out_h_ = (int)m->extent.height;
        }
        return;
    }
    if (ar != VK_SUCCESS && ar != VK_SUBOPTIMAL_KHR) return;

    vkResetFences(m->dev, 1, &m->fences[fi]);

    // Upload pixels into persistent host-coherent staging buffer
    uint32_t* dst = m->staging_ptr;
    if (is_xrgb) {
        // Convert Saturn 0x00RRGGBB -> little-endian R8G8B8A8 (0xFFBBGGRR)
        for (int y = 0; y < src_h; y++) {
            const uint32_t* srow = pixels + (size_t)y * src_pitch_px;
            uint32_t* drow = dst + (size_t)y * src_w;
            for (int x = 0; x < src_w; x++) {
                const uint32_t p = srow[x];
                drow[x] = 0xFF000000u | ((p & 0x0000FFu) << 16) | (p & 0x00FF00u) | ((p & 0xFF0000u) >> 16);
            }
        }
    } else if (src_pitch_px == src_w) {
        std::memcpy(dst, pixels, (size_t)src_w * src_h * 4);
    } else {
        for (int y = 0; y < src_h; y++)
            std::memcpy(dst + (size_t)y * src_w, pixels + (size_t)y * src_pitch_px, (size_t)src_w * 4);
    }

    VkCommandBuffer cmd = m->cmds[fi];
    vkResetCommandBuffer(cmd, 0);
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cmd, &bi);

    VkImage sw_img = m->sw_imgs[img_idx];
    cmd_barrier_image(cmd, m->upload_img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                      0, VK_ACCESS_TRANSFER_WRITE_BIT,
                      VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);

    VkBufferImageCopy bic{};
    bic.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    bic.imageExtent = {(uint32_t)src_w, (uint32_t)src_h, 1};
    vkCmdCopyBufferToImage(cmd, m->staging_buf, m->upload_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bic);

    cmd_barrier_image(cmd, m->upload_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                      VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
                      VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
    cmd_barrier_image(cmd, sw_img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                      0, VK_ACCESS_TRANSFER_WRITE_BIT,
                      VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);

    const int dx0 = std::clamp((int)dst_rect.x, 0, out_w_);
    const int dy0 = std::clamp((int)dst_rect.y, 0, out_h_);
    const int dx1 = std::clamp((int)(dst_rect.x + dst_rect.w), 0, out_w_);
    const int dy1 = std::clamp((int)(dst_rect.y + dst_rect.h), 0, out_h_);

    if (dx0 > 0 || dy0 > 0 || dx1 < out_w_ || dy1 < out_h_) {
        VkClearColorValue black{};
        VkImageSubresourceRange rng{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdClearColorImage(cmd, sw_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &rng);
    }

    if (dx1 > dx0 && dy1 > dy0) {
        VkImageBlit blit{};
        blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        blit.srcOffsets[0] = {0, 0, 0};
        blit.srcOffsets[1] = {src_w, src_h, 1};
        blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        blit.dstOffsets[0] = {dx0, dy0, 0};
        blit.dstOffsets[1] = {dx1, dy1, 1};
        vkCmdBlitImage(cmd, m->upload_img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                       sw_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit,
                       linear ? VK_FILTER_LINEAR : VK_FILTER_NEAREST);
    }

    cmd_barrier_image(cmd, sw_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                      VK_ACCESS_TRANSFER_WRITE_BIT, 0,
                      VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT);
    vkEndCommandBuffer(cmd);

    VkPipelineStageFlags wait_stg = VK_PIPELINE_STAGE_TRANSFER_BIT;
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.waitSemaphoreCount = 1;
    si.pWaitSemaphores = &m->sem_acq[fi];
    si.pWaitDstStageMask = &wait_stg;
    si.commandBufferCount = 1;
    si.pCommandBuffers = &cmd;
    si.signalSemaphoreCount = 1;
    si.pSignalSemaphores = &m->sem_ren[fi];
    vkQueueSubmit(m->queue, 1, &si, m->fences[fi]);

    VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    pi.waitSemaphoreCount = 1;
    pi.pWaitSemaphores = &m->sem_ren[fi];
    pi.swapchainCount = 1;
    pi.pSwapchains = &m->swapchain;
    pi.pImageIndices = &img_idx;
    VkResult pr = vkQueuePresentKHR(m->queue, &pi);
    if (pr == VK_ERROR_OUT_OF_DATE_KHR || pr == VK_SUBOPTIMAL_KHR) {
        vkDeviceWaitIdle(m->dev);
        if (m->create_swapchain()) {
            out_w_ = (int)m->extent.width;
            out_h_ = (int)m->extent.height;
        }
    }
    m->frame_idx = (fi + 1) % kFramesInFlight;
}

void SwitchVkPresenter::shutdown() {
    active_ = false;
    if (!impl_) return;
    Impl* m = impl_;
    impl_ = nullptr;
    if (m->dev) {
        vkDeviceWaitIdle(m->dev);
        if (m->staging_ptr && m->staging_mem) vkUnmapMemory(m->dev, m->staging_mem);
        if (m->staging_buf) vkDestroyBuffer(m->dev, m->staging_buf, nullptr);
        if (m->staging_mem) vkFreeMemory(m->dev, m->staging_mem, nullptr);
        if (m->upload_img) vkDestroyImage(m->dev, m->upload_img, nullptr);
        if (m->upload_mem) vkFreeMemory(m->dev, m->upload_mem, nullptr);
        for (uint32_t i = 0; i < kFramesInFlight; i++) {
            if (m->fences[i]) vkDestroyFence(m->dev, m->fences[i], nullptr);
            if (m->sem_acq[i]) vkDestroySemaphore(m->dev, m->sem_acq[i], nullptr);
            if (m->sem_ren[i]) vkDestroySemaphore(m->dev, m->sem_ren[i], nullptr);
        }
        if (m->pool) vkDestroyCommandPool(m->dev, m->pool, nullptr);
        if (m->swapchain) vkDestroySwapchainKHR(m->dev, m->swapchain, nullptr);
        vkDestroyDevice(m->dev, nullptr);
    }
    if (m->surface && m->instance) vkDestroySurfaceKHR(m->instance, m->surface, nullptr);
    if (m->instance) vkDestroyInstance(m->instance, nullptr);
    delete m;
}

#endif
