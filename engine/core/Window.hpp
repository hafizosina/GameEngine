#pragma once
#include "EngineConfig.hpp"
#include <string>

namespace Zhenzhu {

struct SafeArea {
    int top    = 0;
    int bottom = 0;
    int left   = 0;
    int right  = 0;
};

class Window {
public:
    void Create(const EngineConfig& config);
    void Close();

    bool ShouldClose() const;
    void SetTitle(const std::string& title);
    void SetFullscreen(bool fullscreen);

    // Android: requests landscape/portrait orientation. No-op on desktop.
    void SetOrientation(bool landscape);

    // Pixel insets of the device safe area (display cutout / camera hole, system bars),
    // queried from Android through AndroidBridge. Always {0,0,0,0} on desktop.
    SafeArea GetSafeArea() const;

    int  GetWidth()  const;
    int  GetHeight() const;
    bool IsFullscreen() const;

private:
    // Android safe-area cache (see GetSafeArea)
    mutable SafeArea m_SafeCache{};
    mutable int      m_SafeW    = -1;
    mutable int      m_SafeH    = -1;
    mutable double   m_SafeTime = -10.0;
};

} // namespace Zhenzhu
