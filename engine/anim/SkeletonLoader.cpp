#include "anim/SkeletonLoader.hpp"
#include "anim/Skeleton.hpp"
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

// "texture" + "src" + "color": what a region and a mesh share. False if there is no texture.
bool LoadTexturePart(Ctx& c, const Json& a, const std::string& where, const SkeletonTextureResolver& textures,
                     AttachmentData& r) {
    const std::string tex = Str(c, a, "texture", where);
    if (tex.empty()) { c.Error(where + ": missing 'texture' (asset ID)"); return false; }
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
    r.color = ColorField(c, a, "color", r.color, where);
    return true;
}

void LoadRegion(Ctx& c, const Json& a, const std::string& where, const SkeletonTextureResolver& textures,
                AttachmentData& r) {
    if (!LoadTexturePart(c, a, where, textures, r)) return;
    r.x        = Num(c, a, "x", 0.f, where);
    r.y        = Num(c, a, "y", 0.f, where);
    r.rotation = Num(c, a, "rotation", 0.f, where);
    r.scaleX   = Num(c, a, "scaleX", 1.f, where);
    r.scaleY   = Num(c, a, "scaleY", 1.f, where);
    r.width    = Num(c, a, "width",  std::fabs(r.src.w), where);
    r.height   = Num(c, a, "height", std::fabs(r.src.h), where);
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

// A flat list of finite numbers. False (with an error) if absent or malformed.
bool Numbers(Ctx& c, const Json& o, const char* key, const std::string& where, std::vector<float>& out) {
    const Json* arr = ArrayField(c, o, key, where);
    if (!arr) { c.Error(where + ": missing '" + key + "'"); return false; }
    out.reserve(arr->size());
    for (const Json& v : *arr) {
        if (!v.is_number() || !std::isfinite(v.get<float>())) { c.Error(where + ": '" + key + "' must hold numbers only"); return false; }
        out.push_back(v.get<float>());
    }
    return true;
}

// {"type": "mesh", "texture", "src", "color", "vertices": [x, y, ...], "uvs": [u, v, ...] (0..1
// inside src), "triangles": [i, j, k, ...], "bones": ["thigh", {"name": "shin", "x": 21}],
// "weights": [[bone, weight, ...] per vertex]}. Without "bones" the mesh is rigid on the slot's bone.
// A bone given as a name binds where the setup pose has it; as an object, at x / y / rotation in
// the slot bone's space.
bool LoadMesh(Ctx& c, const Json& a, const std::string& where, const SkeletonData& d,
              const std::vector<Affine2>& setupWorld, uint16_t slot,
              const SkeletonTextureResolver& textures, AttachmentData& r, MeshData& m) {
    if (!LoadTexturePart(c, a, where, textures, r)) return false;
    std::vector<float> xy, uv, tri;
    if (!Numbers(c, a, "vertices", where, xy) || !Numbers(c, a, "uvs", where, uv) ||
        !Numbers(c, a, "triangles", where, tri)) return false;
    const size_t n = xy.size() / 2;
    if (xy.size() % 2 != 0 || n < 3 || n > (size_t)MeshData::kMaxVertices) {
        c.Error(where + ": 'vertices' must hold 3 to " + std::to_string(MeshData::kMaxVertices) + " x, y pairs");
        return false;
    }
    if (uv.size() != xy.size()) { c.Error(where + ": 'uvs' must have one u, v pair per vertex"); return false; }
    if (tri.empty() || tri.size() % 3 != 0 || tri.size() / 3 > (size_t)MeshData::kMaxTriangles) {
        c.Error(where + ": 'triangles' must hold 1 to " + std::to_string(MeshData::kMaxTriangles) + " index triples");
        return false;
    }
    for (size_t i = 0; i < n; ++i) {
        m.vertices.push_back({ xy[i * 2], xy[i * 2 + 1] });
        m.uvs.push_back({ r.src.x + uv[i * 2] * r.src.w, r.src.y + uv[i * 2 + 1] * r.src.h });
    }
    for (float t : tri) {
        if (t < 0.f || t >= (float)n || t != std::floor(t)) {
            c.Error(where + ": triangle index " + std::to_string(t) + " is not a vertex");
            return false;
        }
        m.triangles.push_back((uint16_t)t);
    }

    const Json* bones = ArrayField(c, a, "bones", where);
    if (!bones) {
        if (a.contains("weights")) { c.Error(where + ": 'weights' without 'bones'"); return false; }
        m.bones.push_back({ d.slots[slot].bone, {} });
        for (size_t i = 0; i < n; ++i) {
            m.influenceStart.push_back((uint32_t)i);
            m.influences.push_back({ 0, 1.f });
        }
        m.influenceStart.push_back((uint32_t)n);
        return true;
    }
    if (bones->empty() || bones->size() > (size_t)MeshData::kMaxBones) {
        c.Error(where + ": 'bones' must list 1 to " + std::to_string(MeshData::kMaxBones) + " bones");
        return false;
    }
    const Affine2& slotWorld = setupWorld[d.slots[slot].bone];
    for (const Json& j : *bones) {
        const bool        placed = j.is_object();
        const std::string name   = placed ? Str(c, j, "name", where) : j.is_string() ? j.get<std::string>() : "";
        const int         b      = d.FindBone(name);
        if (b < 0) { c.Error(where + ": unknown bone " + j.dump()); return false; }
        for (const MeshData::Bone& other : m.bones)
            if (other.bone == b) { c.Error(where + ": bone '" + name + "' listed twice"); return false; }
        MeshData::Bone mb;
        mb.bone = (uint16_t)b;
        if (placed) {
            mb.bind = Affine2::FromTRS({ Num(c, j, "x", 0.f, where), Num(c, j, "y", 0.f, where) },
                                       Num(c, j, "rotation", 0.f, where), { 1.f, 1.f }).Inverse();
        } else {
            if (std::fabs(setupWorld[(size_t)b].Determinant()) < 1e-9f) {
                c.Error(where + ": bone '" + name + "' has zero scale in the setup pose, so nothing can be bound to it");
                return false;
            }
            mb.bind = setupWorld[(size_t)b].Inverse() * slotWorld;
        }
        m.bones.push_back(mb);
    }

    const Json* weights = ArrayField(c, a, "weights", where);
    if (!weights || weights->size() != n) { c.Error(where + ": 'weights' must have one [bone, weight, ...] list per vertex"); return false; }
    bool rescaled = false;
    for (size_t i = 0; i < n; ++i) {
        const Json&       w  = (*weights)[i];
        const std::string ww = where + " weights[" + std::to_string(i) + "]";
        if (!w.is_array() || w.empty() || w.size() % 2 != 0 || w.size() / 2 > (size_t)MeshData::kMaxInfluences ||
            !std::all_of(w.begin(), w.end(), [](const Json& v) { return v.is_number(); })) {
            c.Error(ww + ": must be 1 to " + std::to_string(MeshData::kMaxInfluences) + " bone, weight pairs");
            return false;
        }
        m.influenceStart.push_back((uint32_t)m.influences.size());
        const size_t first = m.influences.size();
        float sum = 0.f;
        for (size_t k = 0; k < w.size(); k += 2) {
            const float b = w[k].get<float>(), v = w[k + 1].get<float>();
            if (b < 0.f || b >= (float)m.bones.size() || b != std::floor(b)) {
                c.Error(ww + ": bone index " + w[k].dump() + " is not in 'bones'");
                return false;
            }
            if (!(v >= 0.f)) { c.Error(ww + ": negative weight"); return false; }
            if (v > 0.f) m.influences.push_back({ (uint16_t)b, v });
            sum += v;
        }
        if (!(sum > 0.f) || !std::isfinite(sum)) { c.Error(ww + ": the weights add up to nothing"); return false; }
        if (std::fabs(sum - 1.f) > 0.01f) rescaled = true;
        for (size_t k = first; k < m.influences.size(); ++k) m.influences[k].weight /= sum;
    }
    m.influenceStart.push_back((uint32_t)m.influences.size());
    if (rescaled) c.Warn(where + ": some vertex weights did not add up to 1 (rescaled)");
    return true;
}

// Facing names: "facings": ["side", "front", "back"]; the first is the default.
void LoadFacings(Ctx& c, const Json& root, SkeletonData& d) {
    const Json* arr = ArrayField(c, root, "facings", "facings");
    if (!arr) return;
    for (size_t i = 0; i < arr->size(); ++i) {
        const Json& f = (*arr)[i];
        if (!f.is_string() || f.get<std::string>().empty()) {
            c.Error("facings[" + std::to_string(i) + "] must be a non-empty name");
            continue;
        }
        const std::string n = f.get<std::string>();
        if (d.FindFacing(n) >= 0) { c.Error("facing '" + n + "': duplicate name"); continue; }
        d.facings.push_back(n);
    }
}

// slot name -> attachment name -> attachment (or null = hide). Calls put(slot, name, attachment)
// for every entry; attachment = SkinData::kHidden for null.
template<typename Put>
void LoadSlotMap(Ctx& c, const Json& atts, const std::string& where, SkeletonData& d,
                 const std::vector<Affine2>& setupWorld, const SkeletonTextureResolver& textures, Put put) {
    for (auto it = atts.begin(); it != atts.end(); ++it) {
        const int slot = d.FindSlot(it.key());
        if (slot < 0) { c.Error(where + ": unknown slot '" + it.key() + "'"); continue; }
        if (!it->is_object()) { c.Error(where + ": slot '" + it.key() + "' must map names to attachments"); continue; }
        for (auto at = it->begin(); at != it->end(); ++at) {
            const std::string aw = where + " slot '" + it.key() + "' attachment '" + at.key() + "'";
            if (at->is_null()) {   // this skin / facing hides the attachment
                put((uint16_t)slot, (uint16_t)InternName(d, at.key()), SkinData::kHidden);
                continue;
            }
            if (!at->is_object()) { c.Error(aw + " must be an object (or null to hide it)"); continue; }
            const std::string type = Str(c, *at, "type", aw);
            const bool isMesh = type == "mesh";
            if (!type.empty() && type != "region" && !isMesh) {
                c.Error(aw + ": unsupported type '" + type + "' (region, mesh; points go in \"sockets\")");
                continue;
            }
            AttachmentData r;
            r.name = at.key();
            if (isMesh) {
                MeshData m;
                if (!LoadMesh(c, *at, aw, d, setupWorld, (uint16_t)slot, textures, r, m)) continue;
                r.mesh = (int16_t)d.meshes.size();
                d.meshes.push_back(std::move(m));
            } else {
                LoadRegion(c, *at, aw, textures, r);
            }
            put((uint16_t)slot, (uint16_t)InternName(d, r.name), (uint16_t)d.attachments.size());
            d.attachments.push_back(std::move(r));
        }
    }
}

void LoadSkins(Ctx& c, const Json& root, SkeletonData& d, const SkeletonTextureResolver& textures) {
    const Json* arr = ArrayField(c, root, "skins", "skins");
    std::vector<Affine2> setupWorld;   // where the bones are when a mesh is bound (no IK)
    for (const BoneData& b : d.bones)
        setupWorld.push_back(Skeletons::BoneWorld(b.parent >= 0 ? &setupWorld[(size_t)b.parent] : nullptr, b.setup, b.inherit));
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
            if (const Json* atts = ObjectField(c, s, "attachments", where))
                LoadSlotMap(c, *atts, where, d, setupWorld, textures, [&](uint16_t slot, uint16_t name, uint16_t att) {
                    skin.perSlot[slot].push_back({ name, att });
                });
            if (const Json* fac = ObjectField(c, s, "facings", where)) {
                for (auto f = fac->begin(); f != fac->end(); ++f) {
                    const std::string fw = where + " facing '" + f.key() + "'";
                    const int fi = d.FindFacing(f.key());
                    if (fi < 0) { c.Error(where + ": unknown facing '" + f.key() + "' (declare it in \"facings\")"); continue; }
                    if (!f->is_object()) { c.Error(fw + " must map slots to attachments"); continue; }
                    LoadSlotMap(c, *f, fw, d, setupWorld, textures, [&](uint16_t slot, uint16_t name, uint16_t att) {
                        skin.facingEntries.push_back({ (uint16_t)fi, slot, name, att });
                    });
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

// "skinSets": { "knight": ["red", "hat"] } - named combinations (Skeletons::SetSkinSet).
void LoadSkinSets(Ctx& c, const Json& root, SkeletonData& d) {
    const Json* obj = ObjectField(c, root, "skinSets", "skinSets");
    if (!obj) return;
    for (auto it = obj->begin(); it != obj->end(); ++it) {
        const std::string where = "skin set '" + it.key() + "'";
        if (!it->is_array()) { c.Error(where + " must be an array of skin names"); continue; }
        if (it->size() > (size_t)SkinSetData::kMaxSkins) {
            c.Error(where + ": at most " + std::to_string(SkinSetData::kMaxSkins) + " skins");
            continue;
        }
        SkinSetData set;
        set.name = it.key();
        bool ok = true;
        for (const Json& n : *it) {
            const int s = n.is_string() ? d.FindSkin(n.get<std::string>()) : -1;
            if (s < 0) { c.Error(where + ": unknown skin " + n.dump()); ok = false; break; }
            set.skins.push_back((int16_t)s);
        }
        if (ok) d.skinSets.push_back(std::move(set));
    }
}

bool SlotHasAttachment(const SkeletonData& d, int slot, int nameIndex) {
    for (const SkinData& s : d.skins)
        if (s.Mentions((uint16_t)slot, nameIndex)) return true;
    return false;
}

// Numbers every (slot, attachment name) pair any skin can fill: the per-instance table's keys.
void BuildAttachmentKeys(SkeletonData& d) {
    d.slotKeyStart.assign(d.slots.size() + 1, 0);
    d.keyNames.clear();
    for (size_t slot = 0; slot < d.slots.size(); ++slot) {
        d.slotKeyStart[slot] = (uint16_t)d.keyNames.size();
        const size_t first = d.keyNames.size();
        auto add = [&](uint16_t name) {
            for (size_t k = first; k < d.keyNames.size(); ++k)
                if (d.keyNames[k] == name) return;
            d.keyNames.push_back(name);
        };
        for (const SkinData& s : d.skins) {
            if (slot < s.perSlot.size())
                for (const SkinData::Entry& e : s.perSlot[slot]) add(e.name);
            for (const SkinData::FacingEntry& e : s.facingEntries)
                if (e.slot == slot) add(e.name);
        }
    }
    d.slotKeyStart[d.slots.size()] = (uint16_t)d.keyNames.size();
}

// -- sockets ------------------------------------------------------------------

void LoadSockets(Ctx& c, const Json& root, SkeletonData& d) {
    const Json* arr = ArrayField(c, root, "sockets", "sockets");
    if (!arr) return;
    for (size_t i = 0; i < arr->size(); ++i) {
        const Json& j = (*arr)[i];
        std::string where = "sockets[" + std::to_string(i) + "]";
        if (!j.is_object()) { c.Error(where + " must be an object"); continue; }
        SocketData s;
        s.name = Str(c, j, "name", where);
        if (s.name.empty()) { c.Error(where + ": missing 'name'"); continue; }
        where = "socket '" + s.name + "'";
        if (d.FindSocket(s.name) >= 0) { c.Error(where + ": duplicate name"); continue; }
        const std::string bone = Str(c, j, "bone", where);
        const int b = d.FindBone(bone);
        if (b < 0) { c.Error(where + ": unknown bone '" + bone + "'"); continue; }
        s.bone     = (uint16_t)b;
        s.x        = Num(c, j, "x", 0.f, where);
        s.y        = Num(c, j, "y", 0.f, where);
        s.rotation = Num(c, j, "rotation", 0.f, where);
        d.sockets.push_back(std::move(s));
    }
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

// Calls fn(attachment index) for every attachment any skin (any facing) has for (slot, name).
template<typename Fn>
void ForEachAttachment(const SkeletonData& d, uint16_t slot, int name, Fn fn) {
    for (const SkinData& s : d.skins) {
        if (slot < s.perSlot.size())
            for (const SkinData::Entry& e : s.perSlot[slot])
                if (e.name == name && e.attachment != SkinData::kHidden) fn(e.attachment);
        for (const SkinData::FacingEntry& e : s.facingEntries)
            if (e.slot == slot && e.name == name && e.attachment != SkinData::kHidden) fn(e.attachment);
    }
}

// The pose span of a deformable (slot, attachment name), made on first use. -1 = error.
int DeformSpanOf(Ctx& c, SkeletonData& d, uint16_t slot, const std::string& name, const std::string& where) {
    const int ni = d.FindAttachmentName(name);
    for (size_t i = 0; i < d.deforms.size(); ++i)
        if (d.deforms[i].slot == slot && d.deforms[i].name == ni) return (int)i;
    size_t count = 0;
    bool   same  = true;
    ForEachAttachment(d, slot, ni, [&](uint16_t att) {
        const int m = d.attachments[att].mesh;
        if (m < 0) return;   // another skin may draw a plain region here: it just doesn't deform
        const size_t n = d.meshes[(size_t)m].vertices.size();
        if (count == 0) count = n;
        same = same && n == count;
    });
    if (count == 0) { c.Error(where + ": '" + name + "' is not a mesh of this slot"); return -1; }
    if (!same) { c.Error(where + ": the skins' '" + name + "' meshes differ in vertex count, so they can't share a deform"); return -1; }
    const uint32_t start = d.deformVertices;
    ForEachAttachment(d, slot, ni, [&](uint16_t att) {
        const int m = d.attachments[att].mesh;
        if (m >= 0) d.meshes[(size_t)m].deformStart = (int)start;
    });
    d.deforms.push_back({ slot, (uint16_t)ni, start, (uint32_t)count });
    d.deformVertices += (uint32_t)count;
    return (int)d.deforms.size() - 1;
}

// "deform": { "face": [ {"time": 0}, {"time": 0.1, "first": 4, "offsets": [dx, dy, ...]} ] }.
// Vertices a key does not list are at rest; "first" = the first vertex listed (0).
void LoadDeforms(Ctx& c, const Json& obj, const std::string& where, uint16_t slot, SkeletonData& d,
                 AnimationData& anim, float& lastTime) {
    if (!obj.is_object()) { c.Error(where + " must map attachment names to keys"); return; }
    for (auto at = obj.begin(); at != obj.end(); ++at) {
        const std::string aw = where + " '" + at.key() + "'";
        if (!at->is_array() || at->empty()) { c.Error(aw + ": must be a non-empty array of keys"); continue; }
        const int span = DeformSpanOf(c, d, slot, at.key(), aw);
        if (span < 0) continue;
        const size_t count = d.deforms[(size_t)span].count;
        DeformTimeline tl;
        tl.span = (uint16_t)span;
        bool ok = true;
        for (size_t k = 0; k < at->size() && ok; ++k) {
            const Json& key = (*at)[k];
            const std::string kw = aw + " key " + std::to_string(k);
            if (!key.is_object()) { c.Error(kw + " must be an object"); ok = false; break; }
            float t;
            ok = KeyTime(c, key, tl.times.empty() ? 0.f : tl.times.back(), k == 0, false, kw, t);
            if (!ok) break;
            std::vector<float> xy;
            if (key.contains("offsets") && !Numbers(c, key, "offsets", kw, xy)) { ok = false; break; }
            const float first = Num(c, key, "first", 0.f, kw);
            if (first < 0.f || first != std::floor(first) || xy.size() % 2 != 0 || first + (float)(xy.size() / 2) > (float)count) {
                c.Error(kw + ": 'first' and 'offsets' (x, y pairs) must stay inside the mesh's " + std::to_string(count) + " vertices");
                ok = false;
                break;
            }
            const size_t base = tl.offsets.size();
            tl.offsets.resize(base + count);
            for (size_t i = 0; i < xy.size() / 2; ++i)
                tl.offsets[base + (size_t)first + i] = { xy[i * 2], xy[i * 2 + 1] };
            tl.times.push_back(t);
            tl.curves.push_back(CurveField(c, key, kw));
            lastTime = std::max(lastTime, t);
        }
        if (ok) anim.deforms.push_back(std::move(tl));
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
            if (tt.key() == "deform") { LoadDeforms(c, *tt, tw, (uint16_t)slot, d, anim, lastTime); continue; }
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
                c.Error(sw + ": unknown timeline '" + tt.key() + "' (attachment, color, deform)");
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

// -- controllers ----------------------------------------------------------------

bool ParseMode(const std::string& s, AnimPlayMode& out) {
    if (s.empty() || s == "loop") { out = AnimPlayMode::Loop; return true; }
    if (s == "once")              { out = AnimPlayMode::Once; return true; }
    if (s == "hold")              { out = AnimPlayMode::Hold; return true; }
    return false;
}

bool ParseParamType(const std::string& s, AnimParamType& out) {
    if (s.empty() || s == "float") { out = AnimParamType::Float;   return true; }
    if (s == "int")                { out = AnimParamType::Int;     return true; }
    if (s == "bool")               { out = AnimParamType::Bool;    return true; }
    if (s == "trigger")            { out = AnimParamType::Trigger; return true; }
    return false;
}

bool ParseCompare(const std::string& s, AnimCompare& out) {
    if (s == ">")  { out = AnimCompare::Greater;      return true; }
    if (s == ">=") { out = AnimCompare::GreaterEqual; return true; }
    if (s == "<")  { out = AnimCompare::Less;         return true; }
    if (s == "<=") { out = AnimCompare::LessEqual;    return true; }
    if (s == "==") { out = AnimCompare::Equal;        return true; }
    if (s == "!=") { out = AnimCompare::NotEqual;     return true; }
    return false;
}

const char* TypeName(AnimParamType t) {
    switch (t) {
        case AnimParamType::Float:   return "float";
        case AnimParamType::Int:     return "int";
        case AnimParamType::Bool:    return "bool";
        case AnimParamType::Trigger: return "trigger";
    }
    return "?";
}

// One condition: {"param": "speed", "op": ">", "value": 0.1}; {"param": "grounded"} = bool true
// / trigger set; bool: "op" "==" / "!=" with a true / false value; trigger: no op.
bool LoadCondition(Ctx& c, const Json& j, const std::string& where, const AnimControllerData& ctrl,
                   AnimCondition& out) {
    if (!j.is_object()) { c.Error(where + " must be an object {\"param\", \"op\", \"value\"}"); return false; }
    const std::string name = Str(c, j, "param", where);
    const int p = ctrl.FindParam(name);
    if (p < 0) { c.Error(where + ": unknown param '" + name + "'"); return false; }
    out.param = (uint8_t)p;
    const AnimParamType type = ctrl.params[(size_t)p].type;
    const std::string op = Str(c, j, "op", where);
    auto vit = j.find("value");
    const bool hasValue = vit != j.end() && !vit->is_null();

    if (type == AnimParamType::Trigger) {
        if (!op.empty() || hasValue) {
            c.Error(where + ": trigger '" + name + "' takes no 'op' / 'value' (it is set or not)");
            return false;
        }
        out.op = AnimCompare::IsSet;
        return true;
    }
    if (type == AnimParamType::Bool) {
        if (op.empty() && !hasValue) { out.op = AnimCompare::IsSet; return true; }
        if (op != "==" && op != "!=") {
            c.Error(where + ": bool '" + name + "' compares with \"==\" or \"!=\" only");
            return false;
        }
        if (!hasValue || !vit->is_boolean()) {
            c.Error(where + ": bool '" + name + "' needs 'value': true or false");
            return false;
        }
        ParseCompare(op, out.op);
        out.value = vit->get<bool>() ? 1.f : 0.f;
        return true;
    }
    if (!ParseCompare(op, out.op)) {
        c.Error(where + ": " + std::string(TypeName(type)) + " '" + name
                + "' needs 'op' (>, >=, <, <=, ==, !=), got '" + op + "'");
        return false;
    }
    if (!hasValue || !vit->is_number()) {
        c.Error(where + ": '" + name + "' needs a number 'value'");
        return false;
    }
    out.value = vit->get<float>();
    if (type == AnimParamType::Int && out.value != std::floor(out.value))
        c.Warn(where + ": int '" + name + "' compared with a fraction");
    return true;
}

// "masks": { "upper": { "bones": ["torso", {"name": "head", "weight": 0.5}], "children": true } }.
// Every bone not listed weighs 0. With "children" (default true) a listed bone's descendants take
// its weight unless they are listed themselves.
void LoadMasks(Ctx& c, const Json& root, SkeletonData& d) {
    const Json* obj = ObjectField(c, root, "masks", "masks");
    if (!obj) return;
    for (auto it = obj->begin(); it != obj->end(); ++it) {
        const std::string where = "mask '" + it.key() + "'";
        if (!it->is_object()) { c.Error(where + " must be an object {\"bones\": [...]}"); continue; }
        const Json* list = ArrayField(c, *it, "bones", where);
        if (!list || list->empty()) { c.Error(where + ": no 'bones'"); continue; }
        const bool children = Bool(c, *it, "children", true, where);
        BoneMaskData m;
        m.name = it.key();
        m.weights.assign(d.bones.size(), 0.f);
        std::vector<bool> listed(d.bones.size(), false);
        for (const Json& e : *list) {
            std::string bone;
            float weight = 1.f;
            if (e.is_string()) bone = e.get<std::string>();
            else if (e.is_object()) {
                bone   = Str(c, e, "name", where);
                weight = Num(c, e, "weight", 1.f, where);
            }
            const int b = d.FindBone(bone);
            if (b < 0) { c.Error(where + ": unknown bone '" + bone + "'"); continue; }
            if (weight < 0.f || weight > 1.f) {
                c.Warn(where + ": weight of '" + bone + "' clamped to 0..1");
                weight = std::clamp(weight, 0.f, 1.f);
            }
            m.weights[(size_t)b] = weight;
            listed[(size_t)b]    = true;
        }
        if (children)   // bones are parent-first: one pass reaches every descendant
            for (size_t b = 0; b < d.bones.size(); ++b)
                if (!listed[b] && d.bones[b].parent >= 0) m.weights[b] = m.weights[(size_t)d.bones[b].parent];
        d.masks.push_back(std::move(m));
    }
}

void LoadLayer(Ctx& c, const Json& j, const std::string& where, const SkeletonData& d,
               const AnimControllerData& ctrl, bool base, float defaultMix, AnimLayerData& layer);

int ParamOf(Ctx& c, const AnimControllerData& ctrl, const std::string& field, const Json& o,
            const std::string& w, std::initializer_list<AnimParamType> allowed) {
    const std::string n = Str(c, o, field.c_str(), w);
    if (n.empty()) return -1;
    const int p = ctrl.FindParam(n);
    if (p < 0) { c.Error(w + ": unknown param '" + n + "' in '" + field + "'"); return -1; }
    bool ok = false;
    for (AnimParamType t : allowed) ok = ok || ctrl.params[(size_t)p].type == t;
    if (!ok) {
        c.Error(w + ": '" + field + "' param '" + n + "' has the wrong type ("
                + TypeName(ctrl.params[(size_t)p].type) + ")");
        return -1;
    }
    return p;
}

float DefaultMix(Ctx& c, const Json& j, const std::string& where, float def) {
    const float m = Num(c, j, "defaultMix", def, where);
    if (m < 0.f) { c.Error(where + ": 'defaultMix' must be >= 0"); return 0.f; }
    return m;
}

void LoadController(Ctx& c, const std::string& name, const Json& j, SkeletonData& d) {
    const std::string where = "controller '" + name + "'";
    if (!j.is_object()) { c.Error(where + " must be an object"); return; }
    AnimControllerData ctrl;
    ctrl.name = name;
    const size_t errorsBefore = c.out.errors.size();

    // params
    if (const Json* params = ObjectField(c, j, "params", where)) {
        if (params->size() > (size_t)AnimControllerData::kMaxParams) {
            c.Error(where + ": " + std::to_string(params->size()) + " params, at most "
                    + std::to_string(AnimControllerData::kMaxParams));
            return;
        }
        for (auto it = params->begin(); it != params->end(); ++it) {
            const std::string pw = where + " param '" + it.key() + "'";
            AnimParamData p;
            p.name = it.key();
            const Json empty = Json::object();
            const Json& pj = it->is_null() ? empty : *it;
            if (!pj.is_object()) { c.Error(pw + " must be an object {\"type\", \"default\"}"); continue; }
            const std::string type = Str(c, pj, "type", pw);
            if (!ParseParamType(type, p.type)) {
                c.Error(pw + ": unknown type '" + type + "' (float, int, bool, trigger)");
                continue;
            }
            auto def = pj.find("default");
            if (def != pj.end() && !def->is_null()) {
                if (p.type == AnimParamType::Bool) {
                    if (!def->is_boolean()) c.Error(pw + ": 'default' must be true or false");
                    else p.defaultValue = def->get<bool>() ? 1.f : 0.f;
                } else if (p.type == AnimParamType::Trigger) {
                    c.Error(pw + ": a trigger has no 'default'");
                } else if (!def->is_number()) {
                    c.Error(pw + ": 'default' must be a number");
                } else {
                    p.defaultValue = def->get<float>();
                    if (p.type == AnimParamType::Int) p.defaultValue = std::round(p.defaultValue);
                }
            }
            ctrl.params.push_back(std::move(p));
        }
    }

    const float defaultMix = DefaultMix(c, j, where, 0.f);
    LoadLayer(c, j, where, d, ctrl, true, defaultMix, ctrl);
    if (c.out.errors.size() != errorsBefore) return;
    ctrl.facingParam = (int16_t)ParamOf(c, ctrl, "facingParam", j, where, { AnimParamType::Int });
    if (ctrl.facingParam >= 0 && d.facings.empty())
        c.Warn(where + ": 'facingParam' set but the skeleton declares no \"facings\"");

    // The layers above: {"name", "mask", "weight", "additive", "defaultMix", "start", "states", "transitions"}
    if (const Json* layers = ArrayField(c, j, "layers", where)) {
        if (layers->size() > (size_t)AnimControllerData::kMaxLayers - 1) {
            c.Error(where + ": " + std::to_string(layers->size()) + " layers above the base, at most "
                    + std::to_string(AnimControllerData::kMaxLayers - 1));
            return;
        }
        for (size_t i = 0; i < layers->size(); ++i) {
            const Json& lj = (*layers)[i];
            AnimLayerData layer;
            if (!lj.is_object()) { c.Error(where + " layers[" + std::to_string(i) + "] must be an object"); continue; }
            layer.name = Str(c, lj, "name", where + " layers[" + std::to_string(i) + "]");
            if (layer.name.empty()) { c.Error(where + " layers[" + std::to_string(i) + "]: missing 'name'"); continue; }
            const std::string lw = where + " layer '" + layer.name + "'";
            if (ctrl.FindLayer(layer.name) >= 0) { c.Error(lw + ": duplicate name"); continue; }
            if (const std::string mask = Str(c, lj, "mask", lw); !mask.empty()) {
                layer.mask = (int16_t)d.FindMask(mask);
                if (layer.mask < 0) c.Error(lw + ": unknown mask '" + mask + "'");
            }
            layer.weight = Num(c, lj, "weight", 1.f, lw);
            if (layer.weight < 0.f || layer.weight > 1.f) {
                c.Warn(lw + ": 'weight' clamped to 0..1");
                layer.weight = std::clamp(layer.weight, 0.f, 1.f);
            }
            layer.additive = Bool(c, lj, "additive", false, lw);
            LoadLayer(c, lj, lw, d, ctrl, false, DefaultMix(c, lj, lw, defaultMix), layer);
            ctrl.layers.push_back(std::move(layer));
        }
    }
    if (c.out.errors.size() != errorsBefore) return;
    d.controllers.push_back(std::move(ctrl));
}

// The states and transitions of one layer.
void LoadLayer(Ctx& c, const Json& j, const std::string& where, const SkeletonData& d,
               const AnimControllerData& ctrl, bool base, float defaultMix, AnimLayerData& layer) {
    const size_t errorsBefore = c.out.errors.size();

    // states
    const Json* states = ObjectField(c, j, "states", where);
    if (!states || states->empty()) { c.Error(where + ": no 'states'"); return; }
    for (auto it = states->begin(); it != states->end(); ++it) {
        const std::string sw = where + " state '" + it.key() + "'";
        if (!it->is_object()) { c.Error(sw + " must be an object"); continue; }
        AnimStateData st;
        st.name = it.key();
        const std::string anim = Str(c, *it, "animation", sw);
        st.animation = (int16_t)d.FindAnimation(anim);
        if (st.animation < 0 && (base || !anim.empty())) { c.Error(sw + ": unknown animation '" + anim + "'"); continue; }
        st.speed = Num(c, *it, "speed", 1.f, sw);
        if (st.speed < 0.f) c.Error(sw + ": 'speed' must be >= 0");
        st.speedParam = (int16_t)ParamOf(c, ctrl, "speedParam", *it, sw, { AnimParamType::Float, AnimParamType::Int });
        const std::string mode = Str(c, *it, "mode", sw);
        if (!ParseMode(mode, st.mode)) c.Error(sw + ": unknown mode '" + mode + "' (loop, once, hold)");
        if (auto in = it->find("interrupt"); in != it->end() && !in->is_null()) {
            if (in->is_number()) {
                st.interrupt     = AnimInterrupt::AfterTime;
                st.interruptTime = in->get<float>();
                if (st.interruptTime < 0.f) c.Error(sw + ": 'interrupt' time must be >= 0");
            } else if (in->is_string() && in->get<std::string>() == "always") {
                st.interrupt = AnimInterrupt::Always;
            } else if (in->is_string() && in->get<std::string>() == "never") {
                st.interrupt = AnimInterrupt::Never;
            } else {
                c.Error(sw + ": 'interrupt' must be \"always\", \"never\" or a normalised time");
            }
        }
        layer.states.push_back(std::move(st));
    }
    if (c.out.errors.size() != errorsBefore) return;

    const std::string start = Str(c, j, "start", where);
    if (start.empty()) { c.Error(where + ": missing 'start' state"); return; }
    layer.start = (int16_t)layer.FindState(start);
    if (layer.start < 0) { c.Error(where + ": unknown start state '" + start + "'"); return; }

    // transitions
    if (const Json* trs = ArrayField(c, j, "transitions", where)) {
        for (size_t i = 0; i < trs->size(); ++i) {
            const Json& t = (*trs)[i];
            const std::string tw = where + " transitions[" + std::to_string(i) + "]";
            if (!t.is_object()) { c.Error(tw + " must be an object"); continue; }
            AnimTransitionData tr;
            const std::string from = Str(c, t, "from", tw), to = Str(c, t, "to", tw);
            if (from.empty()) { c.Error(tw + ": missing 'from' (a state or \"any\")"); continue; }
            if (from == "any") {
                tr.from = -1;
            } else {
                tr.from = (int16_t)layer.FindState(from);
                if (tr.from < 0) { c.Error(tw + ": unknown state '" + from + "' in 'from'"); continue; }
            }
            tr.to = (int16_t)layer.FindState(to);
            if (tr.to < 0) { c.Error(tw + ": unknown state '" + to + "' in 'to'"); continue; }
            tr.exitTime = Num(c, t, "exitTime", -1.f, tw);
            if (t.contains("exitTime") && tr.exitTime < 0.f) { c.Error(tw + ": 'exitTime' must be >= 0"); continue; }
            tr.mix      = Num(c, t, "mix", defaultMix, tw);
            if (tr.mix < 0.f) { c.Error(tw + ": 'mix' must be >= 0"); continue; }
            tr.sync     = Bool(c, t, "sync", false, tw);
            tr.priority = (int)Num(c, t, "priority", 0.f, tw);
            tr.force    = Bool(c, t, "force", false, tw);
            tr.toSelf   = Bool(c, t, "toSelf", false, tw);
            if (tr.toSelf && tr.from >= 0) c.Warn(tw + ": 'toSelf' only matters for \"any\" transitions");
            tr.firstCondition = (uint16_t)layer.conditions.size();
            bool ok = true;
            if (const Json* when = ArrayField(c, t, "when", tw)) {
                for (size_t k = 0; k < when->size() && ok; ++k) {
                    AnimCondition cond;
                    ok = LoadCondition(c, (*when)[k], tw + " when[" + std::to_string(k) + "]", ctrl, cond);
                    if (!ok) break;
                    if (ctrl.params[cond.param].type == AnimParamType::Trigger) tr.triggerMask |= 1u << cond.param;
                    layer.conditions.push_back(cond);
                }
            }
            if (!ok) { layer.conditions.resize(tr.firstCondition); continue; }
            tr.conditionCount = (uint16_t)(layer.conditions.size() - tr.firstCondition);
            if (tr.conditionCount == 0 && tr.exitTime < 0.f)
                c.Warn(tw + ": no conditions and no 'exitTime' - it fires on the first frame");
            layer.transitions.push_back(tr);
        }
    }
    if (c.out.errors.size() != errorsBefore) return;

    // Candidate lists per state, in evaluation order: priority (high first), any-state before
    // the state's own, file order.
    std::vector<uint16_t> order(layer.transitions.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = (uint16_t)i;
    std::stable_sort(order.begin(), order.end(), [&](uint16_t a, uint16_t b) {
        const AnimTransitionData& x = layer.transitions[a];
        const AnimTransitionData& y = layer.transitions[b];
        if (x.priority != y.priority) return x.priority > y.priority;
        return (x.from < 0) > (y.from < 0);
    });
    layer.candidateStart.assign(layer.states.size() + 1, 0);
    for (size_t st = 0; st < layer.states.size(); ++st) {
        layer.candidateStart[st] = (uint16_t)layer.candidates.size();
        for (uint16_t ti : order) {
            const int f = layer.transitions[ti].from;
            if (f < 0 || f == (int)st) layer.candidates.push_back(ti);
        }
    }
    layer.candidateStart[layer.states.size()] = (uint16_t)layer.candidates.size();
}

void LoadControllers(Ctx& c, const Json& root, SkeletonData& d) {
    const Json* obj = ObjectField(c, root, "controllers", "controllers");
    if (!obj) return;
    for (auto it = obj->begin(); it != obj->end(); ++it) LoadController(c, it.key(), *it, d);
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
    LoadFacings(c, root, *data);
    LoadSkins(c, root, *data, textures);
    LoadSkinSets(c, root, *data);
    for (size_t i = 0; i < data->slots.size(); ++i) {
        const int n = data->slots[i].attachment;
        if (n >= 0 && !SlotHasAttachment(*data, (int)i, n))
            c.Error("slot '" + data->slots[i].name + "': unknown attachment '" + setupNames[i] + "'");
    }
    LoadSockets(c, root, *data);
    LoadEvents(c, root, *data);
    LoadAnimations(c, root, *data);
    LoadMasks(c, root, *data);
    LoadControllers(c, root, *data);
    BuildAttachmentKeys(*data);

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
