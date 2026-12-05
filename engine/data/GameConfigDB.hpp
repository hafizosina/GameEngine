#pragma once
#include "utils/Serializer.hpp"
#include "utils/Logger.hpp"
#include <unordered_map>
#include <variant>
#include <vector>

namespace Zhenzhu {

// Stores any JSON leaf value (string, int, float, bool) or an array of strings
using ConfigValue = std::variant<std::string, int, float, bool, std::vector<std::string>>;

class GameConfigDB {
public:

    void Init(const Json& j) {
        m_Values.clear();
        FlattenRecursive(j, "");
        LOG_INFO("GameConfigDB loaded: "
            + std::to_string(m_Values.size()) + " entries");
    }

    // Usage: GetFloat("player.speed") → 250.0f
    float GetFloat(const std::string& key, float def = 0.0f) const {
        auto it = m_Values.find(key);
        if (it == m_Values.end()) {
            LOG_WARN("GameConfigDB: key not found: " + key);
            return def;
        }
        if (auto* v = std::get_if<float>(&it->second)) return *v;
        if (auto* v = std::get_if<int>  (&it->second)) return (float)*v;
        return def;
    }

    int GetInt(const std::string& key, int def = 0) const {
        auto it = m_Values.find(key);
        if (it == m_Values.end()) {
            LOG_WARN("GameConfigDB: key not found: " + key);
            return def;
        }
        if (auto* v = std::get_if<int>  (&it->second)) return *v;
        if (auto* v = std::get_if<float>(&it->second)) return (int)*v;
        return def;
    }

    bool GetBool(const std::string& key, bool def = false) const {
        auto it = m_Values.find(key);
        if (it == m_Values.end()) return def;
        if (auto* v = std::get_if<bool>(&it->second)) return *v;
        return def;
    }

    std::string GetString(const std::string& key,
                          const std::string& def = "") const {
        auto it = m_Values.find(key);
        if (it == m_Values.end()) return def;
        if (auto* v = std::get_if<std::string>(&it->second)) return *v;
        return def;
    }

    // Array of strings, e.g. GetStringList("physics.layers"). Non-string items are skipped.
    std::vector<std::string> GetStringList(const std::string& key) const {
        auto it = m_Values.find(key);
        if (it == m_Values.end()) return {};
        if (auto* v = std::get_if<std::vector<std::string>>(&it->second)) return *v;
        return {};
    }

    // Names of the direct children of an object, e.g. ChildKeys("physics.collides") →
    // {"player", "enemy", …}. Unordered.
    std::vector<std::string> ChildKeys(const std::string& prefix) const {
        std::vector<std::string> out;
        const std::string p = prefix + ".";
        for (const auto& [key, val] : m_Values) {
            if (key.compare(0, p.size(), p) != 0) continue;
            std::string child = key.substr(p.size(), key.find('.', p.size()) - p.size());
            bool seen = false;
            for (const auto& c : out) if (c == child) { seen = true; break; }
            if (!seen) out.push_back(std::move(child));
        }
        return out;
    }

private:

    void FlattenRecursive(const Json& node, const std::string& prefix) {
        for (auto& [key, val] : node.items()) {
            std::string fullKey = prefix.empty() ? key : prefix + "." + key;
            if (val.is_object()) {
                FlattenRecursive(val, fullKey);     // go deeper
            } else if (val.is_number_float()) {
                m_Values[fullKey] = val.get<float>();
            } else if (val.is_number_integer()) {
                m_Values[fullKey] = val.get<int>();
            } else if (val.is_boolean()) {
                m_Values[fullKey] = val.get<bool>();
            } else if (val.is_string()) {
                m_Values[fullKey] = val.get<std::string>();
            } else if (val.is_array()) {
                std::vector<std::string> list;
                for (const auto& item : val)
                    if (item.is_string()) list.push_back(item.get<std::string>());
                m_Values[fullKey] = std::move(list);
            }
        }
    }

    std::unordered_map<std::string, ConfigValue> m_Values;
};

} // namespace Zhenzhu
