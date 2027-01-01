/* SDL2 video driver for PS5: one fullscreen window presented by Mesa RADV
 * through VK_KHR_display. RADV owns VideoOut; this driver never opens it.
 * Mode and plane selection follow port_display_ps5.c of xc3n2-ps5-recomp.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "SDL_internal.h"
#include "video/SDL_sysvideo.h"
#include "video/SDL_vulkan_internal.h"
#include "events/SDL_events_c.h"
#include "events/SDL_windowevents_c.h"
#include <stdio.h>
#include <stdlib.h>

extern int sceSystemServiceHideSplashScreen(void);
extern PFN_vkVoidFunction vk_icdGetInstanceProcAddr(VkInstance, const char *);

/* The renderer's static Vulkan entry points (port_vk_dispatch.c). */
extern VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vkGetInstanceProcAddr(VkInstance, const char *);

static void wanted_size(int *w, int *h)
{
    const char *v = SDL_getenv("TRIAEVUM_PS5_DISPLAY"); /* 1080, 1440 or 2160 */
    const int lines = v ? SDL_atoi(v) : 0;
    *h = (lines == 2160 || lines == 1440) ? lines : 1080;
    *w = *h * 16 / 9;
}

static int ps5vk_video_init(_THIS)
{
    SDL_DisplayMode mode;
    SDL_zero(mode);
    mode.format = SDL_PIXELFORMAT_ABGR8888;
    mode.refresh_rate = 60;
    wanted_size(&mode.w, &mode.h);
    if (SDL_AddBasicVideoDisplay(&mode) < 0) return -1;
    SDL_AddDisplayMode(&_this->displays[0], &mode);
    sceSystemServiceHideSplashScreen();
    return 0;
}

static void ps5vk_video_quit(_THIS) { (void)_this; }

static int ps5vk_create_window(_THIS, SDL_Window *window)
{
    SDL_DisplayMode mode;
    SDL_GetDesktopDisplayMode(0, &mode);
    window->x = window->y = 0;
    window->w = mode.w;
    window->h = mode.h;
    window->flags |= SDL_WINDOW_FULLSCREEN;
    window->flags &= ~SDL_WINDOW_HIDDEN;
    SDL_SetKeyboardFocus(window);
    (void)_this;
    return 0;
}

static void ps5vk_set_window_size(_THIS, SDL_Window *window)
{
    SDL_DisplayMode mode;
    SDL_GetDesktopDisplayMode(0, &mode);
    window->w = mode.w;
    window->h = mode.h;
    (void)_this;
}

static void ps5vk_noop_window(_THIS, SDL_Window *window) { (void)_this; (void)window; }
static void ps5vk_set_fullscreen(_THIS, SDL_Window *window, SDL_VideoDisplay *display, SDL_bool on)
{
    (void)_this; (void)window; (void)display; (void)on;
}
static int ps5vk_set_display_mode(_THIS, SDL_VideoDisplay *display, SDL_DisplayMode *mode)
{
    (void)_this; (void)display; (void)mode;
    return 0;
}
static void ps5vk_pump(_THIS) { (void)_this; }

static int ps5vk_load(_THIS, const char *path)
{
    (void)path; /* RADV is linked statically */
    _this->vulkan_config.vkGetInstanceProcAddr = (void *)vkGetInstanceProcAddr;
    _this->vulkan_config.vkEnumerateInstanceExtensionProperties =
        (void *)vkGetInstanceProcAddr(VK_NULL_HANDLE, "vkEnumerateInstanceExtensionProperties");
    SDL_strlcpy(_this->vulkan_config.loader_path, "static", sizeof(_this->vulkan_config.loader_path));
    _this->vulkan_config.loader_handle = (void *)1;
    return 0;
}

static void ps5vk_unload(_THIS) { _this->vulkan_config.loader_handle = NULL; }

static SDL_bool ps5vk_extensions(_THIS, SDL_Window *window, unsigned *count, const char **names)
{
    static const char *const list[] = { "VK_KHR_surface", "VK_KHR_display" };
    (void)_this; (void)window;
    return SDL_Vulkan_GetInstanceExtensions_Helper(count, names, SDL_arraysize(list), list);
}

static int pick_mode(const VkDisplayModePropertiesKHR *m, uint32_t n, int w, int h)
{
    int best = -1;
    uint32_t i;
    for (i = 0; i < n; ++i) {
        const VkDisplayModeParametersKHR *p = &m[i].parameters;
        const uint32_t off = p->refreshRate > 60000 ? p->refreshRate - 60000 : 60000 - p->refreshRate;
        if ((int)p->visibleRegion.width != w || (int)p->visibleRegion.height != h) continue;
        if (best >= 0) {
            const uint32_t b = m[best].parameters.refreshRate;
            if (off >= (b > 60000 ? b - 60000 : 60000 - b)) continue;
        }
        best = (int)i;
    }
    return best;
}

static SDL_bool ps5vk_surface(_THIS, SDL_Window *window, VkInstance inst, VkSurfaceKHR *surface)
{
#define LOAD(name) PFN_##name name = (PFN_##name)vk_icdGetInstanceProcAddr(inst, #name)
    LOAD(vkEnumeratePhysicalDevices);
    LOAD(vkGetPhysicalDeviceDisplayPropertiesKHR);
    LOAD(vkGetDisplayModePropertiesKHR);
    LOAD(vkGetPhysicalDeviceDisplayPlanePropertiesKHR);
    LOAD(vkGetDisplayPlaneSupportedDisplaysKHR);
    LOAD(vkCreateDisplayPlaneSurfaceKHR);
#undef LOAD
    VkPhysicalDevice gpu = VK_NULL_HANDLE;
    VkDisplayPropertiesKHR display;
    VkDisplayModePropertiesKHR modes[64];
    VkDisplayPlanePropertiesKHR planes[16];
    VkDisplaySurfaceCreateInfoKHR ci;
    uint32_t n = 1, mode_count = SDL_arraysize(modes), plane_count = SDL_arraysize(planes), i, plane = UINT32_MAX;
    int w = window->w, h = window->h, pick;
    VkResult r;

    if (!vkEnumeratePhysicalDevices || !vkGetPhysicalDeviceDisplayPropertiesKHR || !vkGetDisplayModePropertiesKHR ||
        !vkGetPhysicalDeviceDisplayPlanePropertiesKHR || !vkGetDisplayPlaneSupportedDisplaysKHR ||
        !vkCreateDisplayPlaneSurfaceKHR) {
        SDL_SetError("RADV lacks VK_KHR_display entry points");
        return SDL_FALSE;
    }
    r = vkEnumeratePhysicalDevices(inst, &n, &gpu);
    if (r < 0 || n == 0) { SDL_SetError("no Vulkan device (%d)", (int)r); return SDL_FALSE; }
    n = 1;
    r = vkGetPhysicalDeviceDisplayPropertiesKHR(gpu, &n, &display);
    if (r < 0 || n == 0) { SDL_SetError("no display (%d)", (int)r); return SDL_FALSE; }
    r = vkGetDisplayModePropertiesKHR(gpu, display.display, &mode_count, modes);
    if (r < 0 || mode_count == 0) { SDL_SetError("no display modes (%d)", (int)r); return SDL_FALSE; }
    pick = pick_mode(modes, mode_count, w, h);
    if (pick < 0) pick = pick_mode(modes, mode_count, 1920, 1080);
    if (pick < 0) pick = 0;

    r = vkGetPhysicalDeviceDisplayPlanePropertiesKHR(gpu, &plane_count, planes);
    if (r < 0) plane_count = 0;
    for (i = 0; i < plane_count && plane == UINT32_MAX; ++i) {
        VkDisplayKHR supported[8];
        uint32_t s = SDL_arraysize(supported), k;
        if (vkGetDisplayPlaneSupportedDisplaysKHR(gpu, i, &s, supported) < 0) continue;
        for (k = 0; k < s; ++k)
            if (supported[k] == display.display) plane = i;
    }
    if (plane == UINT32_MAX) { SDL_SetError("no display plane"); return SDL_FALSE; }

    SDL_zero(ci);
    ci.sType = VK_STRUCTURE_TYPE_DISPLAY_SURFACE_CREATE_INFO_KHR;
    ci.displayMode = modes[pick].displayMode;
    ci.planeIndex = plane;
    ci.planeStackIndex = planes[plane].currentStackIndex;
    ci.transform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
    ci.globalAlpha = 1.0f;
    ci.alphaMode = VK_DISPLAY_PLANE_ALPHA_OPAQUE_BIT_KHR;
    ci.imageExtent = modes[pick].parameters.visibleRegion;
    r = vkCreateDisplayPlaneSurfaceKHR(inst, &ci, NULL, surface);
    if (r != VK_SUCCESS) { SDL_SetError("vkCreateDisplayPlaneSurfaceKHR failed (%d)", (int)r); return SDL_FALSE; }
    fprintf(stderr, "PS5_DISPLAY %ux%u @ %u mHz, plane %u, %u modes\n", ci.imageExtent.width,
            ci.imageExtent.height, modes[pick].parameters.refreshRate, plane, mode_count);
    if ((int)ci.imageExtent.width != w || (int)ci.imageExtent.height != h) {
        /* The display lacks the wanted mode: the window is what is shown. */
        _this->displays[0].desktop_mode.w = _this->displays[0].current_mode.w = (int)ci.imageExtent.width;
        _this->displays[0].desktop_mode.h = _this->displays[0].current_mode.h = (int)ci.imageExtent.height;
        SDL_SendWindowEvent(window, SDL_WINDOWEVENT_RESIZED, (int)ci.imageExtent.width, (int)ci.imageExtent.height);
    }
    return SDL_TRUE;
}

static void ps5vk_free(SDL_VideoDevice *device) { SDL_free(device); }

static SDL_VideoDevice *ps5vk_create_device(void)
{
    SDL_VideoDevice *d = (SDL_VideoDevice *)SDL_calloc(1, sizeof(*d));
    if (!d) { SDL_OutOfMemory(); return NULL; }
    d->VideoInit = ps5vk_video_init;
    d->VideoQuit = ps5vk_video_quit;
    d->SetDisplayMode = ps5vk_set_display_mode;
    d->CreateSDLWindow = ps5vk_create_window;
    d->SetWindowSize = ps5vk_set_window_size;
    d->SetWindowPosition = ps5vk_noop_window;
    d->ShowWindow = ps5vk_noop_window;
    d->HideWindow = ps5vk_noop_window;
    d->RaiseWindow = ps5vk_noop_window;
    d->SetWindowFullscreen = ps5vk_set_fullscreen;
    d->DestroyWindow = ps5vk_noop_window;
    d->PumpEvents = ps5vk_pump;
    d->Vulkan_LoadLibrary = ps5vk_load;
    d->Vulkan_UnloadLibrary = ps5vk_unload;
    d->Vulkan_GetInstanceExtensions = ps5vk_extensions;
    d->Vulkan_CreateSurface = ps5vk_surface;
    d->free = ps5vk_free;
    return d;
}

VideoBootStrap PS5_bootstrap = { "ps5", "PS5 Vulkan (RADV, VK_KHR_display)", ps5vk_create_device, NULL };
