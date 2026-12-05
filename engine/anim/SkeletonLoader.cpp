#include "anim/SkeletonLoader.hpp"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace Zhenzhu {

namespace {

using Json = nlohmann::json;

// Collects messages; every one is prefixed with the asset ID by the caller's logger.
struct Ctx {
    const std::string&       id;
    SkeletonLoadResult&      out;
    void Error(const std::string& m) { out.errors.push_back("skeleton '" + id + "': " + m); }
    void Warn (const std::string& m) { out.warnings.push_back("skeleton '" + id + "': " + m); }
};

// Optional number field; wrong type = error, absent = default.
float Num(Ctx& c, const Json& o, const char* key, float def, const std::string& where) {
    auto it = o.find(key);
    if (it == o.end() || it->is_null()) return def;
    if (!it->is_number()) { c.Error(where + ": '" + key + "' must be a number"); return def; }
    return it->get<float>();
}

bool Bool(Ctx& c, const Json& o, const char* key, bool def, const std::string& where) {
    auto it = o.find(key);
    if (it == o.end() || it->is_null()) return def;
    if (!it->is_boolean()) { c.Error(where + ": '" + key + "' must be true or false"); return def; }
    return it->get<bool>();
}

std::string Str(Ctx& c, const Json& o, const char* key, const std::string& where) {
    auto it = o.find(key);
    if (it == o.end() || it->is_null()) return {};
    if (!it->is_string()) { c.Error(where + ": '" + key + "' must be a string"); return {}; }
    return it->get<std::string>();
}

int HexDigit(char ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

// "#RRGGBB" or "#RRGGBBAA".
bool ParseColor(const std::string& s, Color4& out) {
    if ((s.size() != 7 && s.size() != 9) || s[0] != '#') return false;
    unsigned char v[4] = { 0, 0, 0, 255 };
    for (size_t i = 0; i < (s.size() - 1) / 2; ++i) {
        int hi = HexDigit(s[1 + i * 2]), lo = HexDigit(s[2 + i * 2]);
        if (hi < 0 || lo < 0) return false;
        v[i] = (unsigned char)(hi * 16 + lo);
    }
    out = { v[0], v[1], v[2], v[3] };
    return true;
}

Color4 ColorField(Ctx& c, const Json& o, const char* key, Color4 def, const std::string& where) {
    std::string s = Str(c, o, key, where);
    if (s.empty()) return def;
    Color4 col;
    if (!ParseColor(s, col)) { c.Error(where + ": bad colour '" + s + "' (want #RRGGBB or #RRGGBBAA)"); return def; }
    return col;
}

AnimCurve CurveField(Ctx& c, const Json& key, const std::string& where) {
    auto it = key.find("curve");
    if (it == key.end() || it->is_null()) return AnimCurve::Linear();
    if (it->is_string()) {
        const std::string s = it->get<std::string>();
        if (s == "linear")  return AnimCurve::Linear();
        if (s == "stepped") return AnimCurve::Stepped();
        c.Error(where + ": unknown curve '" + s + "' (linear, stepped or [cx1, cy1, cx2, cy2])");
        return AnimCurve::Linear();
    }
    if (it->is_array() && it->size() == 4 && std::all_of(it->begin(), it->end(),
                                                         [](const Json& v) { return v.is_number(); })) {
        float x1 = (*it)[0].get<float>(), y1 = (*it)[1].get<float>();
        float x2 = (*it)[2].get<float>(), y2 = (*it)[3].get<float>();
        if (x1 < 0.f || x1 > 1.f || x2 < 0.f || x2 > 1.f) {
            c.Warn(where + ": bezier cx1 / cx2 clamped to 0..1");
            x1 = std::clamp(x1, 0.f, 1.f);
            x2 = std::clamp(x2, 0.f, 1.f);
        }
        return AnimCurve::Bezier(x1, y1, x2, y2);
    }
    c.Error(where + ": 'curve' must be \"linear\", \"stepped\" or [cx1, cy1, cx2, cy2]");
    return AnimCurve::Linear();
}

bool ParseInherit(const std::string& s, BoneInherit& out) {
    if (s.empty() || s == "normal")       { out = BoneInherit::Normal;              return true; }
    if (s == "onlyTranslation")           { out = BoneInherit::OnlyTranslation;     return true; }
    if (s == "noRotation")                { out = BoneInherit::NoRotation;          return true; }
    if (s == "noScale")                   { out = BoneInherit::NoScale;             return true; }
    if (s == "noScaleOrReflection")       { out = BoneInherit::NoScaleOrReflection; return true; }
    return false;
}

// Key times: present, ≥ 0, strictly increasing (or non-decreasing for events).
bool KeyTime(Ctx& c, const Json& key, float prev, bool first, bool allowEqual, const std::string& where,
             float& out) {
    out = Num(c, key, "time", 0.f, where);
    if (out < 0.f) { c.Error(where + ": negative key time"); return false; }
    if (!first && (allowEqual ? out < prev : out <= prev)) {
        c.Error(where + ": keys out of order (time " + std::to_string(out) + " after "
                + std::to_string(prev) + ")");
        return false;
    }
    return true;
}

const Json* ArrayField(Ctx& c, const Json& o, const char* key, const std::string& where) {
    auto it = o.find(key);
    if (it == o.end() || it->is_null()) return nullptr;
    if (!it->is_array()) { c.Error(where + ": '" + key + "' must be an array"); return nullptr; }
    return &*it;
}

const Json* ObjectField(Ctx& c, const Json& o, const char* key, const std::string& where) {
    auto it = o.find(key);
    if (it == o.end() || it->is_null()) return nullptr;
    if (!it->is_object()) { c.Error(where + ": '" + key + "' must be an object"); return nullptr; }
    return &*it;
}

int InternName(SkeletonData& d, const std::string& n) {
    int i = d.FindAttachmentName(n);
    if (i >= 0) return i;
    d.attachmentNames.push_back(n);
    return (int)d.attachmentNames.size() - 1;
}

// ── bones ────────────────────────────────────────────────────────────────────

void LoadBones(Ctx& c, const Json& root, SkeletonData& d) {
    const Json* arr = ArrayField(c, root, "bones", "bones");
    if (!arr || arr->empty()) { c.Error("no bones"); return; }

    struct Raw { BoneData bone; std::string parentName; int parent = -1; };
    std::vector<Raw> raw;
    std::unordered_map<std::string, int> byName;
    for (size_t i = 0; i < arr->size(); ++i) {
        const Json& b = (*arr)[i];
        std::string where = "bones[" + std::to_string(i) + "]";
        if (!b.is_object()) { c.Error(where + " must be an object"); continue; }
        Raw r;
        r.bone.name = Str(c, b, "name", where);
        if (r.bone.name.empty()) { c.Error(where + ": missing 'name'"); continue; }
        where = "bone '" + r.bone.name + "'";
        if (byName.count(r.bone.name)) { c.Error(where + ": duplicate name"); continue; }
        r.parentName       = Str(c, b, "parent", where);
        r.bone.length      = Num(c, b, "length", 0.f, where);
        BoneTransform& s   = r.bone.setup;
        s.x        = Num(c, b, "x", 0.f, where);
        s.y        = Num(c, b, "y", 0.f, where);
        s.rotation = Num(c, b, "rotation", 0.f, where);
        s.scaleX   = Num(c, b, "scaleX", 1.f, where);
        s.scaleY   = Num(c, b, "scaleY", 1.f, where);
        s.shearX   = Num(c, b, "shearX", 0.f, where);
        s.shearY   = Num(c, b, "shearY", 0.f, where);
        const std::string inh = Str(c, b, "inherit", where);
        if (!ParseInherit(inh, r.bone.inherit))
            c.Error(where + ": unknown inherit '" + inh + "' (normal, onlyTranslation, noRotation, "
                    "noScale, noScaleOrReflection)");
        byName[r.bone.name] = (int)raw.size();
        raw.push_back(std::move(r));
    }

    bool parentsOk = true;
    for (Raw& r : raw) {
        if (r.parentName.empty()) continue;
        auto it = byName.find(r.parentName);
        if (it == byName.end()) {
            c.Error("bone '" + r.bone.name + "': parent '" + r.parentName + "' does not exist");
            parentsOk = false;
        } else if (it->second == (int)(&r - raw.data())) {
            c.Error("bone '" + r.bone.name + "' is its own parent");
            parentsOk = false;
        } else {
            r.parent = it->second;
        }
    }
    if (!parentsOk) return;

    // Parent-first order (stable: file order wherever possible). Whatever cannot be placed after
    // its parent is part of a cycle.
    std::vector<int> newIndex(raw.size(), -1);
    bool progress = true;
    while (progress) {
        progress = false;
        for (size_t i = 0; i < raw.size(); ++i) {
            if (newIndex[i] >= 0) continue;
            const int p = raw[i].parent;
            if (p >= 0 && newIndex[(size_t)p] < 0) continue;
            newIndex[i] = (int)d.bones.size();
            BoneData b = raw[i].bone;
            b.parent   = (int16_t)(p >= 0 ? newIndex[(size_t)p] : -1);
            d.bones.push_back(std::move(b));
            progress = true;
        }
    }
    if (d.bones.size() != raw.size()) {
        std::string names;
        for (size_t i = 0; i < raw.size(); ++i)
            if (newIndex[i] < 0) names += (names.empty() ? "" : ", ") + raw[i].bone.name;
        c.Error("bone parent cycle: " + names);
    }
}

// ── IK constraints ──────────────────────────────────────────────────────────

bool IsDescendantOrSelf(const SkeletonData& d, int bone, int ancestor) {
    for (int b = bone; b >= 0; b = d.bones[(size_t)b].parent)
        if (b == ancestor) return true;
    return false;
}

void LoadIk(Ctx& c, const Json& root, SkeletonData& d) {
    const Json* arr = ArrayField(c, root, "ik", "ik");
    if (!arr) return;
    for (size_t i = 0; i < arr->size(); ++i) {
        const Json& j = (*arr)[i];
        std::string where = "ik[" + std::to_string(i) + "]";
        if (!j.is_object()) { c.Error(where + " must be an object"); continue; }
        IkConstraintData ik;
        ik.name = Str(c, j, "name", where);
        if (ik.name.empty()) { c.Error(where + ": missing 'name'"); continue; }
        where = "ik '" + ik.name + "'";
        if (d.FindIk(ik.name) >= 0) { c.Error(where + ": duplicate name"); continue; }

        const Json* bones = ArrayField(c, j, "bones", where);
        if (!bones || bones->empty() || bones->size() > 2) {
            c.Error(where + ": 'bones' must list 1 bone (aim) or 2 bones (parent, child)");
            continue;
        }
        bool ok = true;
        for (size_t k = 0; k < bones->size(); ++k) {
            const Json& n = (*bones)[k];
            const int b = n.is_string() ? d.FindBone(n.get<std::string>()) : -1;
            if (b < 0) { c.Error(where + ": unknown bone " + n.dump()); ok = false; break; }
            ik.bones[k] = (int16_t)b;
        }
        if (!ok) continue;
        const BoneData& A = d.bones[(size_t)ik.bones[0]];
        if (ik.IsTwoBone()) {
            const BoneData& B = d.bones[(size_t)ik.bones[1]];
            if (B.parent != ik.bones[0]) {
                c.Error(where + ": '" + B.name + "' must be a direct child of '" + A.name + "'");
                continue;
            }
            if (B.length <= 0.f) {
                c.Error(where + ": '" + B.name + "' needs a 'length' (its tip is what reaches the target)");
                continue;
            }
            if (std::fabs(B.setup.x) + std::fabs(B.setup.y) <= 0.f)
                c.Warn(where + ": '" + B.name + "' sits on '" + A.name + "''s origin; the chain cannot bend");
        }
        for (int k = 0; k < 2; ++k)
            if (ik.bones[k] >= 0 && d.bones[(size_t)ik.bones[k]].inherit != BoneInherit::Normal)
                c.Warn(where + ": bone '" + d.bones[(size_t)ik.bones[k]].name
                       + "' does not inherit 'normal'; IK assumes it (results may be off)");

        const std::string target = Str(c, j, "target", where);
        if (!target.empty()) {
            const int t = d.FindBone(target);
            if (t < 0) { c.Error(where + ": unknown target bone '" + target + "'"); continue; }
            if (IsDescendantOrSelf(d, t, ik.bones[0])) {
                c.Error(where + ": target '" + target + "' is moved by the constraint itself (it is '"
                        + A.name + "' or below it)");
                continue;
            }
            ik.target = (int16_t)t;
        }
        ik.mix = Num(c, j, "mix", 1.f, where);
        if (ik.mix < 0.f || ik.mix > 1.f) {
            c.Warn(where + ": 'mix' clamped to 0..1");
            ik.mix = std::clamp(ik.mix, 0.f, 1.f);
        }
        ik.bendPositive = Bool(c, j, "bendPositive", true, where);
        ik.stretch      = Bool(c, j, "stretch", false, where);
        ik.compress     = Bool(c, j, "compress", false, where);
        ik.uniform      = Bool(c, j, "uniform", false, where);
        ik.maxStretch   = Num(c, j, "maxStretch", 0.f, where);
        if (ik.maxStretch < 0.f) { c.Error(where + ": 'maxStretch' must be >= 0 (0 = no cap)"); continue; }
        if (ik.compress && ik.IsTwoBone())
            c.Warn(where + ": 'compress' applies to one-bone IK only (ignored)");
        if ((ik.stretch || ik.compress) && !ik.IsTwoBone() && A.length <= 0.f)
            c.Warn(where + ": stretch / compress need a 'length' on '" + A.name + "' (ignored)");
        ik.order = (int)Num(c, j, "order", (float)i, where);
        d.ik.push_back(std::move(ik));
    }
    std::stable_sort(d.ik.begin(), d.ik.end(),
                     [](const IkConstraintData& x, const IkConstraintData& y) { return x.order < y.order; });
}

// ── slots ────────────────────────────────────────────────────────────────────

// Setup attachment names are interned here and checked against the skins later.
void LoadSlots(Ctx& c, const Json& root, SkeletonData& d, std::vector<std::string>& setupNames) {
    const Json* arr = ArrayField(c, root, "slots", "slots");
    if (!arr) return;
    for (size_t i = 0; i < arr->size(); ++i) {
        const Json& s = (*arr)[i];
        std::string where = "slots[" + std::to_string(i) + "]";
        if (!s.is_object()) { c.Error(where + " must be an object"); continue; }
        SlotData slot;
        slot.name = Str(c, s, "name", where);
        if (slot.name.empty()) { c.Error(where + ": missing 'name'"); continue; }
        where = "slot '" + slot.name + "'";
        if (d.FindSlot(slot.name) >= 0) { c.Error(where + ": duplicate name"); continue; }
        const std::string bone = Str(c, s, "bone", where);
        const int bi = d.FindBone(bone);
        if (bi < 0) { c.Error(where + ": unknown bone '" + bone + "'"); continue; }
        slot.bone  = (uint16_t)bi;
        slot.color = ColorField(c, s, "color", slot.color, where);
        const std::string att = Str(c, s, "attachment", where);
        slot.attachment = att.empty() ? -1 : (int16_t)InternName(d, att);
        setupNames.push_back(att);
        d.slots.push_back(std::move(slot));
    }
}

// ── skins ────────────────────────────────────────────────────────────────────

void LoadRegion(Ctx& c, const Json& a, const std::string& where, const SkeletonTextureResolver& textures,
                RegionAttachment& r) {
    const std::string tex = Str(c, a, "texture", where);
    if (tex.empty()) { c.Error(where + ": missing 'texture' (asset ID)"); return; }
    SkeletonTexture t = textures ? textures(tex) : SkeletonTexture{ {}, {}, true };
    if (t.missing) c.Warn(where + ": texture '" + tex + "' is missing (draws the fallback)");
    r.texture = t.handle;

    r.src = { 0.f, 0.f, t.size.x, t.size.y };
    if (auto it = a.find("src"); it != a.end() && !it->is_null()) {
        if (!it->is_array() || it->size() != 4 ||
            !std::all_of(it->begin(), it->end(), [](const Json& v) { return v.is_number(); })) {
            c.Error(where + ": 'src' must be [x, y, w, h] in texture pixels");
        } else {
            r.src = { (*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>(), (*it)[3].get<float>() };
        }
    }
    r.x        = Num(c, a, "x", 0.f, where);
    r.y        = Num(c, a, "y", 0.f, where);
    r.rotation = Num(c, a, "rotation", 0.f, where);
    r.scaleX   = Num(c, a, "scaleX", 1.f, where);
    r.scaleY   = Num(c, a, "scaleY", 1.f, where);
    r.width    = Num(c, a, "width",  std::fabs(r.src.w), where);
    r.height   = Num(c, a, "height", std::fabs(r.src.h), where);
    r.color    = ColorField(c, a, "color", r.color, where);
    if (auto it = a.find("pivot"); it != a.end() && !it->is_null()) {
        if (!it->is_array() || it->size() != 2 || !(*it)[0].is_number() || !(*it)[1].is_number())
            c.Error(where + ": 'pivot' must be [px, py] (0..1 inside the rect)");
        else
            r.pivot = { (*it)[0].get<float>(), (*it)[1].get<float>() };
    }
    if (r.width <= 0.f || r.height <= 0.f)
        c.Warn(where + ": zero size (set 'width' / 'height' or 'src')");

    // Corners in bone space: rect around the pivot → scale → rotate → move to (x, y).
    const float u0 = -r.pivot.x * r.width, u1 = (1.f - r.pivot.x) * r.width;
    const float v0 = -r.pivot.y * r.height, v1 = (1.f - r.pivot.y) * r.height;
    const Vec2 local[4] = { { u0, v0 }, { u1, v0 }, { u1, v1 }, { u0, v1 } };
    const float rad = Math2D::DegreesToRad(r.rotation);
    const float cs = std::cos(rad), sn = std::sin(rad);
    for (int k = 0; k < 4; ++k) {
        const float px = local[k].x * r.scaleX, py = local[k].y * r.scaleY;
        r.corners[k] = { cs * px - sn * py + r.x, sn * px + cs * py + r.y };
    }
    r.uvs[0] = { r.src.x,           r.src.y };
    r.uvs[1] = { r.src.x + r.src.w, r.src.y };
    r.uvs[2] = { r.src.x + r.src.w, r.src.y + r.src.h };
    r.uvs[3] = { r.src.x,           r.src.y + r.src.h };
}

void LoadSkins(Ctx& c, const Json& root, SkeletonData& d, const SkeletonTextureResolver& textures) {
    const Json* arr = ArrayField(c, root, "skins", "skins");
    if (arr) {
        for (size_t i = 0; i < arr->size(); ++i) {
            const Json& s = (*arr)[i];
            std::string where = "skins[" + std::to_string(i) + "]";
            if (!s.is_object()) { c.Error(where + " must be an object"); continue; }
            SkinData skin;
            skin.name = Str(c, s, "name", where);
            if (skin.name.empty()) skin.name = "default";
            where = "skin '" + skin.name + "'";
            if (d.FindSkin(skin.name) >= 0) { c.Error(where + ": duplicate name"); continue; }
            skin.perSlot.resize(d.slots.size());
            if (const Json* atts = ObjectField(c, s, "attachments", where)) {
                for (auto it = atts->begin(); it != atts->end(); ++it) {
                    const int slot = d.FindSlot(it.key());
                    if (slot < 0) { c.Error(where + ": unknown slot '" + it.key() + "'"); continue; }
                    if (!it->is_object()) { c.Error(where + ": slot '" + it.key() + "' must map names to attachments"); continue; }
                    for (auto at = it->begin(); at != it->end(); ++at) {
                        const std::string aw = where + " slot '" + it.key() + "' attachment '" + at.key() + "'";
                        if (!at->is_object()) { c.Error(aw + " must be an object"); continue; }
                        const std::string type = Str(c, *at, "type", aw);
                        if (!type.empty() && type != "region") {
                            c.Error(aw + ": unsupported type '" + type + "' (stage 1 has 'region' only)");
                            continue;
                        }
                        RegionAttachment r;
                        r.name = at.key();
                        LoadRegion(c, *at, aw, textures, r);
                        skin.perSlot[(size_t)slot].push_back(
                            { (uint16_t)InternName(d, r.name), (uint16_t)d.attachments.size() });
                        d.attachments.push_back(std::move(r));
                    }
                }
            }
            d.skins.push_back(std::move(skin));
        }
    }
    // The default skin is always skins[0].
    int def = d.FindSkin("default");
    if (def < 0) {
        SkinData skin;
        skin.name = "default";
        skin.perSlot.resize(d.slots.size());
        d.skins.insert(d.skins.begin(), std::move(skin));
    } else if (def > 0) {
        std::rotate(d.skins.begin(), d.skins.begin() + def, d.skins.begin() + def + 1);
    }
}

bool SlotHasAttachment(const SkeletonData& d, int slot, int nameIndex) {
    for (const SkinData& s : d.skins)
        if (s.Find((uint16_t)slot, nameIndex) >= 0) return true;
    return false;
}

// ── events ───────────────────────────────────────────────────────────────────

void LoadEvents(Ctx& c, const Json& root, SkeletonData& d) {
    const Json* obj = ObjectField(c, root, "events", "events");
    if (!obj) return;
    for (auto it = obj->begin(); it != obj->end(); ++it) {
        const std::string where = "event '" + it.key() + "'";
        EventData e;
        e.name = it.key();
        if (it->is_object()) {
            e.intValue    = (int)Num(c, *it, "int", 0.f, where);
            e.floatValue  = Num(c, *it, "float", 0.f, where);
            e.stringValue = Str(c, *it, "string", where);
        } else if (!it->is_null()) {
            c.Error(where + " must be an object ({} for no defaults)");
        }
        d.events.push_back(std::move(e));
    }
}

// ── animations ───────────────────────────────────────────────────────────────

void LoadBoneTimelines(Ctx& c, const Json& obj, const std::string& where, SkeletonData& d,
                       AnimationData& anim, float& lastTime) {
    for (auto bt = obj.begin(); bt != obj.end(); ++bt) {
        const int bone = d.FindBone(bt.key());
        const std::string bw = where + " bone '" + bt.key() + "'";
        if (bone < 0) { c.Error(where + ": unknown bone '" + bt.key() + "'"); continue; }
        if (!bt->is_object()) { c.Error(bw + " must be an object of timelines"); continue; }
        for (auto tt = bt->begin(); tt != bt->end(); ++tt) {
            BoneTimeline tl;
            tl.bone = (uint16_t)bone;
            const std::string& type = tt.key();
            float defX = 0.f, defY = 0.f;
            if      (type == "rotate")    tl.type = BoneTimelineType::Rotate;
            else if (type == "translate") tl.type = BoneTimelineType::Translate;
            else if (type == "scale")   { tl.type = BoneTimelineType::Scale; defX = defY = 1.f; }
            else if (type == "shear")     tl.type = BoneTimelineType::Shear;
            else { c.Error(bw + ": unknown timeline '" + type + "' (rotate, translate, scale, shear)"); continue; }
            const std::string tw = bw + " " + type;
            if (!tt->is_array() || tt->empty()) { c.Error(tw + ": must be a non-empty array of keys"); continue; }
            bool ok = true;
            for (size_t k = 0; k < tt->size() && ok; ++k) {
                const Json& key = (*tt)[k];
                const std::string kw = tw + " key " + std::to_string(k);
                if (!key.is_object()) { c.Error(kw + " must be an object"); ok = false; break; }
                float t;
                ok = KeyTime(c, key, tl.times.empty() ? 0.f : tl.times.back(), k == 0, false, kw, t);
                if (!ok) break;
                tl.times.push_back(t);
                if (tl.type == BoneTimelineType::Rotate) {
                    tl.values.push_back(Num(c, key, "value", 0.f, kw));
                    tl.values.push_back(0.f);
                } else {
                    tl.values.push_back(Num(c, key, "x", defX, kw));
                    tl.values.push_back(Num(c, key, "y", defY, kw));
                }
                tl.curves.push_back(CurveField(c, key, kw));
                lastTime = std::max(lastTime, t);
            }
            if (ok) anim.bones.push_back(std::move(tl));
        }
    }
}

void LoadSlotTimelines(Ctx& c, const Json& obj, const std::string& where, SkeletonData& d,
                       AnimationData& anim, float& lastTime) {
    for (auto st = obj.begin(); st != obj.end(); ++st) {
        const int slot = d.FindSlot(st.key());
        const std::string sw = where + " slot '" + st.key() + "'";
        if (slot < 0) { c.Error(where + ": unknown slot '" + st.key() + "'"); continue; }
        if (!st->is_object()) { c.Error(sw + " must be an object of timelines"); continue; }
        for (auto tt = st->begin(); tt != st->end(); ++tt) {
            const std::string tw = sw + " " + tt.key();
            if (!tt->is_array() || tt->empty()) { c.Error(tw + ": must be a non-empty array of keys"); continue; }
            if (tt.key() == "attachment") {
                SlotAttachmentTimeline tl;
                tl.slot = (uint16_t)slot;
                bool ok = true;
                for (size_t k = 0; k < tt->size() && ok; ++k) {
                    const Json& key = (*tt)[k];
                    const std::string kw = tw + " key " + std::to_string(k);
                    if (!key.is_object()) { c.Error(kw + " must be an object"); ok = false; break; }
                    float t;
                    ok = KeyTime(c, key, tl.times.empty() ? 0.f : tl.times.back(), k == 0, false, kw, t);
                    if (!ok) break;
                    const std::string name = Str(c, key, "name", kw);
                    int ni = -1;
                    if (!name.empty()) {
                        ni = d.FindAttachmentName(name);
                        if (ni < 0 || !SlotHasAttachment(d, slot, ni)) {
                            c.Error(kw + ": unknown attachment '" + name + "' for this slot");
                            ok = false;
                            break;
                        }
                    }
                    tl.times.push_back(t);
                    tl.names.push_back((int16_t)ni);
                    lastTime = std::max(lastTime, t);
                }
                if (ok) anim.attachments.push_back(std::move(tl));
            } else if (tt.key() == "color") {
                SlotColorTimeline tl;
                tl.slot = (uint16_t)slot;
                bool ok = true;
                for (size_t k = 0; k < tt->size() && ok; ++k) {
                    const Json& key = (*tt)[k];
                    const std::string kw = tw + " key " + std::to_string(k);
                    if (!key.is_object()) { c.Error(kw + " must be an object"); ok = false; break; }
                    float t;
                    ok = KeyTime(c, key, tl.times.empty() ? 0.f : tl.times.back(), k == 0, false, kw, t);
                    if (!ok) break;
                    const Color4 col = ColorField(c, key, "color", { 255, 255, 255, 255 }, kw);
                    tl.times.push_back(t);
                    for (unsigned char ch : { col.r, col.g, col.b, col.a }) tl.rgba.push_back((float)ch / 255.f);
                    tl.curves.push_back(CurveField(c, key, kw));
                    lastTime = std::max(lastTime, t);
                }
                if (ok) anim.colors.push_back(std::move(tl));
            } else {
                c.Error(sw + ": unknown timeline '" + tt.key() + "' (attachment, color)");
            }
        }
    }
}

void LoadDrawOrder(Ctx& c, const Json& arr, const std::string& where, SkeletonData& d,
                   AnimationData& anim, float& lastTime) {
    for (size_t k = 0; k < arr.size(); ++k) {
        const Json& key = arr[k];
        const std::string kw = where + " drawOrder key " + std::to_string(k);
        if (!key.is_object()) { c.Error(kw + " must be an object"); return; }
        float t;
        if (!KeyTime(c, key, anim.drawOrder.empty() ? 0.f : anim.drawOrder.back().time, k == 0, false, kw, t))
            return;
        DrawOrderKey dk;
        dk.time = t;
        if (const Json* order = ArrayField(c, key, "order", kw)) {
            std::vector<bool> seen(d.slots.size(), false);
            for (const Json& n : *order) {
                const int s = n.is_string() ? d.FindSlot(n.get<std::string>()) : -1;
                if (s < 0) { c.Error(kw + ": unknown slot " + n.dump()); return; }
                if (seen[(size_t)s]) { c.Error(kw + ": slot " + n.dump() + " listed twice"); return; }
                seen[(size_t)s] = true;
                dk.order.push_back((uint16_t)s);
            }
            if (!dk.order.empty() && dk.order.size() != d.slots.size()) {
                c.Error(kw + ": 'order' must list every slot once (or be empty for the setup order)");
                return;
            }
        }
        anim.drawOrder.push_back(std::move(dk));
        lastTime = std::max(lastTime, t);
    }
}

void LoadEventKeys(Ctx& c, const Json& arr, const std::string& where, SkeletonData& d,
                   AnimationData& anim, float& lastTime) {
    for (size_t k = 0; k < arr.size(); ++k) {
        const Json& key = arr[k];
        const std::string kw = where + " events key " + std::to_string(k);
        if (!key.is_object()) { c.Error(kw + " must be an object"); return; }
        float t;
        if (!KeyTime(c, key, anim.events.empty() ? 0.f : anim.events.back().time, k == 0, true, kw, t))
            return;
        const std::string name = Str(c, key, "name", kw);
        const int ev = d.FindEvent(name);
        if (ev < 0) { c.Error(kw + ": unknown event '" + name + "' (declare it under \"events\")"); return; }
        const EventData& def = d.events[(size_t)ev];
        EventKey e;
        e.time        = t;
        e.event       = (uint16_t)ev;
        e.intValue    = (int)Num(c, key, "int", (float)def.intValue, kw);
        e.floatValue  = Num(c, key, "float", def.floatValue, kw);
        e.stringValue = key.contains("string") ? Str(c, key, "string", kw) : def.stringValue;
        anim.events.push_back(std::move(e));
        lastTime = std::max(lastTime, t);
    }
}

void LoadAnimations(Ctx& c, const Json& root, SkeletonData& d) {
    const Json* obj = ObjectField(c, root, "animations", "animations");
    if (!obj) return;
    for (auto it = obj->begin(); it != obj->end(); ++it) {
        const std::string where = "animation '" + it.key() + "'";
        if (!it->is_object()) { c.Error(where + " must be an object"); continue; }
        AnimationData anim;
        anim.name = it.key();
        float last = 0.f;
        if (const Json* b = ObjectField(c, *it, "bones", where))      LoadBoneTimelines(c, *b, where, d, anim, last);
        if (const Json* s = ObjectField(c, *it, "slots", where))      LoadSlotTimelines(c, *s, where, d, anim, last);
        if (const Json* o = ArrayField(c, *it, "drawOrder", where))   LoadDrawOrder(c, *o, where, d, anim, last);
        if (const Json* e = ArrayField(c, *it, "events", where))      LoadEventKeys(c, *e, where, d, anim, last);
        anim.duration = std::max(last, Num(c, *it, "duration", 0.f, where));
        d.animations.push_back(std::move(anim));
    }
}

} // namespace

SkeletonLoadResult LoadSkeletonJson(const nlohmann::json& root, const std::string& assetId,
                                    const SkeletonTextureResolver& textures) {
    SkeletonLoadResult res;
    Ctx c{ assetId, res };
    if (!root.is_object()) {
        c.Error("not a JSON object (missing file or parse error?)");
        return res;
    }
    auto data  = std::make_unique<SkeletonData>();
    data->name = assetId;

    LoadBones(c, root, *data);
    if (!res.errors.empty()) return res;   // nothing below makes sense without a bone tree
    LoadIk(c, root, *data);

    std::vector<std::string> setupNames;
    LoadSlots(c, root, *data, setupNames);
    LoadSkins(c, root, *data, textures);
    for (size_t i = 0; i < data->slots.size(); ++i) {
        const int n = data->slots[i].attachment;
        if (n >= 0 && !SlotHasAttachment(*data, (int)i, n))
            c.Error("slot '" + data->slots[i].name + "': unknown attachment '" + setupNames[i] + "'");
    }
    LoadEvents(c, root, *data);
    LoadAnimations(c, root, *data);

    if (res.errors.empty()) res.data = std::move(data);
    return res;
}

SkeletonLoadResult LoadSkeletonJsonText(const std::string& text, const std::string& assetId,
                                        const SkeletonTextureResolver& textures) {
    nlohmann::json j = nlohmann::json::parse(text, nullptr, /*allow_exceptions=*/false);
    if (j.is_discarded()) {
        SkeletonLoadResult res;
        res.errors.push_back("skeleton '" + assetId + "': JSON parse error");
        return res;
    }
    return LoadSkeletonJson(j, assetId, textures);
}

} // namespace Zhenzhu
