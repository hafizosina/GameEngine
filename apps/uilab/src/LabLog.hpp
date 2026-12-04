#pragma once
#include <deque>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace Zhenzhu {

using StatList = std::vector<std::pair<std::string, std::string>>;

// Everything the UI Lab records, formatted as a Markdown report the tester sends back.
// Every verdict and pointer event is also written to logcat (tag ZhenzhuUILab) so a connected
// phone can be followed live with:  adb logcat -s ZhenzhuUILab
class LabLog {
public:
    LabLog();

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
    double                             m_Start = 0.0;
};

} // namespace Zhenzhu
