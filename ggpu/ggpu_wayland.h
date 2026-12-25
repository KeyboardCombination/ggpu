#define GGPU_IMPLEMENTATION

#ifndef GGPU_WAYLAND_H
#define GGPU_WAYLAND_H

#include <ggpu/ggpu.h>
#include <wayland-client-protocol.h>
#include "xdg-shell.h"
#include <vulkan/vulkan_wayland.h>

typedef struct GpuWindow{
    struct wl_display* display;
    struct wl_registry* registry;
    struct wl_compositor* compositor;
    struct wl_surface* surface;
    struct xdg_wm_base* shell;
    struct xdg_surface* shellSurface;
    struct xdg_toplevel* topLevel;
    
    struct wl_registry_listener registryListener;
    struct xdg_wm_base_listener shellListener;
    struct xdg_surface_listener shellSurfaceListener;
    struct xdg_toplevel_listener topLevelListener;

    uint32_t width;
    uint32_t height;
    bool shouldClose;
    bool resized;

    void (*callback)(const struct wl_callback* event);
} GpuWindow;

// Call this after `gpuInit()` and `gpuCreateWindow()`
void gpuCreateSurface();

// Initializes the swapchain, after calling `gpuCreateSurface`
void gpuCreateSwapchain(void (*callback)(int width, int height));

// Creates a generic Wayland window with the specified dimensions and name
void gpuCreateWindow(const char* title, uint32_t width, uint32_t height, void (*callback)(const struct wl_callback* event));

// Destroys the current window.
// Must be called before `gpuDestroy`
void gpuDestroyWindow();

// Returns false when the window is closed
bool gpuPollEvents();

#endif // GGPU_WAYLAND_H

#ifndef GGPU_IMPLEMENTATION_IMPORTED_WAYLAND
#ifdef GGPU_IMPLEMENTATION
#define GGPU_IMPLEMENTATION_IMPORTED_WAYLAND

static GpuWindow ggpuWindow = { 0 };

// TODO: can I inline all these functions jesus christ

// This tells the server we are alive
_GGPU_PRIVATE void _handle_shell_ping(void* data, struct xdg_wm_base* shell, uint32_t serial) {
    xdg_wm_base_pong(shell, serial);
}

_GGPU_PRIVATE void _handle_shell_surface_config(void* data, struct xdg_surface* shellSurface, uint32_t serial) {
    xdg_surface_ack_configure(ggpuWindow.shellSurface, serial);
}

_GGPU_PRIVATE int _strcmp(const char* a, const char* b){
    while (*a && (*a == *b)) {
        a++;
        b++;
    }

    return (int)*a - (int)*b;
}

_GGPU_PRIVATE void _handle_registry(void* data, struct wl_registry* registry, uint32_t name, const char* interface, uint32_t version) {
    if (_strcmp(interface, wl_compositor_interface.name) == 0) {
        ggpuWindow.compositor = wl_registry_bind(ggpuWindow.registry, name, &wl_compositor_interface, 1);
    } else if (strcmp(interface, xdg_wm_base_interface.name) == 0) {
        ggpuWindow.shell = wl_registry_bind(ggpuWindow.registry, name, &xdg_wm_base_interface, 1);
        ggpuWindow.shellListener = (struct xdg_wm_base_listener) {
            .ping = _handle_shell_ping
        };

        xdg_wm_base_add_listener(ggpuWindow.shell, &ggpuWindow.shellListener, NULL);
    }
}

_GGPU_PRIVATE void _handle_toplevel_config(void* data, struct xdg_toplevel* topLevel, int32_t width, int32_t height, struct wl_array* states) {
    ggpuWindow.width = width;
    ggpuWindow.height = height;
    ggpu.swapchain.resized = true;
}

_GGPU_PRIVATE void _handle_toplevel_close(void* data, struct xdg_toplevel* toplevel) {
    ggpuWindow.shouldClose = true;
}

// Call this after `gpuInit()` and `gpuCreateWindow()`
void gpuCreateSurface(){
    VkWaylandSurfaceCreateInfoKHR surfaceInfo = { 0 };
    surfaceInfo.sType = VK_STRUCTURE_TYPE_WAYLAND_SURFACE_CREATE_INFO_KHR;
    surfaceInfo.display = ggpuWindow.display;
    surfaceInfo.surface = ggpuWindow.surface;

    gpuAssert(vkCreateWaylandSurfaceKHR(ggpu.instance, &surfaceInfo, NULL, 
        &ggpu.swapchain.surface) == VK_SUCCESS, 
        "gpuCreateSurface(): failed to create Wayland Vulkan surface!");
}

// Initializes the swapchain, after calling `gpuCreateSurface`
void gpuCreateSwapchain(void (*callback)(int width, int height)) {
    _gpu_create_swapchain((VkExtent2D) { ggpuWindow.width, ggpuWindow.height }, callback);
}

// Creates a generic Wayland window with the specified dimensions and name...
void gpuCreateWindow(const char* title, uint32_t width, uint32_t height, void (*callback)(const struct wl_callback* event)) {
    ggpuWindow.width = width;
    ggpuWindow.height = height;
    ggpuWindow.callback = callback;

    // I'm not sure if Wayland has an equivalent to xcb_connection_has_error
    ggpuWindow.display = wl_display_connect(NULL);
    gpuAssert(ggpuWindow.display, "gpuCreateWindow(): couldn't connect to the Wayland server!");

    ggpuWindow.registry = wl_display_get_registry(ggpuWindow.display);
    ggpuWindow.registryListener = (struct wl_registry_listener) {
        .global = _handle_registry
    };
    wl_registry_add_listener(ggpuWindow.registry, &ggpuWindow.registryListener, NULL);
    wl_display_roundtrip(ggpuWindow.display);

    ggpuWindow.surface = wl_compositor_create_surface(ggpuWindow.compositor);
    ggpuWindow.shellSurface = xdg_wm_base_get_xdg_surface(ggpuWindow.shell, ggpuWindow.surface);
    ggpuWindow.shellSurfaceListener = (struct xdg_surface_listener) {
        .configure = _handle_shell_surface_config
    };
    xdg_surface_add_listener(ggpuWindow.shellSurface, &ggpuWindow.shellSurfaceListener, NULL);

    ggpuWindow.topLevel = xdg_surface_get_toplevel(ggpuWindow.shellSurface);
    ggpuWindow.topLevelListener = (struct xdg_toplevel_listener) {
        .close = _handle_toplevel_close,
        .configure = _handle_toplevel_config
    };
    xdg_toplevel_add_listener(ggpuWindow.topLevel, &ggpuWindow.topLevelListener, NULL);
    xdg_toplevel_set_title(ggpuWindow.topLevel, title);
    xdg_toplevel_set_app_id(ggpuWindow.topLevel, title);

    wl_surface_commit(ggpuWindow.surface);
    wl_display_roundtrip(ggpuWindow.display);
    wl_surface_commit(ggpuWindow.surface);
}

// Destroys the current window.
// Must be called before `gpuDestroy`
void gpuDestroyWindow() {
    xdg_toplevel_destroy(ggpuWindow.topLevel);
    xdg_surface_destroy(ggpuWindow.shellSurface);
    wl_surface_destroy(ggpuWindow.surface);
    xdg_wm_base_destroy(ggpuWindow.shell);
    wl_compositor_destroy(ggpuWindow.compositor);
    wl_registry_destroy(ggpuWindow.registry);
    wl_display_disconnect(ggpuWindow.display);
}

// Returns false when the window is closed
bool gpuPollEvents() {
    return !ggpuWindow.shouldClose;
}

#endif
#endif