#include "platform/AndroidBridge.hpp"
#include "utils/Logger.hpp"
#include <fstream>
#include <cstdio>

#ifdef PLATFORM_ANDROID
  #include <jni.h>
  #include <android/log.h>
  #include <android_native_app_glue.h>
  extern "C" struct android_app* GetAndroidApp(void);
#endif

namespace Zhenzhu {

#ifdef PLATFORM_ANDROID
// ── JNI plumbing ─────────────────────────────────────────────────────────────
// raylib runs the game loop on the NativeActivity's native thread, which the JVM does not know:
// attach it once (it lives as long as the app). Methods are looked up on the activity object's
// class — FindClass() from a native thread only sees system classes.
namespace {
    JNIEnv* Env() {
        android_app* app = GetAndroidApp();
        if (!app || !app->activity || !app->activity->vm) return nullptr;
        JavaVM* vm  = app->activity->vm;
        JNIEnv* env = nullptr;
        if (vm->GetEnv((void**)&env, JNI_VERSION_1_6) == JNI_EDETACHED) {
            if (vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return nullptr;
        }
        return env;
    }

    jobject Activity() {
        android_app* app = GetAndroidApp();
        return (app && app->activity) ? app->activity->clazz : nullptr;
    }

    bool ClearException(JNIEnv* env, const char* where) {
        if (env->ExceptionCheck()) {
            env->ExceptionDescribe();
            env->ExceptionClear();
            LOG_ERROR(std::string("AndroidBridge: Java exception in ") + where);
            return true;
        }
        return false;
    }

    jmethodID Method(JNIEnv* env, const char* name, const char* sig) {
        jobject act = Activity();
        if (!act) return nullptr;
        jclass    cls = env->GetObjectClass(act);
        jmethodID id  = env->GetMethodID(cls, name, sig);
        env->DeleteLocalRef(cls);
        if (!id) {
            env->ExceptionClear();
            LOG_WARN(std::string("AndroidBridge: method not found: ") + name + " " + sig
                     + " (is the activity com.zhenzhu.engine.ZhenzhuActivity?)");
        }
        return id;
    }

    std::string ToStd(JNIEnv* env, jstring s) {
        if (!s) return {};
        const char* utf = env->GetStringUTFChars(s, nullptr);
        std::string out = utf ? utf : "";
        if (utf) env->ReleaseStringUTFChars(s, utf);
        env->DeleteLocalRef(s);
        return out;
    }

    // Modified-UTF-8 is fine for the ASCII/UTF-8 text we pass (no embedded NULs).
    jstring ToJava(JNIEnv* env, const std::string& s) { return env->NewStringUTF(s.c_str()); }
}
#endif

bool AndroidBridge::IsAvailable() {
#ifdef PLATFORM_ANDROID
    JNIEnv* env = Env();
    if (!env) return false;
    return Method(env, "zzBridgeVersion", "()I") != nullptr;
#else
    return false;
#endif
}

bool AndroidBridge::ShareText(const std::string& subject, const std::string& text) {
#ifdef PLATFORM_ANDROID
    JNIEnv* env = Env();
    if (!env) return false;
    jmethodID m = Method(env, "zzShareText", "(Ljava/lang/String;Ljava/lang/String;)Z");
    if (!m) return false;
    jstring js = ToJava(env, subject), jt = ToJava(env, text);
    jboolean ok = env->CallBooleanMethod(Activity(), m, js, jt);
    env->DeleteLocalRef(js);
    env->DeleteLocalRef(jt);
    return !ClearException(env, "zzShareText") && ok;
#else
    (void)subject; (void)text;
    LOG_INFO("AndroidBridge: share sheet is Android-only; use the saved file instead");
    return false;
#endif
}

std::string AndroidBridge::SaveToDownloads(const std::string& fileName, const std::string& text) {
#ifdef PLATFORM_ANDROID
    JNIEnv* env = Env();
    if (!env) return {};
    jmethodID m = Method(env, "zzSaveToDownloads", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;");
    if (!m) return {};
    jstring jn = ToJava(env, fileName), jt = ToJava(env, text);
    jstring r  = (jstring)env->CallObjectMethod(Activity(), m, jn, jt);
    env->DeleteLocalRef(jn);
    env->DeleteLocalRef(jt);
    if (ClearException(env, "zzSaveToDownloads")) return {};
    return ToStd(env, r);
#else
    std::ofstream f(fileName);
    if (!f.is_open()) return {};
    f << text;
    return fileName;
#endif
}

std::string AndroidBridge::ExternalFilesDir() {
#ifdef PLATFORM_ANDROID
    JNIEnv* env = Env();
    if (!env) return {};
    jmethodID m = Method(env, "zzExternalFilesDir", "()Ljava/lang/String;");
    if (!m) return {};
    jstring r = (jstring)env->CallObjectMethod(Activity(), m);
    if (ClearException(env, "zzExternalFilesDir")) return {};
    return ToStd(env, r);
#else
    return ".";
#endif
}

bool AndroidBridge::RequestTextInput(const std::string& title, const std::string& initial, int maxLength) {
#ifdef PLATFORM_ANDROID
    JNIEnv* env = Env();
    if (!env) return false;
    jmethodID m = Method(env, "zzRequestTextInput", "(Ljava/lang/String;Ljava/lang/String;I)V");
    if (!m) return false;
    jstring jt = ToJava(env, title), ji = ToJava(env, initial);
    env->CallVoidMethod(Activity(), m, jt, ji, (jint)maxLength);
    env->DeleteLocalRef(jt);
    env->DeleteLocalRef(ji);
    return !ClearException(env, "zzRequestTextInput");
#else
    (void)title; (void)initial; (void)maxLength;
    return false;
#endif
}

AndroidBridge::TextInputState AndroidBridge::PollTextInput(std::string& outText) {
#ifdef PLATFORM_ANDROID
    JNIEnv* env = Env();
    if (!env) return TextInputState::Idle;
    static jmethodID mState = nullptr, mTake = nullptr;
    if (!mState) mState = Method(env, "zzTextInputState", "()I");
    if (!mTake)  mTake  = Method(env, "zzTakeTextInput", "()Ljava/lang/String;");
    if (!mState || !mTake) return TextInputState::Idle;

    jint st = env->CallIntMethod(Activity(), mState);
    if (ClearException(env, "zzTextInputState")) return TextInputState::Idle;
    switch (st) {
        case 1: return TextInputState::Pending;
        case 2: {
            outText = ToStd(env, (jstring)env->CallObjectMethod(Activity(), mTake));
            ClearException(env, "zzTakeTextInput");
            return TextInputState::Done;
        }
        case 3:
            env->CallObjectMethod(Activity(), mTake);   // resets state to idle
            ClearException(env, "zzTakeTextInput");
            return TextInputState::Cancelled;
        default: return TextInputState::Idle;
    }
#else
    (void)outText;
    return TextInputState::Idle;
#endif
}

bool AndroidBridge::GetSafeInsets(int& left, int& top, int& right, int& bottom) {
    left = top = right = bottom = 0;
#ifdef PLATFORM_ANDROID
    JNIEnv* env = Env();
    if (!env) return false;
    jmethodID m = Method(env, "zzSafeInsets", "()[I");
    if (!m) return false;
    jintArray arr = (jintArray)env->CallObjectMethod(Activity(), m);
    if (ClearException(env, "zzSafeInsets") || !arr) return false;
    jint v[4] = {0, 0, 0, 0};
    if (env->GetArrayLength(arr) >= 4) env->GetIntArrayRegion(arr, 0, 4, v);
    env->DeleteLocalRef(arr);
    left = v[0]; top = v[1]; right = v[2]; bottom = v[3];
    return true;
#else
    return true;
#endif
}

std::string AndroidBridge::DeviceInfo() {
#ifdef PLATFORM_ANDROID
    JNIEnv* env = Env();
    if (!env) return "android (no JNI)";
    jmethodID m = Method(env, "zzDeviceInfo", "()Ljava/lang/String;");
    if (!m) return "android (bridge missing)";
    jstring r = (jstring)env->CallObjectMethod(Activity(), m);
    if (ClearException(env, "zzDeviceInfo")) return "android (error)";
    return ToStd(env, r);
#elif defined(__linux__)
    return "desktop (linux)";
#else
    return "desktop";
#endif
}

void AndroidBridge::Logcat(const std::string& tag, const std::string& message) {
#ifdef PLATFORM_ANDROID
    __android_log_write(ANDROID_LOG_INFO, tag.c_str(), message.c_str());
#else
    std::printf("[%s] %s\n", tag.c_str(), message.c_str());
#endif
}

namespace { bool s_Haptics = false; }   // off until the theme / game turns it on

void AndroidBridge::SetHapticsEnabled(bool on) { s_Haptics = on; }
bool AndroidBridge::HapticsEnabled() { return s_Haptics; }

void AndroidBridge::Haptic(HapticKind kind) {
#ifdef PLATFORM_ANDROID
    if (!s_Haptics) return;
    JNIEnv* env = Env();
    if (!env) return;
    static jmethodID m = nullptr;
    if (!m) m = Method(env, "zzHaptic", "(I)V");
    if (!m) return;
    env->CallVoidMethod(Activity(), m, (jint)kind);
    ClearException(env, "zzHaptic");
#else
    (void)kind;
#endif
}

void AndroidBridge::Vibrate(int ms) {
#ifdef PLATFORM_ANDROID
    if (!s_Haptics || ms <= 0) return;
    JNIEnv* env = Env();
    if (!env) return;
    static jmethodID m = nullptr;
    if (!m) m = Method(env, "zzVibrate", "(I)V");
    if (!m) return;
    env->CallVoidMethod(Activity(), m, (jint)ms);
    ClearException(env, "zzVibrate");
#else
    (void)ms;
#endif
}

std::string AndroidBridge::Language() {
#ifdef PLATFORM_ANDROID
    JNIEnv* env = Env();
    if (!env) return "";
    static jmethodID m = nullptr;
    if (!m) m = Method(env, "zzLanguage", "()Ljava/lang/String;");
    if (!m) return "";
    std::string lang = ToStd(env, (jstring)env->CallObjectMethod(Activity(), m));
    ClearException(env, "zzLanguage");
    if (lang == "in") lang = "id";          // Java's legacy code for Indonesian
    return lang;
#else
    return "";
#endif
}

} // namespace Zhenzhu
