#include "ui/layout/UILayoutLoader.hpp"
#include "ui/widgets/UIButton.hpp"
#include "ui/widgets/UIImage.hpp"
#include "ui/widgets/UIJoystick.hpp"
#include "ui/widgets/UILabel.hpp"
#include "ui/widgets/UIPanel.hpp"
#include "ui/widgets/UIRadialMenu.hpp"
#include "ui/widgets/UIScrollView.hpp"
#include "ui/widgets/UISlider.hpp"
#include "ui/widgets/UITextInput.hpp"
#include "ui/widgets/UIPageDots.hpp"
#include "ui/widgets/UIProgressBar.hpp"
#include "ui/widgets/UITabs.hpp"
#include "ui/widgets/UIToggle.hpp"
#include "utils/Serializer.hpp"
#include "utils/Logger.hpp"

namespace Zhenzhu {

namespace {
    const Json& J(const void* p) { return *static_cast<const Json*>(p); }

    Anchor ParseAnchor(const std::string& s) {
        static const std::unordered_map<std::string, Anchor> map = {
            {"top_left", Anchor::TopLeft},       {"top_center", Anchor::TopCenter},
            {"top_right", Anchor::TopRight},     {"middle_left", Anchor::MiddleLeft},
            {"center", Anchor::Center},          {"middle_right", Anchor::MiddleRight},
            {"bottom_left", Anchor::BottomLeft}, {"bottom_center", Anchor::BottomCenter},
            {"bottom_right", Anchor::BottomRight}, {"fill", Anchor::Fill},
        };
        auto it = map.find(s);
        if (it == map.end()) { LOG_WARN("UILayout: unknown anchor '" + s + "'"); return Anchor::TopLeft; }
        return it->second;
    }

    Align ParseAlign(const std::string& s) {
        if (s == "start")   return Align::Start;
        if (s == "center")  return Align::Center;
        if (s == "end")     return Align::End;
        if (s == "stretch") return Align::Stretch;
        return Align::Auto;
    }

    // Texture fill keys: "fill" (mode name), "slice": n | [h, v] | [l, t, r, b] (texture px),
    // "textureScale", "fillAlign" [x, y], "tint", "sliceCenter".
    void ApplyFill(TextureFill& f, const UIProps& p) {
        f.mode       = TextureFill::ParseMode(p.String("fill"), f.mode);
        f.border     = p.Inset("slice", f.border);
        f.scale      = p.Float("textureScale", f.scale);
        f.align      = p.Vec("fillAlign", f.align);
        f.tint       = p.Color("tint", f.tint);
        f.fillCenter = p.Bool("sliceCenter", f.fillCenter);
    }

    Justify ParseJustify(const std::string& s) {
        if (s == "center")        return Justify::Center;
        if (s == "end")           return Justify::End;
        if (s == "space_between") return Justify::SpaceBetween;
        if (s == "space_around")  return Justify::SpaceAround;
        if (s == "space_evenly")  return Justify::SpaceEvenly;
        return Justify::Start;
    }
}

// ── UIProps ──────────────────────────────────────────────────────────────────

bool UIProps::Has(const std::string& key) const {
    return J(m_Json).is_object() && J(m_Json).contains(key);
}

std::string UIProps::String(const std::string& key, const std::string& def) const {
    if (!Has(key) || !J(m_Json)[key].is_string()) return def;
    return J(m_Json)[key].get<std::string>();
}

float UIProps::Float(const std::string& key, float def) const {
    if (!Has(key) || !J(m_Json)[key].is_number()) return def;
    return J(m_Json)[key].get<float>();
}

int UIProps::Int(const std::string& key, int def) const {
    if (!Has(key) || !J(m_Json)[key].is_number()) return def;
    return J(m_Json)[key].get<int>();
}

bool UIProps::Bool(const std::string& key, bool def) const {
    if (!Has(key) || !J(m_Json)[key].is_boolean()) return def;
    return J(m_Json)[key].get<bool>();
}

Vec2 UIProps::Vec(const std::string& key, Vec2 def) const {
    if (!Has(key)) return def;
    const Json& v = J(m_Json)[key];
    if (v.is_array() && v.size() >= 2 && v[0].is_number() && v[1].is_number())
        return { v[0].get<float>(), v[1].get<float>() };
    if (v.is_number()) return { v.get<float>(), v.get<float>() };
    return def;
}

Color4 UIProps::Color(const std::string& key, Color4 def) const {
    if (!Has(key)) return def;
    const Json& v = J(m_Json)[key];
    if (v.is_array() && v.size() >= 3) {
        auto c = [&](size_t i, int d) { return (unsigned char)(i < v.size() && v[i].is_number() ? v[i].get<int>() : d); };
        return { c(0, 0), c(1, 0), c(2, 0), c(3, 255) };
    }
    if (v.is_string()) {
        std::string s = v.get<std::string>();
        if ((s.size() == 7 || s.size() == 9) && s[0] == '#') {
            try {
                auto h = [&](size_t i) { return (unsigned char)std::stoi(s.substr(i, 2), nullptr, 16); };
                return { h(1), h(3), h(5), s.size() == 9 ? h(7) : (unsigned char)255 };
            } catch (...) {}
        }
        LOG_WARN("UILayout: bad color '" + s + "' for " + key);
    }
    return def;
}

Edges UIProps::Inset(const std::string& key, Edges def) const {
    if (!Has(key)) return def;
    const Json& v = J(m_Json)[key];
    if (v.is_number()) return Edges(v.get<float>());
    if (v.is_array() && v.size() == 2) return Edges(v[0].get<float>(), v[1].get<float>());
    if (v.is_array() && v.size() == 4)
        return Edges(v[0].get<float>(), v[1].get<float>(), v[2].get<float>(), v[3].get<float>());
    return def;
}

std::vector<std::string> UIProps::Strings(const std::string& key) const {
    std::vector<std::string> out;
    if (!Has(key) || !J(m_Json)[key].is_array()) return out;
    for (const auto& e : J(m_Json)[key])
        if (e.is_string()) out.push_back(e.get<std::string>());
    return out;
}

// ── Loader ───────────────────────────────────────────────────────────────────

UILayoutLoader::UILayoutLoader() {
    Register("node",  [](const UIProps&) { return std::make_unique<UINode>(); });

    Register("panel", [](const UIProps& p) {
        auto n = std::make_unique<UIPanel>();
        n->backgroundColor   = p.Color("color", n->backgroundColor);
        n->drawBackground    = p.Bool("background", true);
        n->backgroundTexture = p.String("texture");
        ApplyFill(n->fill, p);
        n->cornerRadius      = p.Float("cornerRadius", n->cornerRadius);
        n->drawBorder        = p.Has("borderColor") || p.Bool("border", false);
        n->borderColor       = p.Color("borderColor", n->borderColor);
        n->borderThick       = p.Float("borderThick", n->borderThick);
        n->blocksInput       = p.Bool("blocksInput", true);
        return n;
    });

    Register("label", [](const UIProps& p) {
        auto n = std::make_unique<UILabel>(p.String("text"));
        n->fontSize = p.Int("fontSize", 0);
        n->color    = p.Color("color", n->color);
        n->alignX   = p.Float("alignX", 0.f);
        n->alignY   = p.Float("alignY", 0.f);
        n->wrap     = p.Bool("wrap", false);
        n->autoSize = p.Bool("autoSize", true);
        n->rich     = p.Bool("rich", false);
        n->lineGap  = p.Float("lineGap", n->lineGap);
        if (p.String("fit") == "shrink") n->fit = UILabel::Fit::Shrink;
        n->minFontSize = p.Int("minFontSize", n->minFontSize);
        if (!p.String("textKey").empty()) n->SetTextKey(p.String("textKey"));
        return n;
    });

    Register("button", [](const UIProps& p) {
        auto n = std::make_unique<UIButton>(p.String("label"));
        n->fontSize       = p.Int("fontSize", 0);
        if (!p.String("textKey").empty()) n->SetLabelKey(p.String("textKey"));
        n->color          = p.Color("color", n->color);
        n->colorPressed   = p.Color("colorPressed", n->colorPressed);
        n->textColor      = p.Color("textColor", n->textColor);
        n->cornerRadius   = p.Float("cornerRadius", n->cornerRadius);
        n->circular       = p.Bool("circular", false);
        n->toggle         = p.Bool("toggle", false);
        n->toggled        = p.Bool("toggled", false);
        n->repeatInterval = p.Float("repeatInterval", 0.f);
        n->textureNormal  = p.String("texture");
        n->textureHover   = p.String("textureHover");
        n->texturePressed = p.String("texturePressed");
        ApplyFill(n->fill, p);
        n->soundClick     = p.String("soundClick");
        n->soundHover     = p.String("soundHover");
        return n;
    });

    Register("image", [](const UIProps& p) {
        auto n = std::make_unique<UIImage>(p.String("asset"));
        n->tint = p.Color("tint", n->tint);
        ApplyFill(n->fill, p);
        if (p.String("fit") == "contain") n->fill.mode = TextureFill::Mode::Contain;   // old key
        return n;
    });

    Register("slider", [](const UIProps& p) {
        auto n = std::make_unique<UISlider>(p.Float("min", 0.f), p.Float("max", 1.f));
        n->value = p.Float("value", n->minVal);
        n->step  = p.Float("step", 0.f);
        return n;
    });

    Register("scroll", [](const UIProps& p) {
        auto n = std::make_unique<UIScrollView>();
        n->showScrollbar = p.Bool("scrollbar", true);
        std::string d = p.String("direction", "vertical");
        n->direction  = d == "horizontal" ? ScrollAxis::Horizontal : d == "both" ? ScrollAxis::Both : ScrollAxis::Vertical;
        n->paging     = p.Bool("paging", false);
        n->pageSize   = p.Float("pageSize", 0.f);
        n->childPages = p.Bool("childPages", false);
        return n;
    });

    Register("toggle", [](const UIProps& p) {
        auto n = std::make_unique<UIToggle>(p.String("text"), p.Bool("on", false));
        n->style    = p.String("style") == "checkbox" ? UIToggle::Style::Checkbox : UIToggle::Style::Switch;
        n->fontSize = p.Int("fontSize", 0);
        return n;
    });

    Register("progress", [](const UIProps& p) {
        auto n = std::make_unique<UIProgressBar>();
        n->value        = p.Float("value", 1.f);
        n->vertical     = p.Bool("vertical", false);
        n->trail        = p.Bool("trail", false);
        n->maxValue     = p.Float("max", n->maxValue);
        n->text         = p.String("text");
        n->fillColor    = p.Color("fillColor", n->fillColor);
        n->trackColor   = p.Color("trackColor", n->trackColor);
        n->fillTexture  = p.String("fillTexture");
        n->trackTexture = p.String("trackTexture");
        ApplyFill(n->texFill, p);
        return n;
    });

    // Children of "tabs" become its pages; each child's "tabTitle" (or name) is the tab label.
    Register("tabs", [](const UIProps& p) {
        auto n = std::make_unique<UITabs>();
        n->barHeight = p.Float("barHeight", n->barHeight);
        return n;
    });

    // "target": name of a paged scroll view in the same layout (found when first drawn).
    Register("page_dots", [](const UIProps& p) {
        auto n = std::make_unique<UIPageDots>();
        n->targetName = p.String("target");
        return n;
    });

    Register("text_input", [](const UIProps& p) {
        auto n = std::make_unique<UITextInput>(p.String("placeholder"));
        n->text        = p.String("text");
        n->maxLength   = p.Int("maxLength", n->maxLength);
        n->dialogTitle = p.String("dialogTitle");
        return n;
    });

    Register("joystick", [](const UIProps& p) {
        auto n = std::make_unique<UIJoystick>();
        n->mode         = (p.String("mode") == "fixed") ? UIJoystick::Mode::Fixed : UIJoystick::Mode::Floating;
        n->radius       = p.Float("radius", n->radius);
        n->knobRadius   = p.Float("knobRadius", n->knobRadius);
        n->deadzone     = p.Float("deadzone", n->deadzone);
        n->followFinger = p.Bool("followFinger", false);
        n->showWhenIdle = p.Bool("showWhenIdle", true);
        n->idlePosition = p.Vec("idlePosition", n->idlePosition);
        n->axisName     = p.String("axis", n->axisName);
        return n;
    });

    Register("radial", [](const UIProps& p) {
        auto n = std::make_unique<UIRadialMenu>();
        for (const auto& o : p.Strings("options")) n->options.push_back({ o, true });
        n->label       = p.String("label");
        n->radius      = p.Float("radius", n->radius);
        n->innerRadius = p.Float("innerRadius", n->innerRadius);
        n->startAngle  = p.Float("startAngle", n->startAngle);
        n->arc         = p.Float("arc", n->arc);
        n->openDelay   = p.Float("openDelay", n->openDelay);
        n->openAt      = (p.String("openAt") == "finger") ? UIRadialMenu::OpenAt::Finger
                                                          : UIRadialMenu::OpenAt::Trigger;
        return n;
    });
}

void UILayoutLoader::Register(const std::string& type, Factory factory) {
    m_Factories[type] = std::move(factory);
}

std::unique_ptr<UINode> UILayoutLoader::Load(const std::string& path) const {
    Json j = Serializer::LoadFile(path);
    if (j.empty()) {
        LOG_ERROR("UILayout: cannot load " + path);
        return nullptr;
    }
    return Build(&j, path);
}

std::unique_ptr<UINode> UILayoutLoader::FromString(const std::string& json, const std::string& source) const {
    try {
        Json j = Json::parse(json);
        return Build(&j, source);
    } catch (const Json::parse_error& e) {
        LOG_ERROR("UILayout: parse error in " + source + ": " + e.what());
        return nullptr;
    }
}

std::unique_ptr<UINode> UILayoutLoader::Build(const void* json, const std::string& source) const {
    const Json& j = J(json);
    if (!j.is_object()) {
        LOG_ERROR("UILayout: node is not an object in " + source);
        return nullptr;
    }
    UIProps     p(json);
    std::string type = p.String("type", "node");
    auto it = m_Factories.find(type);
    if (it == m_Factories.end()) {
        LOG_ERROR("UILayout: unknown type '" + type + "' in " + source);
        return nullptr;
    }
    std::unique_ptr<UINode> node = it->second(p);
    if (!node) return nullptr;
    ApplyCommon(*node, p);
    ApplyLayout(*node, json);

    if (j.contains("children") && j["children"].is_array()) {
        auto* tabs = dynamic_cast<UITabs*>(node.get());
        for (const auto& c : j["children"]) {
            auto child = Build(&c, source);
            if (!child) continue;
            if (tabs) {
                UIProps cp(&c);
                std::string title = cp.String("tabTitle", child->name);
                tabs->AddPage(title, std::move(child));
            } else {
                node->AddChild(std::move(child));
            }
        }
    }
    return node;
}

void UILayoutLoader::ApplyCommon(UINode& n, const UIProps& p) {
    if (p.Has("name"))     n.name = p.String("name");
    if (p.Has("anchor"))   n.anchor = ParseAnchor(p.String("anchor"));
    if (p.Has("anchorMin") || p.Has("anchorMax")) {
        Vec2 mn = p.Vec("anchorMin", {0.f, 0.f});
        Vec2 mx = p.Vec("anchorMax", mn);
        n.SetAnchors(mn, mx, p.Vec("pivot", mn));
    } else if (p.Has("pivot")) {
        AnchorSpec a = AnchorPreset(n.anchor);
        n.SetAnchors(a.min, a.max, p.Vec("pivot"));
    }
    if (p.Bool("stretch", false)) n.SetStretch(p.Inset("margin"));
    n.position       = p.Vec("position", n.position);
    if (p.Has("size")) {
        // 0 on an axis keeps the widget's default size on that axis.
        Vec2 s = p.Vec("size");
        if (s.x > 0.f) n.size.x = s.x;
        if (s.y > 0.f) n.size.y = s.y;
    }
    n.minSize        = p.Vec("minSize", n.minSize);
    n.margin         = p.Inset("margin", n.margin);
    n.visible        = p.Bool("visible", n.visible);
    n.enabled        = p.Bool("enabled", n.enabled);
    n.grow           = p.Float("grow", n.grow);
    n.alignSelf      = ParseAlign(p.String("alignSelf", "auto"));
    n.ignoreLayout   = p.Bool("ignoreLayout", n.ignoreLayout);
    n.ignoreSafeArea = p.Bool("ignoreSafeArea", n.ignoreSafeArea);
    n.blocksInput    = p.Bool("blocksInput", n.blocksInput);
    n.clipChildren   = p.Bool("clip", n.clipChildren);
    n.fitContent     = p.Bool("fitContent", n.fitContent);

}

void UILayoutLoader::ApplyLayout(UINode& n, const void* json) {
    const Json& j = J(json);
    if (!j.contains("layout") || !j["layout"].is_object()) return;
    UIProps l(&j["layout"]);
    n.useLayout        = l.Bool("enabled", true);
    n.layout.direction = (l.String("direction", "row") == "column") ? FlexDirection::Column
                                                                    : FlexDirection::Row;
    n.layout.spacing   = l.Float("spacing", n.layout.spacing);
    n.layout.padding   = l.Inset("padding", n.layout.padding);
    n.layout.justify   = ParseJustify(l.String("justify", "start"));
    Align a            = ParseAlign(l.String("align", "start"));
    n.layout.align     = (a == Align::Auto) ? Align::Start : a;
    n.layout.wrap      = l.Bool("wrap", false);
}

} // namespace Zhenzhu
