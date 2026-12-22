#pragma once
#include <string>

namespace Zhenzhu {

// Calls into the Java side of the app (android/java/.../ZhenzhuActivity.java) through JNI.
// Everything here is safe to call on desktop: each function has a desktop fallback, noted below.
// Must be called from the main (game) thread.
class AndroidBridge {
public:
    // True on Android when the activity is ZhenzhuActivity (Java helpers available).
    static bool IsAvailable();

    // Android: opens the system share sheet with `text` (send to chat, mail, Drive, copy…).
    // Desktop: logs that sharing is not available. Returns false if it could not be started.
    static bool ShareText(const std::string& subject, const std::string& text);

    // Android: saves `text` as Downloads/<fileName> (MediaStore, Android 10+) and a copy in the
    // app's external files dir (readable with `adb pull`). Returns a human-readable location,
    // empty on failure.
    // Desktop: writes <fileName> in the working directory and returns its path.
    static std::string SaveToDownloads(const std::string& fileName, const std::string& text);

    // Android: path of the app's external files dir copy written by SaveToDownloads (for adb).
    static std::string ExternalFilesDir();

    // Text entry with the phone keyboard: Android opens a native dialog with an edit field
    // (full IME support: any language, autocorrect, emoji). Poll every frame for the result.
    // Desktop: not used (widgets read the physical keyboard); Request returns false.
    static bool RequestTextInput(const std::string& title, const std::string& initial, int maxLength);
    enum class TextInputState { Idle, Pending, Done, Cancelled };
    static TextInputState PollTextInput(std::string& outText);   // Done/Cancelled reset to Idle

    // Insets of display cutouts / system bars over the game surface, in screen pixels.
    // Desktop: all zero. Returns false when unknown.
    static bool GetSafeInsets(int& left, int& top, int& right, int& bottom);

    // One line describing the device: maker, model, Android version, density, screen size.
    // Desktop: "desktop (<os>)".
    static std::string DeviceInfo();

    // Write a line to logcat under `tag` (Android) / stdout (desktop).
    static void Logcat(const std::string& tag, const std::string& message);

    // Touch feedback through the view (no permission; follows the phone's "touch vibration"
    // setting). Tap = light click, Heavy = long-press thump, Tick = very light (sliders, rings).
    enum class HapticKind { Tap = 0, Heavy = 1, Tick = 2 };
    static void Haptic(HapticKind kind);
    static void Vibrate(int milliseconds);          // a real buzz (VIBRATE permission)
    static void SetHapticsEnabled(bool on);         // global switch (theme touch.haptics, default off)
    static bool HapticsEnabled();

    // Device language as a two-letter code ("en", "id", …); "" on desktop.
    static std::string Language();
};

} // namespace Zhenzhu
