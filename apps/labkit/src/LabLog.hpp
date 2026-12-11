#pragma once
#include <deque>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace Zhenzhu {

using StatList = std::vector<std::pair<std::string, std::string>>;

// Everything a lab records, formatted as a Markdown report the tester sends back.
// Every verdict and pointer event is also written to logcat (the app's tag, e.g. ZhenzhuUILab)
// so a connected phone can be followed live with:  adb logcat -s ZhenzhuUILab
class LabLog {
public:
    LabLog();

    // Report heading ("Zhenzhu UI Lab") and logcat tag ("ZhenzhuUILab"). Call before logging.
    void SetTitle(const std::string& title, const std::string& logcatTag);

    void SetInfo   (const std::string& key, const std::string& value);
    void SetVerdict(const std::string& test, const std::string& verdict);
    void SetStats  (const std::string& test, const StatList& stats);
    void SetNote   (const std::string& note) { m_Note = note; }
    void Event     (const std::string& line);

    std::string Verdict(const std::string& test) const;
    std::string Report(const std::vector<std::string>& testOrder) const;
    double      Elapsed() const;

private:
    StatList                           m_Info;
    std::map<std::string, std::string> m_Verdicts;
    std::map<std::string, StatList>    m_Stats;
    std::deque<std::string>            m_Events;
    std::string                        m_Note;
    std::string                        m_Title = "Zhenzhu Lab";
    std::string                        m_Tag   = "ZhenzhuLab";
    double                             m_Start = 0.0;
};

} // namespace Zhenzhu
