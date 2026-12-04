#include "Window.hpp"
#include "utils/Logger.hpp"
#include "platform/AndroidBridge.hpp"
#include <raylib.h>

namespace Zhenzhu {

void Window::Create(const EngineConfig& cfg)
{
    SetTargetFPS(cfg.targetFPS);

    unsigned int flags = 0;
    if (cfg.vsync)     flags |= FLAG_VSYNC_HINT;
    if (cfg.resizable) flags |= FLAG_WINDOW_RESIZABLE;
    if (flags) SetConfigFlags(flags);

#ifdef PLATFORM_ANDROID
    // 0 x 0 = use the device's native resolution. With a fixed size raylib renders at that
    // size and the system stretches it to the display (blurry UI, touch scaled). The game
    // world is still drawn at its fixed virtual resolution by Renderer2D (letterbox).
    InitWindow(0, 0, cfg.title.c_str());
    LOG_INFO("Window created: " + std::to_string(GetScreenWidth()) + "x"
             + std::to_string(GetScreenHeight()) + " (Android native) | " + cfg.title);
    // raylib 5.0 keeps the size of the first surface forever. The activity holds the surface
    // back until it is landscape (ZhenzhuActivity.surfaceCreated); if one still slips through,
    // say so loudly instead of showing a stretched / blank screen without a clue.
    if (GetScreenWidth() < GetScreenHeight())
        LOG_ERROR("Window: surface is portrait but the app is landscape — rendering will be "
                  "stretched. Restart the app and report this.");
    return;
#endif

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
    // Asked from Java (display cutout / system bars). A JNI call per frame is wasteful, so the
    // value is cached and refreshed when the surface size changes or every second (insets can
    // change after rotation or when the activity re-enters immersive mode).
    int    w   = GetScreenWidth();
    int    h   = GetScreenHeight();
    double now = GetTime();
    if (w != m_SafeW || h != m_SafeH || now - m_SafeTime > 1.0) {
        int l = 0, t = 0, r = 0, b = 0;
        if (AndroidBridge::GetSafeInsets(l, t, r, b))
            m_SafeCache = SafeArea{ .top = t, .bottom = b, .left = l, .right = r };
        m_SafeW    = w;
        m_SafeH    = h;
        m_SafeTime = now;
    }
    return m_SafeCache;
#else
    return SafeArea{};
#endif
}

}  // namespace Zhenzhu
