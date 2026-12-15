#ifndef GGPU_WINDOWS_H
#define GGPU_WINDOWS_H

// This should be included last! >:3
#include <ggpu/ggpu.h>

typedef struct GpuWindow {
    HINSTANCE hinstance;
    uint32_t width;
    uint32_t height;
    bool shouldClose;
    bool resized;
    HWND hwnd;

    void (*callback)(UINT msg, WPARAM param, LPARAM lparam);
} GpuWindow;


// Call this after `gpuInit()` and `gpuCreateWindow()`
void gpuCreateSurface();

// Initializes a Windows only swapchain object, after calling `gpuCreateSurface`
void gpuCreateSwapchain(void (*callback)(int width, int height));

// Creates a generic Win32 window with the specified dimensions and name
void gpuCreateWindow(const char* title, uint32_t width, uint32_t height, void (*callback)(UINT msg, WPARAM param, LPARAM lparam));

// Destroys the current window.
// Must be called before `gpuDestroy`
void gpuDestroyWindow();

// Returns false when the window is closed
bool gpuPollEvents();
#endif // GGPU_WINDOWS_H

#ifndef GGPU_IMPLEMENTATION_IMPORTED_WIN32
#ifdef GGPU_IMPLEMENTATION
#define GGPU_IMPLEMENTATION_IMPORTED_WIN32

static GpuWindow ggpuWindow = { 0 };

static LRESULT CALLBACK _gpu_window_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CLOSE:
        case WM_DESTROY:
            ggpuWindow.shouldClose = true;
            PostQuitMessage(0);
            return 0;
        case WM_SIZE:
            ggpuWindow.width = LOWORD(lParam);
            ggpuWindow.height = HIWORD(lParam);
            ggpu.swapchain.resized = true;
            return 0;
    }

    if (ggpuWindow.callback) {
        ggpuWindow.callback(msg, wParam, lParam);
    }

    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

// Call this after `gpuInit()` and `gpuCreateWindow()`
void gpuCreateSurface() {
    VkWin32SurfaceCreateInfoKHR surfaceInfo = { 0 };
    surfaceInfo.sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR;
    surfaceInfo.hwnd = ggpuWindow.hwnd;
    surfaceInfo.hinstance = ggpuWindow.hinstance;

    gpuAssert(vkCreateWin32SurfaceKHR(ggpu.instance, &surfaceInfo, NULL,
        &ggpu.swapchain.surface) == VK_SUCCESS,
        "gpuCreateSurface(): failed to create Win32 Vulkan surface!");
}

// Initializes a Windows only swapchain object, after calling `gpuCreateSurface`
void gpuCreateSwapchain(void (*callback)(int width, int height)) {
    _gpu_create_swapchain((VkExtent2D) { ggpuWindow.width, ggpuWindow.height }, callback);
}

// Creates a generic Win32 window with the specified dimensions and name
void gpuCreateWindow(const char* title, uint32_t width, uint32_t height, void (*callback)(UINT msg, WPARAM param, LPARAM lparam)) {
    ggpuWindow.hinstance = GetModuleHandleA(NULL);
    ggpuWindow.width = width;
    ggpuWindow.height = height;
    ggpuWindow.callback = callback;

    WNDCLASSEXA wc = { 0 };
    wc.cbSize = sizeof(WNDCLASSEXA);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = _gpu_window_proc;
    wc.hInstance = ggpuWindow.hinstance;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = "ggpu_window";
    RegisterClassExA(&wc);

    // Adjust so client area is exactly width x height
    RECT rect = { 0, 0, (LONG)width, (LONG)height };
    AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);

    ggpuWindow.hwnd = CreateWindowExA(
        0, "ggpu_window", title,
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT,
        rect.right - rect.left,
        rect.bottom - rect.top,
        NULL, NULL, ggpuWindow.hinstance, NULL
    );

    gpuAssert(ggpuWindow.hwnd != NULL, "gpuCreateWindow(): failed to create Win32 window!");
    ShowWindow(ggpuWindow.hwnd, SW_SHOW);
    UpdateWindow(ggpuWindow.hwnd);
}

// Destroys the current window.
// Must be called before `gpuDestroy`
void gpuDestroyWindow() {
    _gpu_destroy_swapchain();
    DestroyWindow(ggpuWindow.hwnd);
    ggpuWindow = (GpuWindow){ 0 };
}

// Returns false when the window is closed
bool gpuPollEvents() {
    MSG msg = { 0 };
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return !ggpuWindow.shouldClose;
}

#endif
#endif