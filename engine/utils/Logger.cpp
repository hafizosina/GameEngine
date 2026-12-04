#include "Logger.hpp"
#include <spdlog/sinks/base_sink.h>
#include <deque>
#include <mutex>
#include <spdlog/spdlog.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/sinks/basic_file_sink.h>
#ifdef PLATFORM_ANDROID
  #include <spdlog/sinks/android_sink.h>
  #include "platform/FileSystem.hpp"
#endif

namespace Zhenzhu {

namespace {
    // Last warnings / errors, kept for in-app diagnostics (e.g. the UI Lab log export).
    std::mutex               s_RecentMutex;
    std::deque<std::string>  s_Recent;
    constexpr size_t         kRecentMax = 200;

    class RecentSink : public spdlog::sinks::base_sink<std::mutex> {
    protected:
        void sink_it_(const spdlog::details::log_msg& msg) override {
            if (msg.level < spdlog::level::warn) return;
            std::string line = std::string(spdlog::level::to_string_view(msg.level).data(),
                                           spdlog::level::to_string_view(msg.level).size())
                             + ": " + std::string(msg.payload.data(), msg.payload.size());
            std::lock_guard<std::mutex> lock(s_RecentMutex);
            s_Recent.push_back(std::move(line));
            if (s_Recent.size() > kRecentMax) s_Recent.pop_front();
        }
        void flush_() override {}
    };
}

std::vector<std::string> Logger::Recent() {
    std::lock_guard<std::mutex> lock(s_RecentMutex);
    return { s_Recent.begin(), s_Recent.end() };
}

void Logger::Init(const std::string& logFile) {
    std::vector<spdlog::sink_ptr> sinks;

#ifdef PLATFORM_ANDROID
    // stdout goes nowhere on Android: log to logcat (adb logcat -s Zhenzhu).
    sinks.push_back(std::make_shared<spdlog::sinks::android_sink_mt>("Zhenzhu"));
    // The working directory is not writable; the file goes to internal storage.
    std::string filePath = logFile.empty() ? "" : FileSystem::WritablePath(logFile);
#else
    // Console sink — colored output
    auto consoleSink = std::make_shared
        <spdlog::sinks::stdout_color_sink_mt>();
    consoleSink->set_pattern("[%H:%M:%S] [%^%l%$] %v");
    sinks.push_back(consoleSink);
    std::string filePath = logFile;
#endif

    // Optional file sink. A file that cannot be opened must not take the app down.
    if (!filePath.empty()) {
        try {
            sinks.push_back(std::make_shared<spdlog::sinks::basic_file_sink_mt>(filePath, true));
        } catch (const spdlog::spdlog_ex&) {
            // keep the other sinks
        }
    }

    // In-memory tail for tools that show or export recent warnings (Logger::Recent).
    sinks.push_back(std::make_shared<RecentSink>());

    auto logger = std::make_shared<spdlog::logger>
        ("Zhenzhu", sinks.begin(), sinks.end());
    spdlog::set_default_logger(logger);
    spdlog::set_level(spdlog::level::debug);
}

void Logger::Shutdown() { spdlog::shutdown(); }
void Logger::Info (const std::string& m) { spdlog::info(m);  }
void Logger::Warn (const std::string& m) { spdlog::warn(m);  }
void Logger::Error(const std::string& m) { spdlog::error(m); }
void Logger::Debug(const std::string& m) { spdlog::debug(m); }

} // namespace Zhenzhu
