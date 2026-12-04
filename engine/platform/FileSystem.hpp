#pragma once
#include <string>

namespace Zhenzhu {

// All engine file access goes through this class.
// On Linux:   thin wrapper over std::filesystem + direct paths.
// On Android: routes through raylib's APK asset manager; writes go to internal storage.
class FileSystem {
public:
    // Resolve a game-relative path to an absolute path the platform can read.
    // On Linux  → returns path unchanged.
    // On Android → probes the APK bundle first; if not found, returns WritablePath
    //              (so baked placeholders stored in internal storage resolve correctly).
    static std::string ResolvePath(const std::string& relativePath);

    // Resolve a path to a writable location.
    // On Linux  → returns path unchanged.
    // On Android → prepends GetApplicationDirectory() (internal storage, always writable).
    static std::string WritablePath(const std::string& relativePath);

    // Returns true if the file is accessible for reading on this platform.
    // On Linux  → std::filesystem::exists.
    // On Android → probes APK bundle via LoadFileData, then checks WritablePath on disk.
    static bool Exists(const std::string& relativePath);

    // Read entire file contents as a string.
    // On Linux  → std::ifstream.
    // On Android → LoadFileData (APK bundle), falls back to WritablePath on disk.
    // Returns empty string on failure.
    static std::string ReadFile(const std::string& relativePath);
};

} // namespace Zhenzhu
