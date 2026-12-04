#include "platform/FileSystem.hpp"
#include <filesystem>
#include <fstream>
#include <iterator>

#ifdef PLATFORM_ANDROID
  #include <android/asset_manager.h>
  #include <android_native_app_glue.h>
  extern "C" struct android_app* GetAndroidApp(void);
#endif

namespace Zhenzhu {

#ifdef PLATFORM_ANDROID
namespace {
    // Files inside the APK are read with the activity's AAssetManager directly, NOT with
    // raylib's LoadFileData: raylib only sets up its asset manager in InitWindow(), and the
    // engine reads its config (settings.json → window size) before the window exists.
    // Using raylib here crashed on launch (null mutex in AAssetManager_open).
    AAssetManager* Assets() {
        android_app* app = GetAndroidApp();
        return (app && app->activity) ? app->activity->assetManager : nullptr;
    }

    bool ReadAsset(const std::string& path, std::string* out) {
        AAssetManager* am = Assets();
        if (!am) return false;
        AAsset* a = AAssetManager_open(am, path.c_str(), AASSET_MODE_BUFFER);
        if (!a) return false;
        if (out) {
            const void* buf = AAsset_getBuffer(a);
            off_t       len = AAsset_getLength(a);
            if (buf) out->assign(static_cast<const char*>(buf), (size_t)len);
            else     out->clear();
        }
        AAsset_close(a);
        return true;
    }
}
#endif

// ── WritablePath ─────────────────────────────────────────────────────────────

std::string FileSystem::WritablePath(const std::string& relativePath)
{
#ifdef PLATFORM_ANDROID
    // The app's private internal storage (/data/user/0/<package>/files). raylib's
    // GetApplicationDirectory() is NOT this on Android: it returns the directory of the
    // process binary (/system/bin/), which is read-only.
    static const std::string root = [] {
        android_app* app = GetAndroidApp();
        const char*  dir = (app && app->activity) ? app->activity->internalDataPath : nullptr;
        return dir ? std::string(dir) + "/" : std::string();
    }();
    std::string path = root + relativePath;
    // Callers write straight to this path: make sure its directory exists.
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
    return path;
#else
    return relativePath;
#endif
}

// ── ResolvePath ──────────────────────────────────────────────────────────────

std::string FileSystem::ResolvePath(const std::string& relativePath)
{
    // Both platforms: raylib resolves it. On Android its fopen tries the APK and then
    // internal storage, which is exactly where baked placeholders live.
    return relativePath;
}

std::string FileSystem::RaylibPath(const std::string& path)
{
#ifdef PLATFORM_ANDROID
    static const std::string root = WritablePath("");   // "<internalDataPath>/"
    if (!root.empty() && path.rfind(root, 0) == 0) return path.substr(root.size());
#endif
    return path;
}

// ── Exists ───────────────────────────────────────────────────────────────────

bool FileSystem::Exists(const std::string& relativePath)
{
#ifdef PLATFORM_ANDROID
    // 1. Check APK bundle (real assets, configs).
    if (ReadAsset(relativePath, nullptr)) return true;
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
    std::string content;
    if (ReadAsset(relativePath, &content)) return content;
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
