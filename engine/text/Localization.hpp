#pragma once
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace Zhenzhu {

using TrParams = std::vector<std::pair<std::string, std::string>>;

// Translated strings. One flat JSON file per language: <gameRoot>/config/lang/<code>.json,
// { "menu.play": "Play", "shop.cost": "Costs {n} gold" }.
// Lookup order: current language → "en" → the key itself (warned once per key).
//
//   Tr("menu.play")                       → "Main" in Indonesian
//   Tr("shop.cost", {{"n", "50"}})        → "Costs 50 gold"
//
// Widgets with `textKey` (UILabel, UIButton) re-read their text whenever Version() changes,
// so SetLanguage() switches the whole UI at once.
class Localization {
public:
    // Startup language: the device language on Android when a file for it exists, else
    // `fallback` (settings.json gameplay.language).
    void Init(const std::string& gameRoot, const std::string& fallback);

    bool SetLanguage(const std::string& code);   // false (and unchanged) when the file is missing
    const std::string& Language() const { return m_Lang; }
    bool HasLanguage(const std::string& code) const;
    int  Version() const { return m_Version; }

    std::string Get(const std::string& key, const TrParams& params = {}) const;
    bool        Has(const std::string& key) const;

    static Localization* Instance() { return s_Instance; }
    static std::string   Format(std::string text, const TrParams& params);   // {name} → value

private:
    using Table = std::unordered_map<std::string, std::string>;
    bool LoadTable(const std::string& code, Table& out) const;
    std::string Path(const std::string& code) const;

    std::string m_Root;
    std::string m_Lang = "en";
    Table       m_Current;
    Table       m_English;
    int         m_Version = 1;
    mutable std::unordered_set<std::string> m_Missing;

    static inline Localization* s_Instance = nullptr;
};

// Shorthand; returns the key when no Localization is running (tests, tools).
std::string Tr(const std::string& key, const TrParams& params = {});

} // namespace Zhenzhu
