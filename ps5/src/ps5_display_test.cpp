// Without a launch profile (no prepared game data) the title shows a slow
// colour fade for 20 seconds through the same SDL window, Vulkan driver and
// display path the game uses, and logs each step. The log ends in PASS or the
// step that failed.
// SPDX-License-Identifier: GPL-3.0-or-later
#include <SDL2/SDL.h>
#include <SDL2/SDL_vulkan.h>
#include <vulkan/vulkan.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <sys/stat.h>
#include <vector>

namespace {

void Check(VkResult result, const char* step) {
    std::fprintf(stderr, "PS5_TEST %s = %d\n", step, int(result));
    if (result < 0)
        throw std::runtime_error(step);
}

void Require(bool ok, const char* step) {
    std::fprintf(stderr, "PS5_TEST %s %s\n", step, ok ? "ok" : SDL_GetError());
    if (!ok)
        throw std::runtime_error(step);
}

void Run() {
    SDL_SetMainReady();
    Require(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_AUDIO) == 0, "SDL_Init");
    std::fprintf(stderr, "PS5_TEST video=%s audio=%s pads=%d\n", SDL_GetCurrentVideoDriver(),
                 SDL_GetCurrentAudioDriver(), SDL_NumJoysticks());
    SDL_Window* window = SDL_CreateWindow("TriAevum", 0, 0, 1920, 1080, SDL_WINDOW_VULKAN | SDL_WINDOW_FULLSCREEN);
    Require(window != nullptr, "SDL_CreateWindow");

    unsigned count = 0;
    Require(SDL_Vulkan_GetInstanceExtensions(window, &count, nullptr), "instance extension count");
    std::vector<const char*> extensions(count);
    Require(SDL_Vulkan_GetInstanceExtensions(window, &count, extensions.data()), "instance extensions");
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo instanceInfo{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    instanceInfo.pApplicationInfo = &app;
    instanceInfo.enabledExtensionCount = count;
    instanceInfo.ppEnabledExtensionNames = extensions.data();
    VkInstance instance{};
    Check(vkCreateInstance(&instanceInfo, nullptr, &instance), "vkCreateInstance");
    VkSurfaceKHR surface{};
    Require(SDL_Vulkan_CreateSurface(window, instance, &surface), "SDL_Vulkan_CreateSurface");

    uint32_t one = 1;
    VkPhysicalDevice gpu{};
    Check(vkEnumeratePhysicalDevices(instance, &one, &gpu), "vkEnumeratePhysicalDevices");
    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(gpu, &properties);
    std::fprintf(stderr, "PS5_TEST gpu=%s api=%u.%u\n", properties.deviceName,
                 VK_API_VERSION_MAJOR(properties.apiVersion), VK_API_VERSION_MINOR(properties.apiVersion));
    uint32_t families = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(gpu, &families, nullptr);
    std::vector<VkQueueFamilyProperties> family(families);
    vkGetPhysicalDeviceQueueFamilyProperties(gpu, &families, family.data());
    uint32_t queueFamily = 0;
    while (queueFamily < families && !(family[queueFamily].queueFlags & VK_QUEUE_GRAPHICS_BIT))
        ++queueFamily;
    Require(queueFamily < families, "graphics queue");
    VkBool32 presentable = VK_FALSE;
    Check(vkGetPhysicalDeviceSurfaceSupportKHR(gpu, queueFamily, surface, &presentable), "surface support");
    Require(presentable, "queue can present");

    const float priority = 1.0F;
    VkDeviceQueueCreateInfo queueInfo{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    queueInfo.queueFamilyIndex = queueFamily;
    queueInfo.queueCount = 1;
    queueInfo.pQueuePriorities = &priority;
    const char* swapchainExtension = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
    VkDeviceCreateInfo deviceInfo{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    deviceInfo.queueCreateInfoCount = 1;
    deviceInfo.pQueueCreateInfos = &queueInfo;
    deviceInfo.enabledExtensionCount = 1;
    deviceInfo.ppEnabledExtensionNames = &swapchainExtension;
    VkDevice device{};
    Check(vkCreateDevice(gpu, &deviceInfo, nullptr, &device), "vkCreateDevice");
    VkQueue queue{};
    vkGetDeviceQueue(device, queueFamily, 0, &queue);

    VkSurfaceCapabilitiesKHR caps{};
    Check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(gpu, surface, &caps), "surface capabilities");
    uint32_t formats = 0;
    Check(vkGetPhysicalDeviceSurfaceFormatsKHR(gpu, surface, &formats, nullptr), "surface format count");
    std::vector<VkSurfaceFormatKHR> format(formats);
    Check(vkGetPhysicalDeviceSurfaceFormatsKHR(gpu, surface, &formats, format.data()), "surface formats");
    Require(formats != 0, "has a surface format");
    std::fprintf(stderr, "PS5_TEST extent=%ux%u images=%u..%u usage=0x%x format=%d of %u\n", caps.currentExtent.width,
                 caps.currentExtent.height, caps.minImageCount, caps.maxImageCount, caps.supportedUsageFlags,
                 int(format[0].format), formats);
    Require(caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_DST_BIT, "swapchain accepts clears");

    int width = 0, height = 0;
    SDL_Vulkan_GetDrawableSize(window, &width, &height);
    VkSwapchainCreateInfoKHR chainInfo{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    chainInfo.surface = surface;
    chainInfo.minImageCount = caps.maxImageCount != 0 && caps.maxImageCount < 3 ? caps.maxImageCount
                              : caps.minImageCount > 3                          ? caps.minImageCount
                                                                                : 3;
    chainInfo.imageFormat = format[0].format;
    chainInfo.imageColorSpace = format[0].colorSpace;
    chainInfo.imageExtent = caps.currentExtent.width != UINT32_MAX ? caps.currentExtent
                                                                   : VkExtent2D{uint32_t(width), uint32_t(height)};
    chainInfo.imageArrayLayers = 1;
    chainInfo.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    chainInfo.preTransform = caps.currentTransform;
    chainInfo.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    chainInfo.presentMode = VK_PRESENT_MODE_FIFO_KHR;
    chainInfo.clipped = VK_TRUE;
    VkSwapchainKHR chain{};
    Check(vkCreateSwapchainKHR(device, &chainInfo, nullptr, &chain), "vkCreateSwapchainKHR");
    uint32_t images = 0;
    Check(vkGetSwapchainImagesKHR(device, chain, &images, nullptr), "swapchain image count");
    std::vector<VkImage> image(images);
    Check(vkGetSwapchainImagesKHR(device, chain, &images, image.data()), "swapchain images");

    VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolInfo.queueFamilyIndex = queueFamily;
    VkCommandPool pool{};
    Check(vkCreateCommandPool(device, &poolInfo, nullptr, &pool), "vkCreateCommandPool");
    VkCommandBufferAllocateInfo bufferInfo{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    bufferInfo.commandPool = pool;
    bufferInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    bufferInfo.commandBufferCount = 1;
    VkCommandBuffer commands{};
    Check(vkAllocateCommandBuffers(device, &bufferInfo, &commands), "vkAllocateCommandBuffers");
    VkFenceCreateInfo fenceInfo{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    VkFence fence{};
    Check(vkCreateFence(device, &fenceInfo, nullptr, &fence), "vkCreateFence");

    const uint64_t start = SDL_GetTicks64();
    unsigned frames = 0;
    // One frame in flight: acquire, clear, wait for the GPU, present.
    while (SDL_GetTicks64() - start < 20000) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
        }
        const bool log = frames == 0;
        uint32_t index = 0;
        VkResult result = vkAcquireNextImageKHR(device, chain, 2000000000ULL, VK_NULL_HANDLE, fence, &index);
        if (log || result != VK_SUCCESS)
            Check(result == VK_TIMEOUT || result == VK_NOT_READY ? VK_ERROR_UNKNOWN : result, "acquire");
        vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX);
        vkResetFences(device, 1, &fence);

        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(commands, &begin);
        VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = image[index];
        barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr,
                             0, nullptr, 1, &barrier);
        const float t = float(SDL_GetTicks64() - start) / 1000.0F;
        const VkClearColorValue colour{{0.05F, 0.25F + 0.2F * std::sin(t), 0.35F + 0.2F * std::cos(t), 1.0F}};
        vkCmdClearColorImage(commands, image[index], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &colour, 1,
                             &barrier.subresourceRange);
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = 0;
        barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0,
                             nullptr, 0, nullptr, 1, &barrier);
        vkEndCommandBuffer(commands);
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &commands;
        result = vkQueueSubmit(queue, 1, &submit, fence);
        if (log || result != VK_SUCCESS)
            Check(result, "submit");
        vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX);
        vkResetFences(device, 1, &fence);
        VkPresentInfoKHR present{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        present.swapchainCount = 1;
        present.pSwapchains = &chain;
        present.pImageIndices = &index;
        result = vkQueuePresentKHR(queue, &present);
        if (log || result != VK_SUCCESS)
            Check(result, "present");
        ++frames;
    }
    std::fprintf(stderr, "PS5_TEST PASS %u frames in 20 s\n", frames);
    vkDeviceWaitIdle(device);
    vkDestroyFence(device, fence, nullptr);
    vkDestroyCommandPool(device, pool, nullptr);
    vkDestroySwapchainKHR(device, chain, nullptr);
    vkDestroyDevice(device, nullptr);
    vkDestroySurfaceKHR(instance, surface, nullptr);
    vkDestroyInstance(instance, nullptr);
    SDL_DestroyWindow(window);
    SDL_Quit();
}

} // namespace

bool TriAevumPs5DisplayTest() {
    const char* profile = std::getenv("TRIAEVUM_PS5_PROFILE");
    struct stat status {};
    if (profile != nullptr && stat(profile, &status) == 0)
        return false;
    std::fprintf(stderr, "PS5_TEST no game data (%s); display test\n", profile != nullptr ? profile : "no profile");
    try {
        Run();
    } catch (const std::exception& error) {
        std::fprintf(stderr, "PS5_TEST FAIL %s\n", error.what());
    }
    return true;
}
