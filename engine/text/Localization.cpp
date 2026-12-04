#include "text/Localization.hpp"
#include "platform/AndroidBridge.hpp"
#include "platform/FileSystem.hpp"
#include "utils/Logger.hpp"
#include "utils/Serializer.hpp"

namespace Zhenzhu {

std::string Localization::Path(const std::string& code) const {
    return (m_Root.empty() ? std::string("config") : m_Root + "/config") + "/lang/" + code + ".json";
}

bool Localization::HasLanguage(const std::string& code) const {
    return !code.empty() && FileSystem::Exists(Path(code));
}

bool Localization::LoadTable(const std::string& code, Table& out) const {
    if (!HasLanguage(code)) return false;
    Json j = Serializer::LoadFile(Path(code));
    if (!j.is_object()) {
        LOG_WARN("Localization: " + Path(code) + " is not a JSON object");
        return false;
    }
    out.clear();
    for (auto it = j.begin(); it != j.end(); ++it)
        if (it.value().is_string()) out[it.key()] = it.value().get<std::string>();
    return true;
}

void Localization::Init(const std::string& gameRoot, const std::string& fallback) {
    m_Root     = gameRoot;
    s_Instance = this;
    LoadTable("en", m_English);

    std::string device = AndroidBridge::Language();    // "" on desktop
    std::string pick   = HasLanguage(device) ? device : fallback;
    if (!SetLanguage(pick)) SetLanguage("en");
    LOG_INFO("Localization: language '" + m_Lang + "' (device '" + device + "', settings '"
             + fallback + "'), " + std::to_string(m_Current.size()) + " strings");
}

bool Localization::SetLanguage(const std::string& code) {
    Table t;
    if (code == "en" && !m_English.empty()) t = m_English;
    else if (!LoadTable(code, t)) {
        LOG_WARN("Localization: no strings for language '" + code + "'");
        return false;
    }
    m_Current = std::move(t);
    m_Lang    = code;
    m_Missing.clear();
    ++m_Version;
    return true;
}

bool Localization::Has(const std::string& key) const {
    return m_Current.count(key) || m_English.count(key);
}

std::string Localization::Format(std::string s, const TrParams& params) {
    for (const auto& [name, value] : params) {
        std::string tag = "{" + name + "}";
        for (size_t pos = s.find(tag); pos != std::string::npos; pos = s.find(tag, pos + value.size()))
            s.replace(pos, tag.size(), value);
    }
    return s;
}

std::string Localization::Get(const std::string& key, const TrParams& params) const {
    auto it = m_Current.find(key);
    if (it != m_Current.end()) return Format(it->second, params);
    auto en = m_English.find(key);
    if (m_Missing.insert(key).second)
        LOG_WARN("Localization: '" + key + "' missing in '" + m_Lang + "'"
                 + (en != m_English.end() ? " (using en)" : ""));
    return Format(en != m_English.end() ? en->second : key, params);
}

std::string Tr(const std::string& key, const TrParams& params) {
    if (auto* l = Localization::Instance()) return l->Get(key, params);
    return Localization::Format(key, params);
}

} // namespace Zhenzhu
