#include "LabLog.hpp"
#include "platform/AndroidBridge.hpp"
#include "utils/Logger.hpp"
#include <chrono>
#include <cstdio>
#include <ctime>

namespace Zhenzhu {

namespace {
    constexpr size_t kMaxEvents = 300;

    double Now() {
        using namespace std::chrono;
        return duration<double>(steady_clock::now().time_since_epoch()).count();
    }
}

LabLog::LabLog() : m_Start(Now()) {}

void LabLog::SetTitle(const std::string& title, const std::string& logcatTag) {
    m_Title = title;
    m_Tag   = logcatTag;
}

double LabLog::Elapsed() const { return Now() - m_Start; }

void LabLog::SetInfo(const std::string& key, const std::string& value) {
    for (auto& kv : m_Info)
        if (kv.first == key) { kv.second = value; return; }
    m_Info.push_back({ key, value });
    AndroidBridge::Logcat(m_Tag, "info " + key + " = " + value);
}

void LabLog::SetVerdict(const std::string& test, const std::string& verdict) {
    m_Verdicts[test] = verdict;
    AndroidBridge::Logcat(m_Tag, "verdict [" + test + "] " + verdict);
}

void LabLog::SetStats(const std::string& test, const StatList& stats) {
    m_Stats[test] = stats;
}

std::string LabLog::Verdict(const std::string& test) const {
    auto it = m_Verdicts.find(test);
    return it == m_Verdicts.end() ? "" : it->second;
}

void LabLog::Event(const std::string& line) {
    char stamp[32];
    std::snprintf(stamp, sizeof(stamp), "%8.3f ", Elapsed());
    m_Events.push_back(stamp + line);
    if (m_Events.size() > kMaxEvents) m_Events.pop_front();
    AndroidBridge::Logcat(m_Tag, line);
}

std::string LabLog::Report(const std::vector<std::string>& order) const {
    std::string r;
    r += "# " + m_Title + " report\n\n";

    std::time_t t = std::time(nullptr);
    char date[64];
    std::strftime(date, sizeof(date), "%Y-%m-%d %H:%M:%S", std::localtime(&t));
    r += "- **time:** " + std::string(date) + "\n";
    char dur[32];
    std::snprintf(dur, sizeof(dur), "%.0f s", Elapsed());
    r += "- **session length:** " + std::string(dur) + "\n";
    for (const auto& [k, v] : m_Info) r += "- **" + k + ":** " + v + "\n";

    r += "\n## Results\n\n| # | Test | Verdict |\n|---|---|---|\n";
    int i = 1;
    for (const auto& name : order) {
        std::string v = Verdict(name);
        r += "| " + std::to_string(i++) + " | " + name + " | " + (v.empty() ? "not rated" : v) + " |\n";
    }

    r += "\n## Measurements\n";
    for (const auto& name : order) {
        auto it = m_Stats.find(name);
        if (it == m_Stats.end() || it->second.empty()) continue;
        r += "\n### " + name + "\n";
        for (const auto& [k, v] : it->second) r += "- " + k + ": " + v + "\n";
    }

    if (!m_Note.empty()) r += "\n## Tester note\n\n" + m_Note + "\n";

    r += "\n## Pointer events (last " + std::to_string(m_Events.size()) + ")\n\n```\n";
    for (const auto& e : m_Events) r += e + "\n";
    r += "```\n";

    auto recent = Logger::Recent();
    r += "\n## Engine warnings / errors (" + std::to_string(recent.size()) + ")\n\n```\n";
    for (const auto& e : recent) r += e + "\n";
    r += "```\n";
    return r;
}

} // namespace Zhenzhu
