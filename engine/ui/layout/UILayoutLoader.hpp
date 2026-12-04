#pragma once
#include "ui/core/UINode.hpp"
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace Zhenzhu {

// Read-only view of one node's properties in a layout file (keeps JSON out of widget headers).
class UIProps {
public:
    explicit UIProps(const void* json) : m_Json(json) {}

    bool        Has   (const std::string& key) const;
    std::string String(const std::string& key, const std::string& def = "") const;
    float       Float (const std::string& key, float def = 0.f) const;
    int         Int   (const std::string& key, int def = 0) const;
    bool        Bool  (const std::string& key, bool def = false) const;
    Vec2        Vec   (const std::string& key, Vec2 def = {}) const;      // [x, y]
    Color4      Color (const std::string& key, Color4 def = {}) const;    // "#RRGGBB[AA]" or [r,g,b,a]
    Edges       Inset (const std::string& key, Edges def = {}) const;     // n | [h, v] | [l, t, r, b]
    std::vector<std::string> Strings(const std::string& key) const;

private:
    const void* m_Json;
};

// Builds a UI tree from a JSON layout file, so screens can be arranged without recompiling.
//
//   {
//     "type": "panel", "name": "menu", "anchor": "center", "size": [420, 520],
//     "layout": { "direction": "column", "spacing": 16, "padding": 24, "align": "stretch" },
//     "children": [
//       { "type": "label",  "text": "Settings", "fontSize": 32 },
//       { "type": "button", "name": "play", "label": "Play", "size": [0, 64] }
//     ]
//   }
//
// Code attaches behaviour by name after loading: root->Find<UIButton>("play")->onClick = …
// Types: node, panel, label, button, image, slider, scroll, text_input, joystick, radial.
// A game adds its own widget types with Register() (no engine edit needed).
// Every type accepts the common placement / layout keys — see docs/guide/ui.md.
class UILayoutLoader {
public:
    using Factory = std::function<std::unique_ptr<UINode>(const UIProps&)>;

    UILayoutLoader();   // registers the built-in types

    void Register(const std::string& type, Factory factory);

    // Path is resolved through FileSystem (works inside an APK). nullptr on error (logged).
    std::unique_ptr<UINode> Load(const std::string& path) const;
    std::unique_ptr<UINode> FromString(const std::string& json, const std::string& source = "<string>") const;

private:
    std::unique_ptr<UINode> Build(const void* json, const std::string& source) const;
    static void ApplyCommon(UINode& node, const UIProps& p);
    static void ApplyLayout(UINode& node, const void* json);

    std::unordered_map<std::string, Factory> m_Factories;
};

} // namespace Zhenzhu
