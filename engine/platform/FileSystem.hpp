#pragma once
#include <string>

namespace Zhenzhu {

// All engine file access goes through this class.
// On Linux:   thin wrapper over std::filesystem + direct paths.
// On Android: routes through raylib's APK asset manager; writes go to internal storage.
class FileSystem {
public:
    // Path to hand to raylib loaders (LoadTexture, LoadSound, LoadFontEx, …).
    // On Linux  → returns path unchanged.
    // On Android → returns the relative path unchanged as well: raylib's fopen reads the APK
    //              first and then falls back to internal storage by itself (baked placeholders).
    //              An absolute path would break, because raylib prefixes internal storage.
    static std::string ResolvePath(const std::string& relativePath);

    // Convert a path for raylib calls that read or WRITE internal storage (ExportImage,
    // SaveFileText, …). On Android raylib prefixes `internalDataPath/` to every write, so a
    // WritablePath() result must be made relative again. Identity on desktop and for paths
    // outside internal storage.
    static std::string RaylibPath(const std::string& path);

    // Resolve a path to a writable location.
    // On Linux  → returns path unchanged.
    // On Android → absolute path in the app's internal storage (internalDataPath); creates the
    //              parent directories. For std:: file APIs; raylib needs RaylibPath() of it.
    static std::string WritablePath(const std::string& relativePath);

    // Returns true if the file is accessible for reading on this platform.
    // On Linux  → std::filesystem::exists.
    // On Android → probes the APK bundle (AAssetManager), then checks WritablePath on disk.
    static bool Exists(const std::string& relativePath);

    // Read entire file contents as a string.
    // On Linux  → std::ifstream.
    // On Android → APK bundle (AAssetManager), falls back to WritablePath on disk.
    // Returns empty string on failure.
    static std::string ReadFile(const std::string& relativePath);
};

} // namespace Zhenzhu
