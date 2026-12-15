#ifndef GGPU_LINUX_H
#define GGPU_LINUX_H

// This should be included last! >:3
// linus supports :o

#include <ggpu/ggpu.h>
#include <xcb/xcb.h>
#include <vulkan/vulkan_xcb.h>

typedef struct GpuWindow {
    xcb_connection_t* connection;
    xcb_window_t window;
    xcb_atom_t deleteAtom;
    uint32_t width;
    uint32_t height;
    bool shouldClose;
    bool resized;

    void (*callback)(const xcb_generic_event_t* event);
} GpuWindow;


// Call this after `gpuInit()` and `gpuCreateWindow()`
void gpuCreateSurface();

// Initializes the swapchain, after calling `gpuCreateSurface`
void gpuCreateSwapchain(void (*callback)(int width, int height));

// Creates a generic X11 window with the specified dimensions and name
void gpuCreateWindow(const char* title, uint32_t width, uint32_t height, void (*callback)(const xcb_generic_event_t* event));

// Destroys the current window.
// Must be called before `gpuDestroy`
void gpuDestroyWindow();

// Returns false when the window is closed
bool gpuPollEvents();
#endif // GGPU_LINUX_H

#ifndef GGPU_IMPLEMENTATION_IMPORTED_LINUX
#ifdef GGPU_IMPLEMENTATION
#define GGPU_IMPLEMENTATION_IMPORTED_LINUX

static GpuWindow ggpuWindow = { 0 };

_GGPU_PRIVATE xcb_atom_t _gpu_intern_atom(const char* name) {
    xcb_intern_atom_cookie_t cookie = xcb_intern_atom(ggpuWindow.connection, 0, (uint16_t) strlen(name), name);
    xcb_intern_atom_reply_t* reply = xcb_intern_atom_reply(ggpuWindow.connection, cookie, NULL);
    xcb_atom_t atom = reply ? reply->atom : XCB_ATOM_NONE;
    free(reply);
    return atom;
}

// Call this after `gpuInit()` and `gpuCreateWindow()`
void gpuCreateSurface() {
    VkXcbSurfaceCreateInfoKHR surfaceInfo = { 0 };
    surfaceInfo.sType = VK_STRUCTURE_TYPE_XCB_SURFACE_CREATE_INFO_KHR;
    surfaceInfo.connection = ggpuWindow.connection;
    surfaceInfo.window = ggpuWindow.window;

    gpuAssert(vkCreateXcbSurfaceKHR(ggpu.instance, &surfaceInfo, NULL,
        &ggpu.swapchain.surface) == VK_SUCCESS,
        "gpuCreateSurface(): failed to create XCB Vulkan surface!");
}

// Initializes the swapchain, after calling `gpuCreateSurface`
void gpuCreateSwapchain(void (*callback)(int width, int height)) {
    _gpu_create_swapchain((VkExtent2D) { ggpuWindow.width, ggpuWindow.height }, callback);
}

// Creates a generic X11 window with the specified dimensions and name...
void gpuCreateWindow(const char* title, uint32_t width, uint32_t height, void (*callback)(const xcb_generic_event_t* event)) {
    ggpuWindow.width = width;
    ggpuWindow.height = height;
    ggpuWindow.callback = callback;

    int screenIndex = 0;
    ggpuWindow.connection = xcb_connect(NULL, &screenIndex);
    gpuAssert(!xcb_connection_has_error(ggpuWindow.connection), "gpuCreateWindow(): couldn't connect to the X server!");

    xcb_screen_iterator_t screens = xcb_setup_roots_iterator(xcb_get_setup(ggpuWindow.connection));
    for (int i = 0; i < screenIndex; i++) {
        xcb_screen_next(&screens);
    }

    xcb_screen_t* screen = screens.data;

    uint32_t events = XCB_EVENT_MASK_KEY_PRESS | XCB_EVENT_MASK_KEY_RELEASE
        | XCB_EVENT_MASK_BUTTON_PRESS | XCB_EVENT_MASK_BUTTON_RELEASE | XCB_EVENT_MASK_POINTER_MOTION
        | XCB_EVENT_MASK_FOCUS_CHANGE | XCB_EVENT_MASK_STRUCTURE_NOTIFY;

    ggpuWindow.window = xcb_generate_id(ggpuWindow.connection);
    xcb_create_window(ggpuWindow.connection, XCB_COPY_FROM_PARENT, ggpuWindow.window, screen->root,
        0, 0, (uint16_t) width, (uint16_t) height, 0,
        XCB_WINDOW_CLASS_INPUT_OUTPUT, screen->root_visual,
        XCB_CW_EVENT_MASK, &events);

    xcb_atom_t protocols = _gpu_intern_atom("WM_PROTOCOLS");
    ggpuWindow.deleteAtom = _gpu_intern_atom("WM_DELETE_WINDOW");
    xcb_change_property(ggpuWindow.connection, XCB_PROP_MODE_REPLACE, ggpuWindow.window,
        protocols, XCB_ATOM_ATOM, 32, 1, &ggpuWindow.deleteAtom);

    xcb_change_property(ggpuWindow.connection, XCB_PROP_MODE_REPLACE, ggpuWindow.window,
        XCB_ATOM_WM_NAME, XCB_ATOM_STRING, 8, (uint32_t) strlen(title), title);
    xcb_change_property(ggpuWindow.connection, XCB_PROP_MODE_REPLACE, ggpuWindow.window,
        _gpu_intern_atom("_NET_WM_NAME"), _gpu_intern_atom("UTF8_STRING"), 8, (uint32_t) strlen(title), title);

    xcb_map_window(ggpuWindow.connection, ggpuWindow.window);
    xcb_flush(ggpuWindow.connection);
}

// Destroys the current window.
// Must be called before `gpuDestroy`
void gpuDestroyWindow() {
    _gpu_destroy_swapchain();
    xcb_destroy_window(ggpuWindow.connection, ggpuWindow.window);
    xcb_disconnect(ggpuWindow.connection);
    ggpuWindow = (GpuWindow){ 0 };
}

// Returns false when the window is closed
bool gpuPollEvents() {
    xcb_generic_event_t* event;
    while ((event = xcb_poll_for_event(ggpuWindow.connection))) {
        bool handled = false;

        switch (event->response_type & 0x7F) {
            case XCB_CONFIGURE_NOTIFY: {
                xcb_configure_notify_event_t* configure = (xcb_configure_notify_event_t*) event;
                if (configure->width != ggpuWindow.width || configure->height != ggpuWindow.height) {
                    ggpuWindow.width = configure->width;
                    ggpuWindow.height = configure->height;
                    ggpu.swapchain.resized = true;
                }
                handled = true;
                break;
            }
            case XCB_CLIENT_MESSAGE: {
                xcb_client_message_event_t* message = (xcb_client_message_event_t*) event;
                if (message->data.data32[0] == ggpuWindow.deleteAtom) {
                    ggpuWindow.shouldClose = true;
                    handled = true;
                }
                break;
            }
        }

        if (!handled && ggpuWindow.callback) {
            ggpuWindow.callback(event);
        }

        free(event);
    }

    // byebye X server
    if (xcb_connection_has_error(ggpuWindow.connection)) {
        ggpuWindow.shouldClose = true;
    }

    return !ggpuWindow.shouldClose;
}

#endif
#endif
