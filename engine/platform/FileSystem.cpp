#include "platform/FileSystem.hpp"
#include <filesystem>
#include <fstream>
#include <iterator>

#ifdef PLATFORM_ANDROID
  #include <raylib.h>
#endif

namespace Zhenzhu {

// ── WritablePath ─────────────────────────────────────────────────────────────

std::string FileSystem::WritablePath(const std::string& relativePath)
{
#ifdef PLATFORM_ANDROID
    // GetApplicationDirectory() returns the app's internal storage root with a trailing '/'.
    return std::string(GetApplicationDirectory()) + relativePath;
#else
    return relativePath;
#endif
}

// ── ResolvePath ──────────────────────────────────────────────────────────────

std::string FileSystem::ResolvePath(const std::string& relativePath)
{
#ifdef PLATFORM_ANDROID
    // Probe the APK bundle first (real assets + configs bundled at build time).
    int size = 0;
    unsigned char* data = LoadFileData(relativePath.c_str(), &size);
    if (data) {
        UnloadFileData(data);
        return relativePath;  // raylib can open this path directly from the APK
    }
    // Not in APK — must be a file written to internal storage (e.g. baked placeholder).
    return WritablePath(relativePath);
#else
    return relativePath;
#endif
}

// ── Exists ───────────────────────────────────────────────────────────────────

bool FileSystem::Exists(const std::string& relativePath)
{
#ifdef PLATFORM_ANDROID
    // 1. Check APK bundle (real assets, configs).
    int size = 0;
    unsigned char* data = LoadFileData(relativePath.c_str(), &size);
    if (data) {
        UnloadFileData(data);
        return true;
    }
    // 2. Check writable internal storage (baked placeholders written at runtime).
    return std::filesystem::exists(WritablePath(relativePath));
#else
    return std::filesystem::exists(relativePath);
#endif
}

// ── ReadFile ─────────────────────────────────────────────────────────────────

std::string FileSystem::ReadFile(const std::string& relativePath)
{
#ifdef PLATFORM_ANDROID
    // Try the APK bundle first.
    int size = 0;
    unsigned char* data = LoadFileData(relativePath.c_str(), &size);
    if (data) {
        std::string content(reinterpret_cast<char*>(data), size);
        UnloadFileData(data);
        return content;
    }
    // Fall back to writable storage (e.g. a config saved at runtime).
    std::ifstream file(WritablePath(relativePath));
    if (!file.is_open()) return {};
    return std::string(std::istreambuf_iterator<char>(file), {});
#else
    std::ifstream file(relativePath);
    if (!file.is_open()) return {};
    return std::string(std::istreambuf_iterator<char>(file), {});
#endif
}

} // namespace Zhenzhu
