// SPDX-License-Identifier: GPL-2.0-or-later

// The menu's styles (style.h). style.json is read with QuickJS's own JSON.parse; layout.js runs in QuickJS too, with a budget
// of time a frame (a script that loops forever is stopped, and the menu goes back to the style it had).

#include "style.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdlib>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "images.h"
#include "library.h"
#include "styles_builtin.h"

extern "C" {
#include "quickjs.h"
}

namespace Flow {

using namespace SwitchFrontend::Ui;

namespace {

constexpr const char* kStyles = "/nx2-flow/styles";

std::string ReadText(const std::string& card_path) {
    std::string out;
    if (std::FILE* f = std::fopen(OnCard(card_path).c_str(), "rb")) {
        char block[4096];
        for (std::size_t n; (n = std::fread(block, 1, sizeof block, f)) > 0;) {
            out.append(block, n);
            if (out.size() > (1u << 20)) { // (a style's text is small: not a file to take in whole)
                break;
            }
        }
        std::fclose(f);
    }
    return out;
}

bool WriteText(const std::string& card_path, const std::string& text) {
    std::FILE* f = std::fopen(OnCard(card_path).c_str(), "wb");
    if (!f) {
        return false;
    }
    const bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
    return std::fclose(f) == 0 && ok;
}

/// "#RRGGBB", "#RRGGBBAA", "#RGB" or [r, g, b, a] (0..255) as the canvas's colour; `fallback` otherwise.
u32 ParseColor(JSContext* ctx, JSValueConst v, u32 fallback) {
    if (JS_IsString(v)) {
        const char* s = JS_ToCString(ctx, v);
        u32 out = fallback;
        if (s && s[0] == '#') {
            const std::size_t n = std::strlen(s + 1);
            unsigned long value = std::strtoul(s + 1, nullptr, 16);
            if (n == 3) {
                const u32 r = (value >> 8) & 0xF, g = (value >> 4) & 0xF, b = value & 0xF;
                out = MakeColor(static_cast<u8>(r * 17), static_cast<u8>(g * 17), static_cast<u8>(b * 17));
            } else if (n == 6) {
                out = MakeColor(static_cast<u8>(value >> 16), static_cast<u8>(value >> 8), static_cast<u8>(value));
            } else if (n == 8) {
                out = MakeColor(static_cast<u8>(value >> 24), static_cast<u8>(value >> 16), static_cast<u8>(value >> 8),
                                static_cast<u8>(value));
            }
        }
        JS_FreeCString(ctx, s);
        return out;
    }
    if (JS_IsArray(v)) {
        int c[4] = {0, 0, 0, 255};
        for (uint32_t k = 0; k < 4; ++k) {
            JSValue e = JS_GetPropertyUint32(ctx, v, k);
            if (!JS_IsUndefined(e)) {
                int32_t n = 0;
                JS_ToInt32(ctx, &n, e);
                c[k] = std::clamp(n, 0, 255);
            }
            JS_FreeValue(ctx, e);
        }
        return MakeColor(static_cast<u8>(c[0]), static_cast<u8>(c[1]), static_cast<u8>(c[2]), static_cast<u8>(c[3]));
    }
    return fallback;
}

/// The values of an object, read with defaults.
struct Reader {
    JSContext* ctx;
    JSValueConst obj;

    JSValue Get(const char* key) const { return JS_GetPropertyStr(ctx, obj, key); }
    bool Has(const char* key) const {
        JSValue v = Get(key);
        const bool has = !JS_IsUndefined(v) && !JS_IsNull(v);
        JS_FreeValue(ctx, v);
        return has;
    }
    double Num(const char* key, double fallback) const {
        JSValue v = Get(key);
        double out = fallback;
        if (JS_IsNumber(v)) {
            JS_ToFloat64(ctx, &out, v);
        }
        JS_FreeValue(ctx, v);
        return out;
    }
    bool Bool(const char* key, bool fallback) const {
        JSValue v = Get(key);
        const bool out = JS_IsBool(v) ? JS_ToBool(ctx, v) != 0 : fallback;
        JS_FreeValue(ctx, v);
        return out;
    }
    std::string Str(const char* key, const std::string& fallback = {}) const {
        JSValue v = Get(key);
        std::string out = fallback;
        if (JS_IsString(v)) {
            const char* s = JS_ToCString(ctx, v);
            if (s) {
                out = s;
            }
            JS_FreeCString(ctx, s);
        }
        JS_FreeValue(ctx, v);
        return out;
    }
    u32 Color(const char* key, u32 fallback) const {
        JSValue v = Get(key);
        const u32 out = ParseColor(ctx, v, fallback);
        JS_FreeValue(ctx, v);
        return out;
    }
    /// A pair of numbers ([a, b]); false when it isn't one.
    bool Pair(const char* key, float& a, float& b) const {
        JSValue v = Get(key);
        bool ok = false;
        if (JS_IsArray(v)) {
            JSValue x = JS_GetPropertyUint32(ctx, v, 0), y = JS_GetPropertyUint32(ctx, v, 1);
            double dx = 0, dy = 0;
            ok = JS_IsNumber(x) && JS_IsNumber(y) && JS_ToFloat64(ctx, &dx, x) == 0 && JS_ToFloat64(ctx, &dy, y) == 0;
            if (ok) {
                a = static_cast<float>(dx);
                b = static_cast<float>(dy);
            }
            JS_FreeValue(ctx, x);
            JS_FreeValue(ctx, y);
        }
        JS_FreeValue(ctx, v);
        return ok;
    }
};

/// Where a gradient's edge is: a share of the screen (0..1), or "floor".
void ParseEdge(JSContext* ctx, JSValueConst obj, const char* key, float& value, bool& floor) {
    JSValue v = JS_GetPropertyStr(ctx, obj, key);
    if (JS_IsString(v)) {
        const char* s = JS_ToCString(ctx, v);
        floor = s && std::strcmp(s, "floor") == 0;
        JS_FreeCString(ctx, s);
    } else if (JS_IsNumber(v)) {
        double d = 0;
        JS_ToFloat64(ctx, &d, v);
        value = static_cast<float>(d);
        floor = false;
    }
    JS_FreeValue(ctx, v);
}

const char* const kColorRoles[] = {"background", "rail", "surface", "surfaceHi", "badge", "accent", "accentDim", "text", "textDim",
                                   "onAccent", "error", "hintBar", "line", "focus", "warnBg", "warnText", "wall", "horizon",
                                   "floorNear", "floorFar"};

u32* ColorRole(const std::string& role) {
    u32* const slots[] = {&kColBg, &kColRail, &kColSurface, &kColSurfaceHi, &kColBadge, &kColAccent, &kColAccentDim, &kColText,
                          &kColTextDim, &kColOnAccent, &kColError, &kColHintBar, &kColLine, &kColFocus, &kColWarnBg, &kColWarnText,
                          &kColShelfTop, &kColShelfHorizon, &kColFloorNear, &kColFloorFar};
    for (std::size_t k = 0; k < std::size(kColorRoles); ++k) {
        if (role == kColorRoles[k]) {
            return slots[k];
        }
    }
    return nullptr;
}

/// A box of a model (x, y, z its middle; w, h, d its size), its six faces as triangles; `label`: which face shows the game's
/// picture (front, back, top...; empty none).
void AddBox(Model& m, float x, float y, float z, float w, float h, float d, u32 color, const std::string& label) {
    const int part = m.tris.empty() ? 0 : std::max(0, m.tris.back().part + 1);
    const float x0 = x - w / 2, x1 = x + w / 2, y0 = y - h / 2, y1 = y + h / 2, z0 = z - d / 2, z1 = z + d / 2;
    // (each face's corners clockwise as seen from outside: TL, TR, BR, BL)
    const float faces[6][4][3] = {
        {{x0, y0, z0}, {x1, y0, z0}, {x1, y1, z0}, {x0, y1, z0}}, // front (towards the eye)
        {{x1, y0, z1}, {x0, y0, z1}, {x0, y1, z1}, {x1, y1, z1}}, // back
        {{x0, y0, z1}, {x0, y0, z0}, {x0, y1, z0}, {x0, y1, z1}}, // left
        {{x1, y0, z0}, {x1, y0, z1}, {x1, y1, z1}, {x1, y1, z0}}, // right
        {{x0, y0, z1}, {x1, y0, z1}, {x1, y0, z0}, {x0, y0, z0}}, // top
        {{x0, y1, z0}, {x1, y1, z0}, {x1, y1, z1}, {x0, y1, z1}}, // bottom
    };
    const char* names[6] = {"front", "back", "left", "right", "top", "bottom"};
    const float uv[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    for (int f = 0; f < 6; ++f) {
        const bool is_label = label == names[f];
        const int idx[2][3] = {{0, 1, 2}, {0, 2, 3}};
        for (const auto& tri : idx) {
            ModelTri t;
            for (int i = 0; i < 3; ++i) {
                std::copy(faces[f][tri[i]], faces[f][tri[i]] + 3, t.p[i]);
                t.uv[i][0] = uv[tri[i]][0];
                t.uv[i][1] = uv[tri[i]][1];
            }
            t.color = color;
            t.label = is_label;
            t.part = part;
            m.tris.push_back(t);
        }
    }
}

/// An OBJ file (v, vt, f, usemtl) as a model: made 1 tall, its middle at 0, y turned to point down; a material named in
/// `materials` takes its colour, one named "label" (or given "label") shows the game's picture.
bool LoadObj(const std::string& card_path, const std::map<std::string, std::string>& materials, Model& m) {
    const std::string text = ReadText(card_path);
    if (text.empty()) {
        return false;
    }
    std::vector<std::array<float, 3>> v;
    std::vector<std::array<float, 2>> vt;
    std::string material;
    struct Face {
        std::vector<std::pair<int, int>> corners;
        std::string material;
    };
    std::vector<Face> faces;
    std::size_t at = 0;
    while (at < text.size()) {
        std::size_t end = text.find('\n', at);
        if (end == std::string::npos) {
            end = text.size();
        }
        const std::string line = text.substr(at, end - at);
        at = end + 1;
        if (line.rfind("v ", 0) == 0) {
            std::array<float, 3> p{};
            std::sscanf(line.c_str() + 2, "%f %f %f", &p[0], &p[1], &p[2]);
            v.push_back(p);
        } else if (line.rfind("vt ", 0) == 0) {
            std::array<float, 2> t{};
            std::sscanf(line.c_str() + 3, "%f %f", &t[0], &t[1]);
            vt.push_back(t);
        } else if (line.rfind("usemtl ", 0) == 0) {
            material = line.substr(7);
            while (!material.empty() && (material.back() == '\r' || material.back() == ' ')) {
                material.pop_back();
            }
        } else if (line.rfind("f ", 0) == 0) {
            Face f;
            f.material = material;
            std::size_t p = 2;
            while (p < line.size()) {
                while (p < line.size() && line[p] == ' ') {
                    ++p;
                }
                if (p >= line.size() || line[p] == '\r') {
                    break;
                }
                int vi = 0, ti = 0;
                vi = std::atoi(line.c_str() + p);
                const std::size_t slash = line.find('/', p), space = line.find(' ', p);
                if (slash != std::string::npos && (space == std::string::npos || slash < space)) {
                    ti = std::atoi(line.c_str() + slash + 1);
                }
                f.corners.push_back({vi, ti});
                p = space == std::string::npos ? line.size() : space;
            }
            if (f.corners.size() >= 3 && f.corners.size() <= 64) {
                faces.push_back(std::move(f));
            }
        }
        if (faces.size() > 20000) {
            break; // (a model of a game on a shelf: a few thousand triangles at most)
        }
    }
    if (v.empty() || faces.empty()) {
        return false;
    }
    float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
    for (const auto& p : v) {
        for (int i = 0; i < 3; ++i) {
            lo[i] = std::min(lo[i], p[i]), hi[i] = std::max(hi[i], p[i]);
        }
    }
    const float tall = std::max(1e-6f, hi[1] - lo[1]);
    const float mid[3] = {(lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2};
    const auto vertex = [&](int i) {
        const int k = i < 0 ? static_cast<int>(v.size()) + i : i - 1;
        return v[static_cast<std::size_t>(std::clamp(k, 0, static_cast<int>(v.size()) - 1))];
    };
    for (const Face& f : faces) {
        const auto found = materials.find(f.material);
        const std::string what = found != materials.end() ? found->second : f.material == "label" ? "label" : "";
        u32 color = 0xFFB4B4B4u;
        if (!what.empty() && what[0] == '#') {
            const unsigned long value = std::strtoul(what.c_str() + 1, nullptr, 16);
            color = MakeColor(static_cast<u8>(value >> 16), static_cast<u8>(value >> 8), static_cast<u8>(value));
        }
        for (std::size_t k = 1; k + 1 < f.corners.size(); ++k) {
            ModelTri t;
            const std::pair<int, int> c3[3] = {f.corners[0], f.corners[k], f.corners[k + 1]};
            for (int i = 0; i < 3; ++i) {
                const auto p = vertex(c3[i].first);
                // (OBJ: y up, z towards the eye; here y down, z away)
                t.p[i][0] = (p[0] - mid[0]) / tall;
                t.p[i][1] = -(p[1] - mid[1]) / tall;
                t.p[i][2] = -(p[2] - mid[2]) / tall;
                const int ti = c3[i].second;
                if (ti != 0 && !vt.empty()) {
                    const int tk = std::clamp(ti < 0 ? static_cast<int>(vt.size()) + ti : ti - 1, 0, static_cast<int>(vt.size()) - 1);
                    t.uv[i][0] = vt[tk][0];
                    t.uv[i][1] = 1.0f - vt[tk][1];
                } else {
                    t.uv[i][0] = t.uv[i][1] = 0.0f;
                }
            }
            // (z was turned: the corners' order too, so they stay clockwise from outside)
            std::swap(t.p[1], t.p[2]);
            std::swap(t.uv[1], t.uv[2]);
            t.color = color;
            t.label = what == "label";
            m.tris.push_back(t);
        }
    }
    return true;
}

/// A model of style.json: {"parts": [{"box": [x, y, z, w, h, d], "color": "#hex", "label": "front"}...]} or
/// {"file": "models/x.obj", "materials": {"name": "#hex" | "label"}}; "labelColor" for a label with no picture.
Model ParseModel(JSContext* ctx, JSValueConst def, const Style& style) {
    Model m;
    const Reader r{ctx, def};
    m.label_color = r.Color("labelColor", m.label_color);
    if (JSValue parts = r.Get("parts"); JS_IsArray(parts)) {
        int64_t n = 0;
        JS_GetLength(ctx, parts, &n);
        for (int64_t k = 0; k < n && k < 200; ++k) {
            JSValue part = JS_GetPropertyUint32(ctx, parts, static_cast<uint32_t>(k));
            if (JS_IsObject(part)) {
                const Reader pr{ctx, part};
                JSValue box = pr.Get("box");
                float b[6] = {0, 0, 0, 0.1f, 0.1f, 0.1f};
                if (JS_IsArray(box)) {
                    for (uint32_t i = 0; i < 6; ++i) {
                        JSValue e = JS_GetPropertyUint32(ctx, box, i);
                        double d = b[i];
                        if (JS_IsNumber(e) && JS_ToFloat64(ctx, &d, e) == 0 && std::isfinite(d)) {
                            b[i] = static_cast<float>(d);
                        }
                        JS_FreeValue(ctx, e);
                    }
                }
                JS_FreeValue(ctx, box);
                AddBox(m, b[0], b[1], b[2], b[3], b[4], b[5], pr.Color("color", 0xFFB4B4B4u), pr.Str("label"));
            }
            JS_FreeValue(ctx, part);
        }
        JS_FreeValue(ctx, parts);
    } else {
        JS_FreeValue(ctx, parts);
    }
    if (const std::string file = r.Str("file"); !file.empty() && !style.folder.empty()) {
        std::map<std::string, std::string> materials;
        if (JSValue mats = r.Get("materials"); JS_IsObject(mats)) {
            JSPropertyEnum* props = nullptr;
            uint32_t count = 0;
            if (JS_GetOwnPropertyNames(ctx, &props, &count, mats, JS_GPN_STRING_MASK | JS_GPN_ENUM_ONLY) == 0) {
                for (uint32_t k = 0; k < count; ++k) {
                    const char* name = JS_AtomToCString(ctx, props[k].atom);
                    JSValue val = JS_GetProperty(ctx, mats, props[k].atom);
                    if (const char* str = JS_IsString(val) ? JS_ToCString(ctx, val) : nullptr) {
                        materials[name ? name : ""] = str;
                        JS_FreeCString(ctx, str);
                    }
                    if (materials[name ? name : ""] != "label") {
                        // (as "#RRGGBB", what the OBJ reader takes: from "#RGB", "#RRGGBBAA" or [r, g, b] too)
                        const u32 color = ParseColor(ctx, val, 0xFFB4B4B4u);
                        char hex[8];
                        std::snprintf(hex, sizeof hex, "#%06X", static_cast<unsigned>(color & 0xFFFFFFu));
                        materials[name ? name : ""] = hex;
                    }
                    JS_FreeValue(ctx, val);
                    JS_FreeCString(ctx, name);
                }
                JS_FreePropertyEnum(ctx, props, count);
            }
            JS_FreeValue(ctx, mats);
        } else {
            JS_FreeValue(ctx, mats);
        }
        LoadObj(style.folder + "/" + file, materials, m);
    }
    return m;
}

/// style.json into `out` (its folder's files are read later, when drawn). False, with out.problem, when it isn't JSON.
bool ParseStyle(const std::string& text, Style& out) {
    JSRuntime* rt = JS_NewRuntime();
    JSContext* ctx = JS_NewContext(rt);
    JSValue root = JS_ParseJSON(ctx, text.data(), text.size(), "style.json");
    bool ok = !JS_IsException(root) && JS_IsObject(root);
    if (!ok) {
        JSValue e = JS_GetException(ctx);
        const char* s = JS_ToCString(ctx, e);
        out.problem = std::string{"style.json isn't JSON: "} + (s ? s : "?");
        JS_FreeCString(ctx, s);
        JS_FreeValue(ctx, e);
    } else {
        const Reader r{ctx, root};
        out.name = r.Str("name", out.id);
        out.author = r.Str("author");
        out.description = r.Str("description");
        out.native = out.builtin ? r.Str("native") : std::string{};
        out.endless = r.Bool("endless", true);
        const bool endless_said = [&] {
            JSValue e = r.Get("endless");
            const bool said = !JS_IsUndefined(e);
            JS_FreeValue(ctx, e);
            return said;
        }();
        out.folders = r.Bool("folders", false);
        out.theme = r.Str("theme", "user");
        out.layout_name = r.Str("layout", "layout.js");
        if (JSValue arr = r.Get("arrange"); JS_IsObject(arr)) {
            const Reader a{ctx, arr};
            out.arrange = true;
            out.arrange_columns = std::clamp(static_cast<int>(a.Num("columns", 4)), 1, 12);
            out.arrange_rows = std::clamp(static_cast<int>(a.Num("rows", 3)), 1, 8);
            JS_FreeValue(ctx, arr);
        } else {
            JS_FreeValue(ctx, arr);
        }
        if (JSValue nav = r.Get("navigation"); JS_IsObject(nav)) {
            const Reader n{ctx, nav};
            out.navigation = n.Str("type", "line");
            out.columns = std::max(1, static_cast<int>(n.Num("columns", 1)));
            JS_FreeValue(ctx, nav);
        } else {
            JS_FreeValue(ctx, nav);
        }
        if (!endless_said && (out.arrange || out.navigation == "grid")) {
            out.endless = false; // (a grid that doesn't say: its rows end)
        }
        if (JSValue colors = r.Get("colors"); JS_IsObject(colors)) {
            for (const char* role : kColorRoles) {
                JSValue v = JS_GetPropertyStr(ctx, colors, role);
                if (!JS_IsUndefined(v)) {
                    out.colors[role] = ParseColor(ctx, v, 0xFF000000u);
                }
                JS_FreeValue(ctx, v);
            }
            JS_FreeValue(ctx, colors);
        } else {
            JS_FreeValue(ctx, colors);
        }
        JSValue bg = r.Get("background");
        if (JS_IsArray(bg)) {
            int64_t n = 0;
            JS_GetLength(ctx, bg, &n);
            for (int64_t k = 0; k < n && k < 32; ++k) {
                JSValue l = JS_GetPropertyUint32(ctx, bg, static_cast<uint32_t>(k));
                if (JS_IsObject(l)) {
                    const Reader lr{ctx, l};
                    StyleLayer layer;
                    layer.type = lr.Str("type", "gradient");
                    layer.color = lr.Color("color", 0xFFFFFFFFu);
                    layer.top = lr.Color("top", kColShelfTop);
                    layer.bottom = lr.Color("bottom", kColShelfHorizon);
                    ParseEdge(ctx, l, "from", layer.from, layer.from_floor);
                    ParseEdge(ctx, l, "to", layer.to, layer.to_floor);
                    layer.file = lr.Str("file");
                    layer.fit = lr.Str("fit", "cover");
                    layer.alpha = static_cast<float>(lr.Num("alpha", 1.0));
                    float a = 0, b = 0;
                    if (lr.Pair("scroll", a, b)) {
                        layer.scroll_x = a, layer.scroll_y = b;
                    }
                    if (lr.Pair("size", a, b)) {
                        layer.size_min = a, layer.size_max = b;
                    } else if (lr.Has("size")) {
                        layer.size_min = layer.size_max = static_cast<float>(lr.Num("size", layer.size_min));
                    }
                    layer.line = std::clamp(static_cast<float>(lr.Num("line", 1)), 0.0f, 40.0f);
                    layer.flat = std::clamp(static_cast<float>(lr.Num("flat", 0.6)), 0.0f, 1.0f);
                    if (JSValue p = lr.Get("pulse"); JS_IsArray(p)) {
                        JSValue x = JS_GetPropertyUint32(ctx, p, 0), y = JS_GetPropertyUint32(ctx, p, 1), z = JS_GetPropertyUint32(ctx, p, 2);
                        double dx = 1, dy = 1, dz = 0;
                        JS_ToFloat64(ctx, &dx, x), JS_ToFloat64(ctx, &dy, y), JS_ToFloat64(ctx, &dz, z);
                        layer.pulse_min = static_cast<float>(dx), layer.pulse_max = static_cast<float>(dy), layer.pulse_period = static_cast<float>(dz);
                        JS_FreeValue(ctx, x), JS_FreeValue(ctx, y), JS_FreeValue(ctx, z);
                        JS_FreeValue(ctx, p);
                    } else {
                        JS_FreeValue(ctx, p);
                    }
                    layer.x = static_cast<float>(lr.Num("x", 0.5));
                    layer.y = static_cast<float>(lr.Num("y", 0.5));
                    layer.radius = static_cast<float>(lr.Num("radius", 300));
                    layer.count = std::clamp(static_cast<int>(lr.Num("count", 3)), 0, 400);
                    layer.speed = static_cast<float>(lr.Num("speed", 1));
                    layer.amplitude = static_cast<float>(lr.Num("amplitude", 30));
                    layer.wavelength = std::max(20.0f, static_cast<float>(lr.Num("wavelength", 400)));
                    layer.thickness = static_cast<float>(lr.Num("thickness", 80));
                    layer.seed = static_cast<int>(lr.Num("seed", 1));
                    layer.images = lr.Str("images", layer.images);
                    layer.fallback = lr.Str("fallback", layer.fallback);
                    out.background.push_back(std::move(layer));
                }
                JS_FreeValue(ctx, l);
            }
        }
        JS_FreeValue(ctx, bg);
        if (JSValue cover = r.Get("cover"); JS_IsObject(cover)) {
            const Reader c{ctx, cover};
            out.reflection = c.Bool("reflection", true);
            out.floating = c.Bool("float", true);
            out.cases = c.Bool("case", true);
            out.outline_color = c.Color("outline", 0);
            out.pixelate = std::clamp(static_cast<int>(c.Num("pixelate", 0)), 0, 32);
            JS_FreeValue(ctx, cover);
        } else {
            JS_FreeValue(ctx, cover);
        }
        if (JSValue text = r.Get("text"); JS_IsObject(text)) {
            const Reader t{ctx, text};
            out.show_header = t.Bool("header", true);
            out.show_host = t.Bool("host", true);
            out.show_counter = t.Bool("counter", true);
            const auto line = [&](const char* key, bool& show, int& y, int& size) {
                JSValue v = t.Get(key);
                if (JS_IsBool(v)) {
                    show = JS_ToBool(ctx, v) != 0;
                } else if (JS_IsObject(v)) {
                    const Reader l{ctx, v};
                    show = l.Bool("show", true);
                    y = static_cast<int>(l.Num("y", y));
                    size = std::clamp(static_cast<int>(l.Num("size", size)), 10, 120);
                }
                JS_FreeValue(ctx, v);
            };
            // (the title's and subtitle's place across, alignment, wrapping and colour)
            for (const bool sub : {false, true}) {
                JSValue v = t.Get(sub ? "subtitle" : "title");
                if (JS_IsObject(v)) {
                    const Reader l{ctx, v};
                    (sub ? out.subtitle_x : out.title_x) = static_cast<int>(l.Num("x", -1));
                    (sub ? out.subtitle_align : out.title_align) = l.Str("align", "center");
                    (sub ? out.subtitle_color : out.title_color) = l.Color("color", 0u);
                    if (!sub) {
                        out.title_width = static_cast<int>(l.Num("width", 0));
                        out.title_lines = std::clamp(static_cast<int>(l.Num("lines", 1)), 1, 4);
                    }
                }
                JS_FreeValue(ctx, v);
            }
            if (JSValue fol = t.Get("folder"); JS_IsBool(fol)) {
                out.folder_title = JS_ToBool(ctx, fol) != 0;
            } else if (JS_IsObject(fol)) {
                const Reader fr{ctx, fol};
                out.folder_title = fr.Bool("show", true);
                out.folder_x = static_cast<int>(fr.Num("x", out.folder_x));
                out.folder_y = static_cast<int>(fr.Num("y", out.folder_y));
                out.folder_size = std::clamp(static_cast<int>(fr.Num("size", out.folder_size)), 10, 64);
                out.folder_color = fr.Color("color", 0u);
                out.folder_background = fr.Color("background", 0u);
                JS_FreeValue(ctx, fol);
            } else {
                JS_FreeValue(ctx, fol);
            }
            if (JSValue bat = t.Get("battery"); JS_IsBool(bat)) {
                out.show_battery = JS_ToBool(ctx, bat) != 0;
            } else if (JS_IsObject(bat)) {
                const Reader br{ctx, bat};
                out.show_battery = br.Bool("show", true);
                out.battery_x = static_cast<int>(br.Num("x", out.battery_x));
                out.battery_y = static_cast<int>(br.Num("y", out.battery_y));
                out.battery_size = std::clamp(static_cast<int>(br.Num("size", out.battery_size)), 10, 64);
                JS_FreeValue(ctx, bat);
            } else {
                JS_FreeValue(ctx, bat);
            }
            if (t.Str("font") == "pixel") {
                out.pixel_font = std::clamp(static_cast<int>(t.Num("pixel", 3)), 2, 8);
            }
            if (JSValue list = t.Get("texts"); JS_IsArray(list)) {
                int64_t n = 0;
                JS_GetLength(ctx, list, &n);
                for (int64_t k = 0; k < n && k < 16; ++k) {
                    JSValue e = JS_GetPropertyUint32(ctx, list, static_cast<uint32_t>(k));
                    if (JS_IsObject(e)) {
                        const Reader er{ctx, e};
                        Style::Text tx;
                        tx.text = er.Str("text");
                        tx.x = static_cast<int>(er.Num("x", -1));
                        tx.y = static_cast<int>(er.Num("y", 40));
                        tx.size = std::clamp(static_cast<int>(er.Num("size", 20)), 8, 96);
                        tx.color = er.Color("color", 0);
                        tx.blink = static_cast<float>(er.Num("blink", 0));
                        tx.align = er.Str("align", "left");
                        out.texts.push_back(std::move(tx));
                    }
                    JS_FreeValue(ctx, e);
                }
                JS_FreeValue(ctx, list);
            } else {
                JS_FreeValue(ctx, list);
            }
            line("title", out.show_title, out.title_y, out.title_size);
            line("subtitle", out.show_subtitle, out.subtitle_y, out.subtitle_size);
            if (JSValue clock = t.Get("clock"); JS_IsObject(clock) || JS_IsBool(clock)) {
                if (JS_IsBool(clock)) {
                    out.show_clock = JS_ToBool(ctx, clock) != 0;
                } else {
                    const Reader cr{ctx, clock};
                    out.show_clock = cr.Bool("show", true);
                    out.clock_x = static_cast<int>(cr.Num("x", -1));
                    out.clock_y = static_cast<int>(cr.Num("y", 40));
                    out.clock_size = std::clamp(static_cast<int>(cr.Num("size", 20)), 10, 96);
                }
                JS_FreeValue(ctx, clock);
            } else {
                JS_FreeValue(ctx, clock);
            }
            JS_FreeValue(ctx, text);
        } else {
            JS_FreeValue(ctx, text);
        }
        if (JSValue buttons = r.Get("buttons"); JS_IsObject(buttons)) {
            const Reader b{ctx, buttons};
            out.show_corners = b.Bool("corners", true);
            out.focus_sides = b.Bool("sides", false);
            out.key_x = b.Str("x", out.key_x);
            out.key_y = b.Str("y", out.key_y);
            out.labels = b.Bool("labels", true);
            out.start_hint = b.Bool("startHint", false);
            if (JSValue row = b.Get("row"); JS_IsObject(row)) {
                const Reader rr{ctx, row};
                out.button_row_y = static_cast<int>(rr.Num("y", 560));
                out.button_row_gap = static_cast<int>(rr.Num("gap", 100));
                JSValue items = rr.Get("items");
                if (JS_IsArray(items)) {
                    int64_t n = 0;
                    JS_GetLength(ctx, items, &n);
                    for (int64_t k = 0; k < n && k < 10; ++k) {
                        JSValue e = JS_GetPropertyUint32(ctx, items, static_cast<uint32_t>(k));
                        if (const char* str = JS_IsString(e) ? JS_ToCString(ctx, e) : nullptr) {
                            out.button_row.push_back(str);
                            JS_FreeCString(ctx, str);
                        }
                        JS_FreeValue(ctx, e);
                    }
                }
                JS_FreeValue(ctx, items);
                JS_FreeValue(ctx, row);
            } else {
                JS_FreeValue(ctx, row);
            }
            JSValue pills = b.Get("pills");
            if (JS_IsBool(pills)) {
                out.show_pills = JS_ToBool(ctx, pills) != 0;
            } else if (JS_IsArray(pills)) {
                int64_t n = 0;
                JS_GetLength(ctx, pills, &n);
                if (n == 0) {
                    out.show_pills = false;
                }
                for (int64_t k = 0; k < n && k < 12; ++k) {
                    JSValue p = JS_GetPropertyUint32(ctx, pills, static_cast<uint32_t>(k));
                    if (JS_IsObject(p)) {
                        const Reader pr{ctx, p};
                        out.pills.push_back({pr.Str("action"), pr.Str("label")});
                    }
                    JS_FreeValue(ctx, p);
                }
            }
            JS_FreeValue(ctx, pills);
            JS_FreeValue(ctx, buttons);
        } else {
            JS_FreeValue(ctx, buttons);
        }
        JSValue panels = r.Get("panels");
        if (JS_IsArray(panels)) {
            int64_t n = 0;
            JS_GetLength(ctx, panels, &n);
            for (int64_t k = 0; k < n && k < 32; ++k) {
                JSValue e = JS_GetPropertyUint32(ctx, panels, static_cast<uint32_t>(k));
                if (JS_IsObject(e)) {
                    const Reader pr{ctx, e};
                    Style::Panel p;
                    p.kind = pr.Str("type", pr.Has("file") ? "image" : "box");
                    p.x = static_cast<float>(pr.Num("x", 0)), p.y = static_cast<float>(pr.Num("y", 0));
                    p.w = static_cast<float>(pr.Num("w", 100)), p.h = static_cast<float>(pr.Num("h", 40));
                    p.radius = static_cast<float>(pr.Num("radius", 12));
                    p.top = pr.Color("top", pr.Color("color", p.top));
                    p.bottom = pr.Color("bottom", p.top);
                    p.file = pr.Str("file");
                    p.alpha = static_cast<float>(pr.Num("alpha", 1));
                    p.shadow = pr.Bool("shadow", false);
                    out.panels.push_back(std::move(p));
                }
                JS_FreeValue(ctx, e);
            }
        }
        JS_FreeValue(ctx, panels);
        JSValue buttons = r.Get("buttons");
        if (JS_IsObject(buttons)) {
            JSValue items = JS_GetPropertyStr(ctx, buttons, "items");
            if (JS_IsArray(items)) {
                int64_t n = 0;
                JS_GetLength(ctx, items, &n);
                for (int64_t k = 0; k < n && k < 16; ++k) {
                    JSValue e = JS_GetPropertyUint32(ctx, items, static_cast<uint32_t>(k));
                    if (JS_IsObject(e)) {
                        const Reader br{ctx, e};
                        Style::Button b;
                        b.action = br.Str("action");
                        b.x = static_cast<float>(br.Num("x", 0)), b.y = static_cast<float>(br.Num("y", 0));
                        b.size = static_cast<float>(br.Num("size", 64));
                        b.w = static_cast<float>(br.Num("w", 0));
                        b.h = static_cast<float>(br.Num("h", 0));
                        b.shape = br.Str("shape", "circle");
                        b.background = br.Color("background", b.background);
                        b.color = br.Color("color", b.color);
                        b.icon = br.Str("icon");
                        b.file = br.Str("file");
                        b.hint = br.Bool("hint", true);
                        b.ring = br.Color("ring", 0u);
                        b.ring_width = std::clamp(static_cast<float>(br.Num("ringWidth", 3)), 0.0f, 20.0f);
                        b.text = br.Str("text");
                        b.text_size = std::clamp(static_cast<float>(br.Num("textSize", 16)), 8.0f, 64.0f);
                        b.shadow = br.Bool("shadow", true);
                        out.buttons.push_back(std::move(b));
                    }
                    JS_FreeValue(ctx, e);
                }
            }
            JS_FreeValue(ctx, items);
        }
        JS_FreeValue(ctx, buttons);
        if (JSValue models = r.Get("models"); JS_IsObject(models)) {
            JSPropertyEnum* props = nullptr;
            uint32_t count = 0;
            if (JS_GetOwnPropertyNames(ctx, &props, &count, models, JS_GPN_STRING_MASK | JS_GPN_ENUM_ONLY) == 0) {
                for (uint32_t k = 0; k < count && k < 32; ++k) {
                    const char* name = JS_AtomToCString(ctx, props[k].atom);
                    JSValue def = JS_GetProperty(ctx, models, props[k].atom);
                    if (name && JS_IsObject(def)) {
                        out.models[name] = ParseModel(ctx, def, out);
                    }
                    JS_FreeValue(ctx, def);
                    JS_FreeCString(ctx, name);
                }
                JS_FreePropertyEnum(ctx, props, count);
            }
            JS_FreeValue(ctx, models);
        } else {
            JS_FreeValue(ctx, models);
        }
        if (JSValue snd = r.Get("sounds"); JS_IsObject(snd)) {
            const Reader sr{ctx, snd};
            for (const char* name : {"move", "focus", "select", "start", "back", "open", "close", "page", "style", "carry", "drop", "error",
                                     "ask", "toggle"}) {
                if (std::string file = sr.Str(name); !file.empty()) {
                    out.sounds[name] = file;
                }
            }
            out.sounds_volume = std::clamp(static_cast<float>(sr.Num("volume", 1)), 0.0f, 1.0f);
            JS_FreeValue(ctx, snd);
        } else {
            JS_FreeValue(ctx, snd);
        }
        if (JSValue mus = r.Get("music"); JS_IsString(mus)) {
            out.music = r.Str("music");
            JS_FreeValue(ctx, mus);
        } else if (JS_IsObject(mus)) {
            const Reader mr{ctx, mus};
            out.music = mr.Str("file");
            out.music_volume = std::clamp(static_cast<float>(mr.Num("volume", 0.7)), 0.0f, 1.0f);
            out.music_loop = mr.Bool("loop", true);
            if (JSValue pg = mr.Get("perGame"); JS_IsBool(pg)) {
                out.music_per_game = JS_ToBool(ctx, pg) ? "/nx2-flow/music" : "";
                JS_FreeValue(ctx, pg);
            } else {
                JS_FreeValue(ctx, pg);
                out.music_per_game = mr.Str("perGame");
            }
            JS_FreeValue(ctx, mus);
        } else {
            JS_FreeValue(ctx, mus);
        }
        if (JSValue cursor = r.Get("cursor"); JS_IsObject(cursor)) {
            const Reader c{ctx, cursor};
            out.cursor_file = c.Str("image");
            out.cursor_shape = c.Str("shape");
            float a = 0, b = 0;
            if (c.Pair("hotspot", a, b)) {
                out.cursor_hot_x = static_cast<int>(a), out.cursor_hot_y = static_cast<int>(b);
            }
            out.cursor_size = std::clamp(static_cast<int>(c.Num("size", 48)), 8, 256);
            out.cursor_player = c.Bool("player", false);
            out.cursor_player_text = c.Str("playerText", "P1");
            out.cursor_player_color = c.Color("playerColor", out.cursor_player_color);
            JS_FreeValue(ctx, cursor);
        } else {
            JS_FreeValue(ctx, cursor);
        }
    }
    JS_FreeValue(ctx, root);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
    return ok;
}

const BuiltinStyle* Builtin(const std::string& id) {
    for (const BuiltinStyle& b : kBuiltinStyles) {
        if (id == b.id) {
            return &b;
        }
    }
    return nullptr;
}

// ---------------------------------------------------------------------------------------------- drawing a background

float Hash(int a, int b) {
    u32 h = static_cast<u32>(a) * 374761393u + static_cast<u32>(b) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 0xFFFF) / 65535.0f;
}

u32 Faded(u32 color, float alpha) {
    const float a = ((color >> 24) & 0xFF) / 255.0f * std::clamp(alpha, 0.0f, 1.0f);
    return WithAlpha(color, static_cast<u8>(a * 255.0f + 0.5f));
}

/// A picture into a rectangle, in software: the nearest pixel, its alpha kept.
void BlitSoft(Canvas& c, const Image& img, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, float alpha) {
    const int xa = std::max(0, static_cast<int>(x0)), xb = std::min(c.Width(), static_cast<int>(std::ceil(x1)));
    const int ya = std::max(0, static_cast<int>(y0)), yb = std::min(c.Height(), static_cast<int>(std::ceil(y1)));
    if (xa >= xb || ya >= yb || x1 <= x0 || y1 <= y0) {
        return;
    }
    for (int y = ya; y < yb; ++y) {
        const float v = v0 + (v1 - v0) * ((y + 0.5f - y0) / (y1 - y0));
        const int vy = std::clamp(static_cast<int>(v * img.h), 0, img.h - 1);
        for (int x = xa; x < xb; ++x) {
            const float u = u0 + (u1 - u0) * ((x + 0.5f - x0) / (x1 - x0));
            const int ux = ((static_cast<int>(std::floor(u * img.w)) % img.w) + img.w) % img.w;
            const u32 px = img.px[static_cast<std::size_t>(vy) * img.w + ux];
            const u32 a = static_cast<u32>(((px >> 24) & 0xFF) * std::clamp(alpha, 0.0f, 1.0f));
            if (a > 0) {
                c.Blend(x, y, px | 0xFF000000u, static_cast<u8>(a));
            }
        }
    }
}

void Picture(Canvas& c, const Image& img, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, float alpha) {
    if (GpuSink* gpu = GpuFor(c)) {
        gpu->Picture(img, x0, y0, x1, y1, u0, v0, u1, v1, alpha);
    } else {
        BlitSoft(c, img, x0, y0, x1, y1, u0, v0, u1, v1, alpha);
    }
}

/// A soft disc: its middle `inner`, fading to `outer` at its edge.
void SoftDisc(Canvas& c, float cx, float cy, float r, u32 inner, u32 outer) {
    if (GpuSink* gpu = GpuFor(c)) {
        constexpr int kSides = 24;
        float xy[kSides * 6];
        u32 col[kSides * 3];
        for (int k = 0; k < kSides; ++k) {
            const float a0 = 6.2831853f * k / kSides, a1 = 6.2831853f * (k + 1) / kSides;
            xy[6 * k] = cx, xy[6 * k + 1] = cy;
            xy[6 * k + 2] = cx + r * std::cos(a0), xy[6 * k + 3] = cy + r * std::sin(a0);
            xy[6 * k + 4] = cx + r * std::cos(a1), xy[6 * k + 5] = cy + r * std::sin(a1);
            col[3 * k] = inner, col[3 * k + 1] = outer, col[3 * k + 2] = outer;
        }
        gpu->Triangles(xy, col, kSides * 3);
        return;
    }
    // (software: a few rings, from the edge inwards)
    for (int ring = 4; ring >= 1; --ring) {
        const float t = ring / 4.0f;
        FillDisc(c, cx, cy, r * t, MixColor(inner, outer, t * t));
    }
}

/// A ribbon across the screen: its middle line a sine, `thick` tall, the colour strongest in its middle.
void Ribbon(Canvas& c, float base, float amplitude, float wavelength, float phase, float thick, u32 color) {
    const int W = c.Width();
    constexpr int kStep = 16;
    if (GpuSink* gpu = GpuFor(c)) {
        std::vector<float> xy;
        std::vector<u32> col;
        const u32 clear = WithAlpha(color, 0);
        for (int x = 0; x < W; x += kStep) {
            const float x1 = static_cast<float>(std::min(W, x + kStep));
            const float m0 = base + amplitude * std::sin(x / wavelength * 6.2831853f + phase);
            const float m1 = base + amplitude * std::sin(x1 / wavelength * 6.2831853f + phase);
            for (int half = 0; half < 2; ++half) {
                const float e = half == 0 ? -thick / 2 : thick / 2;
                const float pts[12] = {static_cast<float>(x), m0, x1, m1, x1, m1 + e, static_cast<float>(x), m0, x1, m1 + e,
                                       static_cast<float>(x), m0 + e};
                const u32 cs[6] = {color, color, clear, color, clear, clear};
                xy.insert(xy.end(), pts, pts + 12);
                col.insert(col.end(), cs, cs + 6);
            }
        }
        gpu->Triangles(xy.data(), col.data(), static_cast<int>(col.size()));
        return;
    }
    const u8 a = static_cast<u8>((color >> 24) & 0xFF);
    for (int x = 0; x < W; x += 4) {
        const float m = base + amplitude * std::sin(x / wavelength * 6.2831853f + phase);
        for (int k = -2; k <= 2; ++k) { // (five bands, faint at the edges)
            const float band = thick / 5.0f;
            const u8 ba = static_cast<u8>(a * (1.0f - std::abs(k) / 3.0f));
            c.FillRect(x, static_cast<int>(m + k * band - band / 2), 4, static_cast<int>(band + 1), WithAlpha(color, ba));
        }
    }
}

/// Where a picture of `w` x `h` goes on the screen, and which part of it, as `fit` says: cover (fills the screen, its sides
/// cut off), contain (all of it, bands left), stretch, or center (its own size). Its own shape is always kept but in stretch.
void Fit(const std::string& fit, float W, float H, float iw, float ih, float ax, float ay, float& x0, float& y0, float& x1, float& y1) {
    float w = W, h = H;
    if (fit == "contain" || fit == "cover") {
        const float s = fit == "cover" ? std::max(W / iw, H / ih) : std::min(W / iw, H / ih);
        w = iw * s, h = ih * s;
    } else if (fit == "center") {
        w = iw, h = ih;
    }
    x0 = (W - w) * ax, y0 = (H - h) * ay, x1 = x0 + w, y1 = y0 + h;
}

bool IsPicture(const std::string& name) {
    if (name.size() < 5) {
        return false;
    }
    std::string ext = name.substr(name.size() - 4);
    for (char& ch : ext) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return ext == ".jpg" || ext == ".png" || ext == ".gif" || (name.size() > 5 && name.substr(name.size() - 5) == ".jpeg");
}

/// A game's own background: <folder>/<key>/ (one of its pictures at random) or <folder>/<key>.jpg/.png/.gif; key its title
/// id, then its name. Empty when it has none.
std::string GamePicture(const std::string& folder, const StyleSelected& sel) {
    for (const std::string& key : {sel.id, sel.name}) {
        if (key.empty()) {
            continue;
        }
        const std::string dir = folder + "/" + key;
        std::vector<std::string> files;
        ListFolders(dir, &files);
        std::vector<std::string> pictures;
        for (const std::string& f : files) {
            if (IsPicture(f)) {
                pictures.push_back(dir + "/" + f);
            }
        }
        if (!pictures.empty()) {
            return pictures[static_cast<std::size_t>(std::rand()) % pictures.size()];
        }
        for (const char* ext : {".jpg", ".png", ".gif", ".jpeg"}) {
            if (Exists(dir + ext)) {
                return dir + ext;
            }
        }
    }
    return {};
}

void DrawLayer(Canvas& c, const Style& style, StyleLayer& l, float time, float floor, const StyleSelected& sel) {
    const float W = static_cast<float>(c.Width()), H = static_cast<float>(c.Height());
    float alpha = l.alpha;
    if (l.pulse_period > 0.0f) {
        const float t = 0.5f + 0.5f * std::sin(time / l.pulse_period * 6.2831853f);
        alpha *= l.pulse_min + (l.pulse_max - l.pulse_min) * t;
    }
    if (l.type == "gradient") {
        const float y0 = l.from_floor ? floor : l.from * H, y1 = l.to_floor ? floor : l.to * H;
        if (y1 > y0) {
            FillGradientV(c, 0, static_cast<int>(y0), c.Width(), static_cast<int>(std::ceil(y1 - y0)), Faded(l.top, alpha),
                          Faded(l.bottom, alpha));
        }
    } else if (l.type == "image") {
        if (!l.loaded) {
            l.loaded = true;
            const std::string path = OnCard(style.folder + "/" + l.file);
            const bool gif = l.file.size() > 4 && (l.file.substr(l.file.size() - 4) == ".gif" || l.file.substr(l.file.size() - 4) == ".GIF");
            if (gif) {
                Images::LoadAnimation(path, l.frames, l.delays_ms, 1280);
                l.total_ms = 0;
                for (int d : l.delays_ms) {
                    l.total_ms += d;
                }
            } else {
                Image img;
                if (Images::LoadPicture(path, img, 1920)) {
                    l.frames.push_back(std::move(img));
                }
            }
        }
        if (l.frames.empty()) {
            return;
        }
        std::size_t frame = 0;
        if (l.frames.size() > 1 && l.total_ms > 0) {
            int at = static_cast<int>(std::fmod(time * 1000.0f, static_cast<float>(l.total_ms)));
            while (frame + 1 < l.frames.size() && at >= l.delays_ms[frame]) {
                at -= l.delays_ms[frame++];
            }
        }
        const Image& img = l.frames[frame];
        const float iw = static_cast<float>(img.w), ih = static_cast<float>(img.h);
        float x0 = 0, y0 = 0, x1 = W, y1 = H, u0 = 0, v0 = 0, u1 = 1, v1 = 1;
        if (l.fit == "tile") {
            u1 = W / iw, v1 = H / ih;
        } else {
            Fit(l.fit, W, H, iw, ih, l.x, l.y, x0, y0, x1, y1);
        }
        const float sx = l.scroll_x * time, sy = l.scroll_y * time;
        if (l.fit == "tile") {
            u0 -= sx / iw, u1 -= sx / iw, v0 -= sy / ih, v1 -= sy / ih;
        } else {
            const float ox = std::fmod(sx, W), oy = std::fmod(sy, H);
            x0 += ox, x1 += ox, y0 += oy, y1 += oy;
            if (ox != 0.0f || oy != 0.0f) {
                const float wx = ox > 0 ? -W : W, wy = oy > 0 ? -H : H;
                if (ox != 0.0f) {
                    Picture(c, img, x0 + wx, y0, x1 + wx, y1, u0, v0, u1, v1, alpha);
                }
                if (oy != 0.0f) {
                    Picture(c, img, x0, y0 + wy, x1, y1 + wy, u0, v0, u1, v1, alpha);
                }
                if (ox != 0.0f && oy != 0.0f) {
                    Picture(c, img, x0 + wx, y0 + wy, x1 + wx, y1 + wy, u0, v0, u1, v1, alpha);
                }
            }
        }
        Picture(c, img, x0, y0, x1, y1, u0, v0, u1, v1, alpha);
    } else if (l.type == "waves") {
        for (int k = 0; k < l.count; ++k) {
            const float phase = time * l.speed * (1.0f + 0.35f * k) + k * 1.7f;
            const float base = l.y * H + (k - (l.count - 1) / 2.0f) * l.thickness * 0.35f;
            Ribbon(c, base, l.amplitude * (1.0f - 0.18f * k), l.wavelength * (1.0f + 0.22f * k), phase, l.thickness,
                   Faded(l.color, alpha * (1.0f - 0.15f * k)));
        }
    } else if (l.type == "bubbles") {
        for (int k = 0; k < l.count; ++k) {
            const float size = l.size_min + (l.size_max - l.size_min) * Hash(l.seed, k);
            const float span = H + 2 * size;
            const float rise = std::fmod(Hash(l.seed, k + 101) * span + time * l.speed * (0.5f + Hash(l.seed, k + 7)), span);
            const float x = Hash(l.seed, k + 53) * W + std::sin(time * 0.5f + k) * size * 0.4f;
            const float y = H + size - rise;
            SoftDisc(c, x, y, size, Faded(l.color, alpha * 0.55f), Faded(l.color, alpha * 0.10f));
        }
    } else if (l.type == "particles") {
        for (int k = 0; k < l.count; ++k) {
            const float size = l.size_min + (l.size_max - l.size_min) * Hash(l.seed, k);
            const float x = std::fmod(Hash(l.seed, k + 11) * W + time * l.speed * (0.3f + Hash(l.seed, k + 3)), W);
            const float y = Hash(l.seed, k + 29) * H + std::sin(time * 0.7f + k) * 6.0f;
            const float twinkle = 0.5f + 0.5f * std::sin(time * (1.0f + Hash(l.seed, k + 5) * 2.0f) + k);
            SoftDisc(c, x, y, size, Faded(l.color, alpha * twinkle), Faded(l.color, 0.0f));
        }
    } else if (l.type == "selected") {
        // the selected game's own picture (a folder of them, one at random), else its cover; faded in when it changes
        const std::string key = sel.id + "|" + sel.name;
        if (key != l.shown_for) {
            l.shown_for = key;
            l.shown_at = time;
            l.frames.clear();
            l.delays_ms.clear();
            l.total_ms = 0;
            // (a folder of the style's own, or one of the card's)
            const std::string folder = l.images.empty() || l.images[0] == '/' ? l.images : style.folder + "/" + l.images;
            const std::string file = GamePicture(folder, sel);
            if (!file.empty()) {
                if (file.size() > 4 && (file.substr(file.size() - 4) == ".gif" || file.substr(file.size() - 4) == ".GIF")) {
                    Images::LoadAnimation(OnCard(file), l.frames, l.delays_ms, 1280);
                    for (int d : l.delays_ms) {
                        l.total_ms += d;
                    }
                } else {
                    Image img;
                    if (Images::LoadPicture(OnCard(file), img, 1920)) {
                        l.frames.push_back(std::move(img));
                    }
                }
            }
        }
        const Image* img = nullptr;
        if (!l.frames.empty()) {
            std::size_t frame = 0;
            if (l.frames.size() > 1 && l.total_ms > 0) {
                int at = static_cast<int>(std::fmod(time * 1000.0f, static_cast<float>(l.total_ms)));
                while (frame + 1 < l.frames.size() && at >= l.delays_ms[frame]) {
                    at -= l.delays_ms[frame++];
                }
            }
            img = &l.frames[frame];
        } else if (l.fallback == "cover" && sel.cover && !sel.cover->Empty()) {
            img = sel.cover;
        }
        if (img) {
            float x0, y0, x1, y1;
            Fit(l.fit, W, H, static_cast<float>(img->w), static_cast<float>(img->h), l.x, l.y, x0, y0, x1, y1);
            const float drift = l.speed > 0 ? std::sin(time * 0.15f * l.speed) * W * 0.015f : 0.0f;
            const float fade = std::min(1.0f, (time - l.shown_at) / 0.4f);
            Picture(c, *img, x0 + drift, y0, x1 + drift, y1, 0, 0, 1, 1, alpha * fade);
        }
    } else if (l.type == "shapes") {
        // soft shapes drifting and turning slowly: squares, diamonds, circles
        for (int k = 0; k < l.count; ++k) {
            const float size = l.size_min + (l.size_max - l.size_min) * Hash(l.seed, k);
            const float x = std::fmod(Hash(l.seed, k + 11) * (W + 2 * size) + time * l.speed * (0.4f + Hash(l.seed, k + 3)), W + 2 * size) - size;
            const float y = Hash(l.seed, k + 29) * H + std::sin(time * 0.4f + k) * 14.0f;
            const float turn = time * 0.2f * (Hash(l.seed, k + 7) - 0.5f) + k;
            const int kind = k % 3;
            const u32 col = Faded(l.color, alpha * (0.5f + 0.5f * Hash(l.seed, k + 17)));
            if (kind == 2) {
                SoftDisc(c, x, y, size / 2, col, col);
                continue;
            }
            const float r = size / 2 * (kind == 1 ? 1.2f : 1.0f);
            const float a0 = turn + (kind == 1 ? 0.785398f : 0.0f);
            float pts[12];
            float cx[4], cy[4];
            for (int v = 0; v < 4; ++v) {
                cx[v] = x + r * std::cos(a0 + v * 1.5707963f);
                cy[v] = y + r * std::sin(a0 + v * 1.5707963f);
            }
            if (GpuSink* gpu = GpuFor(c)) {
                const float quad[12] = {cx[0], cy[0], cx[1], cy[1], cx[2], cy[2], cx[0], cy[0], cx[2], cy[2], cx[3], cy[3]};
                std::copy(quad, quad + 12, pts);
                const u32 cols[6] = {col, col, col, col, col, col};
                gpu->Triangles(pts, cols, 6);
            } else {
                FillDisc(c, x, y, r * 0.85f, col);
            }
        }
    } else if (l.type == "checker") {
        // squares of two colours, moving (color and top: the two; size; scroll)
        const float size = std::max(4.0f, l.size_min);
        const float ox = std::fmod(l.scroll_x * time, size * 2), oy = std::fmod(l.scroll_y * time, size * 2);
        const u32 a = Faded(l.color, alpha), b = Faded(l.top, alpha);
        std::vector<float> xy;
        std::vector<u32> col;
        for (float y = -size * 2 + oy; y < H; y += size) {
            for (float x = -size * 2 + ox; x < W; x += size) {
                const int cell = static_cast<int>(std::floor((x - ox) / size)) + static_cast<int>(std::floor((y - oy) / size));
                const u32 cc = (cell & 1) ? a : b;
                if (GpuFor(c)) {
                    const float pts[12] = {x, y, x + size, y, x + size, y + size, x, y, x + size, y + size, x, y + size};
                    xy.insert(xy.end(), pts, pts + 12);
                    col.insert(col.end(), 6, cc);
                } else {
                    c.FillRect(static_cast<int>(x), static_cast<int>(y), static_cast<int>(size) + 1, static_cast<int>(size) + 1, cc);
                }
            }
        }
        if (GpuSink* gpu = GpuFor(c)) {
            gpu->Triangles(xy.data(), col.data(), static_cast<int>(col.size()));
        }
    } else if (l.type == "scanlines") {
        // a thin line every few pixels, over everything under it (an old screen's)
        const float gap = std::max(2.0f, l.size_min);
        const u32 cc = Faded(l.color, alpha);
        if (GpuSink* gpu = GpuFor(c)) {
            std::vector<float> xy;
            std::vector<u32> col;
            for (float y = 0; y < H; y += gap) {
                const float pts[12] = {0, y, W, y, W, y + 1, 0, y, W, y + 1, 0, y + 1};
                xy.insert(xy.end(), pts, pts + 12);
                col.insert(col.end(), 6, cc);
            }
            gpu->Triangles(xy.data(), col.data(), static_cast<int>(col.size()));
        } else {
            for (float y = 0; y < H; y += gap) {
                c.FillRect(0, static_cast<int>(y), c.Width(), 1, cc);
            }
        }
    } else if (l.type == "grid") {
        // lines across and down, a square's size apart, moving (color, size, line, scroll)
        const float size = std::max(6.0f, l.size_min), lw = std::max(1.0f, l.line);
        const float ox = std::fmod(l.scroll_x * time, size), oy = std::fmod(l.scroll_y * time, size);
        const u32 cc = Faded(l.color, alpha);
        std::vector<float> xy;
        std::vector<u32> col;
        const auto rect = [&](float x, float y, float w, float h) {
            if (GpuFor(c)) {
                const float pts[12] = {x, y, x + w, y, x + w, y + h, x, y, x + w, y + h, x, y + h};
                xy.insert(xy.end(), pts, pts + 12);
                col.insert(col.end(), 6, cc);
            } else {
                FillGradientV(c, static_cast<int>(x), static_cast<int>(y), std::max(1, static_cast<int>(w)), std::max(1, static_cast<int>(h)), cc, cc);
            }
        };
        for (float y = oy - size; y < H; y += size) {
            rect(0, y, W, lw);
        }
        for (float x = ox - size; x < W; x += size) {
            rect(x, 0, lw, H);
        }
        if (GpuSink* gpu = GpuFor(c)) {
            gpu->Triangles(xy.data(), col.data(), static_cast<int>(col.size()));
        }
    } else if (l.type == "bar") {
        // a band across the bottom (or top) whose edge is level in the middle and rises towards the sides: top, bottom (its
        // colours), from (its edge, down the screen, 0..1), amplitude (how far the sides rise, pixels; negative: they sink),
        // flat (the level share of the width), color and line (its edge's line), y < 0.5: it hangs from the top
        const bool from_top = l.y < 0.5f && l.from < 0.5f;
        const float base = l.from * H, rise = l.amplitude, half = W / 2, level = half * l.flat;
        const auto edge = [&](float x) {
            const float d = std::abs(x - half);
            if (d <= level) {
                return base;
            }
            const float t = std::min(1.0f, (d - level) / std::max(1.0f, half - level));
            const float s = t * t * (3.0f - 2.0f * t);
            return from_top ? base + rise * s : base - rise * s;
        };
        const u32 top = Faded(l.top, alpha), bottom = Faded(l.bottom, alpha), line = Faded(l.color, alpha);
        const float step = 8.0f, lw = l.line;
        if (GpuSink* gpu = GpuFor(c)) {
            std::vector<float> xy;
            std::vector<u32> col;
            for (float x = 0; x < W; x += step) {
                const float x1 = std::min(W, x + step), e0 = edge(x), e1 = edge(x1);
                const float far = from_top ? 0.0f : H;
                const float pts[12] = {x, e0, x1, e1, x1, far, x, e0, x1, far, x, far};
                const u32 cs[6] = {top, top, bottom, top, bottom, bottom};
                xy.insert(xy.end(), pts, pts + 12);
                col.insert(col.end(), cs, cs + 6);
                if (lw > 0.0f) {
                    const float h = from_top ? lw : -lw;
                    const float lp[12] = {x, e0, x1, e1, x1, e1 + h, x, e0, x1, e1 + h, x, e0 + h};
                    xy.insert(xy.end(), lp, lp + 12);
                    col.insert(col.end(), 6, line);
                }
            }
            gpu->Triangles(xy.data(), col.data(), static_cast<int>(col.size()));
        } else {
            for (float x = 0; x < W; x += 2.0f) {
                const float e = edge(x);
                if (from_top) {
                    FillGradientV(c, static_cast<int>(x), 0, 2, static_cast<int>(e), bottom, top);
                    if (lw > 0.0f) {
                        FillGradientV(c, static_cast<int>(x), static_cast<int>(e), 2, std::max(1, static_cast<int>(lw)), line, line);
                    }
                } else {
                    FillGradientV(c, static_cast<int>(x), static_cast<int>(e), 2, static_cast<int>(H - e) + 1, top, bottom);
                    if (lw > 0.0f) {
                        FillGradientV(c, static_cast<int>(x), static_cast<int>(e - lw), 2, std::max(1, static_cast<int>(lw)), line, line);
                    }
                }
            }
        }
    } else if (l.type == "glow") {
        SoftDisc(c, l.x * W, l.y * H, l.radius, Faded(l.color, alpha), Faded(l.color, 0.0f));
    }
}

} // namespace

// ---------------------------------------------------------------------------------------------- styles

std::vector<Style> LoadStyles() {
    std::vector<Style> out;
    for (const BuiltinStyle& b : kBuiltinStyles) {
        Style s;
        s.id = b.id;
        s.builtin = true;
        ParseStyle(b.json, s);
        s.layout_source = b.layout;
        out.push_back(std::move(s));
    }
    std::vector<std::string> folders = ListFolders(kStyles);
    std::sort(folders.begin(), folders.end());
    for (const std::string& id : folders) {
        const std::string folder = std::string{kStyles} + "/" + id;
        const std::string json = ReadText(folder + "/style.json");
        if (json.empty()) {
            continue;
        }
        Style s;
        s.id = id;
        s.folder = folder;
        if (ParseStyle(json, s)) {
            // its layout: its own file, or a built-in's ("builtin:<id>")
            if (s.layout_name.rfind("builtin:", 0) == 0) {
                if (const BuiltinStyle* b = Builtin(s.layout_name.substr(8))) {
                    s.layout_source = b->layout;
                } else {
                    s.problem = "its layout, " + s.layout_name + ", isn't one of the menu's";
                }
            } else {
                s.layout_source = ReadText(folder + "/" + s.layout_name);
                if (s.layout_source.empty()) {
                    s.problem = s.layout_name + " isn't in its folder";
                }
            }
        }
        // (the same id as a built-in: the card's is a copy that stands beside it, under its folder's name)
        for (const Style& other : out) {
            if (other.id == s.id) {
                s.id += " (card)";
            }
        }
        out.push_back(std::move(s));
    }
    return out;
}

bool CopyStyle(const Style& style, std::string& to, std::string& error) {
    const BuiltinStyle* b = style.builtin ? Builtin(style.id) : nullptr;
    if (!b) {
        error = "only the menu's own styles are copied: a style on the card is already a folder of files";
        return false;
    }
    MakeFolders(kStyles);
    for (int n = 1;; ++n) {
        to = std::string{kStyles} + "/" + style.id + (n == 1 ? "-copy" : "-copy" + std::to_string(n));
        if (!Exists(to)) {
            break;
        }
    }
    MakeFolders(to);
    // (its style.json as it is, less "native": the copy is drawn by its layout.js whatever draws the menu)
    std::string json = b->json;
    if (const std::size_t at = json.find("\"native\""); at != std::string::npos) {
        const std::size_t end = json.find('\n', at);
        json.erase(at, end == std::string::npos ? std::string::npos : end - at + 1);
    }
    if (!WriteText(to + "/style.json", json) || !WriteText(to + "/layout.js", b->layout)) {
        error = "the card couldn't be written to";
        return false;
    }
    return true;
}

void ApplyStyleColors(const Style& style) {
    for (const auto& [role, color] : style.colors) {
        if (u32* slot = ColorRole(role)) {
            *slot = color;
        }
    }
}

bool DrawStyleBackground(Canvas& c, Style& style, float time, float floor, const StyleSelected& selected) {
    if (style.background.empty()) {
        return false;
    }
    for (StyleLayer& l : style.background) {
        DrawLayer(c, style, l, time, floor, selected);
    }
    return true;
}

const Image* StylePicture(Style& style, const std::string& file, Image& img, bool& loaded) {
    if (file.empty()) {
        return nullptr;
    }
    if (!loaded) {
        loaded = true;
        Images::LoadPicture(OnCard(style.folder + "/" + file), img, 512);
    }
    return img.Empty() ? nullptr : &img;
}

const Image* StyleCursor(Style& style) {
    if (style.cursor_file.empty()) {
        return nullptr;
    }
    if (!style.cursor_loaded) {
        style.cursor_loaded = true;
        Images::LoadPicture(OnCard(style.folder + "/" + style.cursor_file), style.cursor, 256);
    }
    return style.cursor.Empty() ? nullptr : &style.cursor;
}

// ---------------------------------------------------------------------------------------------- layout.js

struct StyleScript::Impl {
    JSRuntime* rt{};
    JSContext* ctx{};
    JSValue layout{JS_UNDEFINED};
    std::chrono::steady_clock::time_point deadline;
};

namespace {
int Interrupt(JSContext*, void* opaque) {
    // (the deadline of the call under way)
    return std::chrono::steady_clock::now() > *static_cast<std::chrono::steady_clock::time_point*>(opaque) ? 1 : 0;
}

std::string ExceptionText(JSContext* ctx) {
    JSValue e = JS_GetException(ctx);
    const char* s = JS_ToCString(ctx, e);
    std::string out = s ? s : "an error";
    JS_FreeCString(ctx, s);
    JSValue stack = JS_GetPropertyStr(ctx, e, "stack");
    if (JS_IsString(stack)) {
        const char* st = JS_ToCString(ctx, stack);
        if (st && *st) {
            out += " (" + std::string{st} + ")";
        }
        JS_FreeCString(ctx, st);
    }
    JS_FreeValue(ctx, stack);
    JS_FreeValue(ctx, e);
    for (char& ch : out) {
        if (ch == '\n') {
            ch = ' ';
        }
    }
    return out;
}
} // namespace

StyleScript::StyleScript() : impl(std::make_unique<Impl>()) {}
StyleScript::~StyleScript() { Unload(); }

void StyleScript::Unload() {
    if (impl->ctx) {
        JS_FreeValue(impl->ctx, impl->layout);
        JS_FreeContext(impl->ctx);
    }
    if (impl->rt) {
        JS_FreeRuntime(impl->rt);
    }
    impl->layout = JS_UNDEFINED;
    impl->ctx = nullptr;
    impl->rt = nullptr;
    loaded.clear();
}

bool StyleScript::Load(const Style& style, std::string& error) {
    Unload();
    impl->rt = JS_NewRuntime();
    JS_SetMemoryLimit(impl->rt, 32u << 20);
    JS_SetMaxStackSize(impl->rt, 256u << 10);
    JS_SetInterruptHandler(impl->rt, Interrupt, &impl->deadline);
    impl->ctx = JS_NewContext(impl->rt);
    impl->deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
    const std::string name = style.builtin ? style.id + "/layout.js" : style.folder + "/" + style.layout_name;
    JSValue r = JS_Eval(impl->ctx, style.layout_source.c_str(), style.layout_source.size(), name.c_str(), JS_EVAL_TYPE_GLOBAL);
    if (JS_IsException(r)) {
        error = name + ": " + ExceptionText(impl->ctx);
        Unload();
        return false;
    }
    JS_FreeValue(impl->ctx, r);
    JSValue global = JS_GetGlobalObject(impl->ctx);
    impl->layout = JS_GetPropertyStr(impl->ctx, global, "layout");
    JS_FreeValue(impl->ctx, global);
    if (!JS_IsFunction(impl->ctx, impl->layout)) {
        error = name + " has no function layout(ctx)";
        Unload();
        return false;
    }
    loaded = style.id;
    return true;
}

bool StyleScript::Layout(const LayoutInput& in, std::vector<LayoutItem>& out, std::string& error) {
    out.clear();
    if (!impl->ctx) {
        error = "no layout is loaded";
        return false;
    }
    JSContext* ctx = impl->ctx;
    JSValue arg = JS_NewObject(ctx);
    const auto num = [&](const char* key, double v) { JS_SetPropertyStr(ctx, arg, key, JS_NewFloat64(ctx, v)); };
    num("count", in.count);
    num("position", in.position);
    num("selected", in.selected);
    num("time", in.time);
    num("flip", in.flip);
    num("x", in.x);
    num("y", in.y);
    num("width", in.w);
    num("height", in.h);
    num("centerX", in.x + in.w / 2.0);
    num("caseHeight", in.case_h);
    num("floor", in.floor);
    num("columns", in.columns);
    num("screenWidth", kPanelW);
    num("screenHeight", kPanelH);
    JS_SetPropertyStr(ctx, arg, "loop", JS_NewBool(ctx, in.loop));
    if (in.slots) {
        JSValue list = JS_NewArray(ctx);
        for (std::size_t k = 0; k < in.slots->size(); ++k) {
            JS_SetPropertyUint32(ctx, list, static_cast<uint32_t>(k), JS_NewInt32(ctx, (*in.slots)[k]));
        }
        JS_SetPropertyStr(ctx, arg, "slots", list);
        num("selectedSlot", in.selected_slot);
        num("carrying", in.carrying);
        num("page", in.page);
        num("pageColumns", in.page_columns);
        num("pageRows", in.page_rows);
    }
    JS_SetPropertyStr(ctx, arg, "gpu", JS_NewBool(ctx, in.gpu));
    // (a frame's budget: a script that takes longer is stopped)
    impl->deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(40);
    JSValue result = JS_Call(ctx, impl->layout, JS_UNDEFINED, 1, &arg);
    JS_FreeValue(ctx, arg);
    if (JS_IsException(result)) {
        error = "layout(): " + ExceptionText(ctx);
        return false;
    }
    if (!JS_IsArray(result)) {
        JS_FreeValue(ctx, result);
        error = "layout() didn't give an array";
        return false;
    }
    int64_t n = 0;
    JS_GetLength(ctx, result, &n);
    n = std::min<int64_t>(n, 400);
    out.reserve(static_cast<std::size_t>(n));
    for (int64_t k = 0; k < n; ++k) {
        JSValue e = JS_GetPropertyUint32(ctx, result, static_cast<uint32_t>(k));
        if (JS_IsObject(e)) {
            const Reader r{ctx, e};
            LayoutItem item;
            item.place = static_cast<int>(std::lround(r.Num("place", 0)));
            item.x = static_cast<float>(r.Num("x", 0));
            item.y = static_cast<float>(r.Num("y", 0));
            item.h = static_cast<float>(r.Num("h", in.case_h));
            item.yaw = static_cast<float>(r.Num("yaw", 0));
            item.pitch = static_cast<float>(r.Num("pitch", 0));
            item.roll = static_cast<float>(r.Num("roll", 0));
            item.shade = static_cast<float>(r.Num("shade", 0));
            item.aspect = static_cast<float>(r.Num("aspect", 0.615));
            item.depth = static_cast<float>(r.Num("depth", 0.105));
            item.plain = r.Bool("plain", false);
            item.crop = r.Bool("crop", false);
            item.reflect = r.Bool("reflect", true);
            item.z = static_cast<float>(r.Num("z", static_cast<double>(k)));
            item.icon = r.Str("art") == "icon";
            item.gloss = static_cast<float>(r.Num("gloss", 0));
            item.outline = r.Bool("outline", false);
            item.radius = static_cast<float>(r.Num("radius", 0.024));
            item.empty = r.Bool("empty", false);
            item.slot = static_cast<int>(r.Num("slot", -1));
            item.model = r.Str("model");
            if (JSValue plate = r.Get("plate"); JS_IsObject(plate)) {
                const Reader pr{ctx, plate};
                item.plate_pad = static_cast<float>(pr.Num("padX", pr.Num("pad", 6)));
                item.plate_pad_y = static_cast<float>(pr.Num("padY", pr.Num("pad", 6)));
                item.plate_radius = static_cast<float>(pr.Num("radius", 0));
                item.plate_top = pr.Color("top", 0x60FFFFFFu);
                item.plate_bottom = pr.Color("bottom", item.plate_top);
                JS_FreeValue(ctx, plate);
            } else {
                JS_FreeValue(ctx, plate);
            }
            if (JSValue lab = r.Get("label"); JS_IsObject(lab)) {
                const Reader lr{ctx, lab};
                item.label = true;
                item.label_dx = static_cast<float>(lr.Num("dx", 0));
                item.label_dy = static_cast<float>(lr.Num("dy", 0));
                item.label_size = std::clamp(static_cast<int>(lr.Num("size", 18)), 8, 64);
                item.label_align = lr.Str("align", "center");
                item.label_sub = lr.Bool("sub", false);
                item.label_alpha = static_cast<float>(lr.Num("alpha", 1));
                item.label_accent = lr.Bool("accent", false);
                item.label_title = lr.Bool("title", true);
                item.line_size = std::clamp(static_cast<int>(lr.Num("lineSize", 15)), 8, 48);
                item.label_width = static_cast<float>(lr.Num("width", 560));
                if (JSValue f = lr.Get("fields"); JS_IsArray(f)) {
                    int64_t n = 0;
                    JS_GetLength(ctx, f, &n);
                    for (int64_t k = 0; k < n && k < 12; ++k) {
                        JSValue e = JS_GetPropertyUint32(ctx, f, static_cast<uint32_t>(k));
                        if (const char* str = JS_IsString(e) ? JS_ToCString(ctx, e) : nullptr) {
                            item.fields.push_back(str);
                            JS_FreeCString(ctx, str);
                        }
                        JS_FreeValue(ctx, e);
                    }
                    JS_FreeValue(ctx, f);
                } else {
                    JS_FreeValue(ctx, f);
                }
                JS_FreeValue(ctx, lab);
            } else {
                JS_FreeValue(ctx, lab);
            }
            if (item.h > 0.0f && std::isfinite(item.x) && std::isfinite(item.y)) {
                out.push_back(item);
            }
        }
        JS_FreeValue(ctx, e);
    }
    JS_FreeValue(ctx, result);
    return true;
}

} // namespace Flow
