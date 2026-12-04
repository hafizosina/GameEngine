#pragma once

namespace Zhenzhu {

enum class PlatformID { Linux, Android };

struct Platform {
#if defined(PLATFORM_ANDROID)
    static constexpr PlatformID Current   = PlatformID::Android;
    static constexpr bool       IsAndroid = true;
    static constexpr bool       IsDesktop = false;
#else
    static constexpr PlatformID Current   = PlatformID::Linux;
    static constexpr bool       IsAndroid = false;
    static constexpr bool       IsDesktop = true;
#endif
};

} // namespace Zhenzhu
