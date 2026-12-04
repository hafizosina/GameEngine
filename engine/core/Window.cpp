#include "Window.hpp"
#include "utils/Logger.hpp"
#include <raylib.h>

namespace Zhenzhu {

void Window::Create(const EngineConfig& cfg)
{
    SetTargetFPS(cfg.targetFPS);

    unsigned int flags = 0;
    if (cfg.vsync)     flags |= FLAG_VSYNC_HINT;
    if (cfg.resizable) flags |= FLAG_WINDOW_RESIZABLE;
    if (flags) SetConfigFlags(flags);

    // Initialize with config defaults first
    InitWindow(cfg.windowWidth, cfg.windowHeight, cfg.title.c_str());

    int finalW = cfg.windowWidth;
    int finalH = cfg.windowHeight;

    if (cfg.fullscreen) {
        int monitor = GetCurrentMonitor();
        finalW = GetMonitorWidth(monitor);
        finalH = GetMonitorHeight(monitor);

        SetWindowSize(finalW, finalH);
        if (!IsWindowFullscreen()) {
            ToggleFullscreen();
        }
    }

    LOG_INFO("Window created: " + std::to_string(finalW) + "x" + std::to_string(finalH) +
             (cfg.fullscreen ? " (Fullscreen)" : " (Windowed)") + " | " + cfg.title);
}

void Window::Close() { CloseWindow(); }
bool Window::ShouldClose() const { return WindowShouldClose(); }
int Window::GetWidth() const { return GetScreenWidth(); }
int Window::GetHeight() const { return GetScreenHeight(); }
bool Window::IsFullscreen() const { return IsWindowFullscreen(); }

void Window::SetTitle(const std::string& t) { SetWindowTitle(t.c_str()); }

void Window::SetFullscreen(bool fs)
{
    if (fs != IsWindowFullscreen()) ToggleFullscreen();
}

void Window::SetOrientation(bool landscape)
{
#ifdef PLATFORM_ANDROID
    if (landscape)
        SetWindowState(FLAG_WINDOW_RESIZABLE);
    // raylib rotates the surface via the Android NativeActivity orientation flag;
    // the actual lock is in AndroidManifest.xml — this call signals a runtime preference.
#else
    (void)landscape; // no-op on desktop
#endif
}

SafeArea Window::GetSafeArea() const
{
#ifdef PLATFORM_ANDROID
    // Approximate safe area from the difference between monitor size and window size.
    // A proper JNI query would be more accurate but this covers most cases.
    int monitor = GetCurrentMonitor();
    int monW = GetMonitorWidth(monitor);
    int monH = GetMonitorHeight(monitor);
    int winW = GetScreenWidth();
    int winH = GetScreenHeight();
    int insetH = monH - winH;
    int insetW = monW - winW;
    return SafeArea{
        .top    = insetH / 2,
        .bottom = insetH - insetH / 2,
        .left   = insetW / 2,
        .right  = insetW - insetW / 2,
    };
#else
    return SafeArea{};
#endif
}

}  // namespace Zhenzhu
