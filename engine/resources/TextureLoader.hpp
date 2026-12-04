#pragma once
#include <string>
#include <raylib.h>

namespace Zhenzhu {

class TextureLoader {
public:
    Texture2D Load(const std::string& path);
    void Unload(Texture2D texture);          // no-op for the shared fallback

    // One shared magenta/black checker, created on first use. Every missing texture gets this
    // same GPU texture, so a missing ID loaded per spawn costs nothing. Freed by ReleaseFallback.
    Texture2D FallbackTexture();
    bool      IsFallback(Texture2D t) const { return m_Fallback.id != 0 && t.id == m_Fallback.id; }
    void      ReleaseFallback();

private:
    Texture2D m_Fallback = {};
};

} // namespace Zhenzhu
