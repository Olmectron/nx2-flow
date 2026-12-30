// SPDX-License-Identifier: GPL-2.0-or-later
// Declarative modern UI theme packs (`theme.json`) + legacy `style.json` palette import.

#include "modern_theme.h"
#include "modern_ffi.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "library.h"

namespace Flow {
namespace {

constexpr const char* kLegacyStylesDir = "/nx2-flow/styles";

// Minimal recursive-descent JSON parser (no exceptions / no RTTI / zero external deps).
struct JVal {
    enum class Type { Null, Bool, Number, String, Array, Object };
    Type type{Type::Null};
    bool b{};
    double n{};
    std::string s;
    std::vector<JVal> arr;
    std::map<std::string, JVal> obj;

    const JVal* get(const char* key) const {
        if (type != Type::Object) return nullptr;
        auto it = obj.find(key);
        return it == obj.end() ? nullptr : &it->second;
    }
    const std::string* as_str() const { return type == Type::String ? &s : nullptr; }
    bool as_bool(bool def) const { return type == Type::Bool ? b : def; }
    double as_num(double def) const { return type == Type::Number ? n : def; }
};

struct JsonParser {
    const char* p{};
    const char* end{};
    std::string err;

    void ws() {
        while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) ++p;
    }

    bool fail(const char* msg) {
        if (err.empty()) err = msg;
        return false;
    }

    bool parse_hex4(unsigned& out) {
        if (end - p < 4) return fail("short unicode escape");
        out = 0;
        for (int i = 0; i < 4; ++i) {
            char c = *p++;
            unsigned d = 0;
            if (c >= '0' && c <= '9') d = static_cast<unsigned>(c - '0');
            else if (c >= 'a' && c <= 'f') d = static_cast<unsigned>(10 + c - 'a');
            else if (c >= 'A' && c <= 'F') d = static_cast<unsigned>(10 + c - 'A');
            else return fail("bad unicode escape");
            out = (out << 4) | d;
        }
        return true;
    }

    static void append_utf8(std::string& out, unsigned cp) {
        if (cp < 0x80) {
            out.push_back(static_cast<char>(cp));
        } else if (cp < 0x800) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp < 0x10000) {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    bool parse_string(std::string& out) {
        if (p >= end || *p != '"') return fail("expected string");
        ++p;
        out.clear();
        while (p < end) {
            char c = *p++;
            if (c == '"') return true;
            if (c == '\\') {
                if (p >= end) return fail("unterminated escape");
                char e = *p++;
                switch (e) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    unsigned cp = 0;
                    if (!parse_hex4(cp)) return false;
                    append_utf8(out, cp);
                    break;
                }
                default: return fail("invalid escape");
                }
            } else {
                out.push_back(c);
            }
        }
        return fail("unterminated string");
    }

    bool parse_value(JVal& out, int depth) {
        if (depth > 24) return fail("JSON nested too deeply");
        ws();
        if (p >= end) return fail("unexpected end of JSON");
        char c = *p;
        if (c == '"') {
            out.type = JVal::Type::String;
            return parse_string(out.s);
        }
        if (c == '{') {
            out.type = JVal::Type::Object;
            ++p;
            ws();
            if (p < end && *p == '}') { ++p; return true; }
            for (;;) {
                ws();
                std::string k;
                if (!parse_string(k)) return false;
                ws();
                if (p >= end || *p != ':') return fail("expected ':'");
                ++p;
                JVal v;
                if (!parse_value(v, depth + 1)) return false;
                out.obj[std::move(k)] = std::move(v);
                ws();
                if (p < end && *p == ',') { ++p; continue; }
                if (p < end && *p == '}') { ++p; return true; }
                return fail("expected ',' or '}'");
            }
        }
        if (c == '[') {
            out.type = JVal::Type::Array;
            ++p;
            ws();
            if (p < end && *p == ']') { ++p; return true; }
            for (;;) {
                JVal v;
                if (!parse_value(v, depth + 1)) return false;
                out.arr.push_back(std::move(v));
                ws();
                if (p < end && *p == ',') { ++p; continue; }
                if (p < end && *p == ']') { ++p; return true; }
                return fail("expected ',' or ']'");
            }
        }
        if (end - p >= 4 && std::memcmp(p, "true", 4) == 0) {
            out.type = JVal::Type::Bool; out.b = true; p += 4; return true;
        }
        if (end - p >= 5 && std::memcmp(p, "false", 5) == 0) {
            out.type = JVal::Type::Bool; out.b = false; p += 5; return true;
        }
        if (end - p >= 4 && std::memcmp(p, "null", 4) == 0) {
            out.type = JVal::Type::Null; p += 4; return true;
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            char* num_end = nullptr;
            out.n = std::strtod(p, &num_end);
            if (!num_end || num_end == p || num_end > end) return fail("invalid number");
            out.type = JVal::Type::Number;
            p = num_end;
            return true;
        }
        return fail("unexpected token in JSON");
    }
};

bool ParseJson(const std::string& text, JVal& out, std::string& err) {
    JsonParser jp{text.data(), text.data() + text.size(), {}};
    if (!jp.parse_value(out, 0)) {
        err = jp.err;
        return false;
    }
    jp.ws();
    if (jp.p != jp.end) {
        err = "trailing characters after JSON";
        return false;
    }
    return true;
}

std::string ReadSmallText(const std::string& card_path) {
    std::string out;
    if (std::FILE* f = std::fopen(OnCard(card_path).c_str(), "rb")) {
        char buf[4096];
        for (std::size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) {
            out.append(buf, n);
            if (out.size() > (1u << 19)) break;
        }
        std::fclose(f);
    }
    return out;
}

bool WriteTextFile(const std::string& card_path, const std::string& text) {
    std::FILE* f = std::fopen(OnCard(card_path).c_str(), "wb");
    if (!f) return false;
    const bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
    return std::fclose(f) == 0 && ok;
}

std::string JsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 4);
    for (unsigned char c : s) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default: out.push_back(static_cast<char>(c)); break;
        }
    }
    return out;
}

std::string HexColorStr(std::uint32_t argb) {
    char buf[16]{};
    const unsigned a = (argb >> 24) & 0xFFu;
    const unsigned r = (argb >> 16) & 0xFFu;
    const unsigned g = (argb >> 8) & 0xFFu;
    const unsigned b = argb & 0xFFu;
    if (a == 0xFFu) {
        std::snprintf(buf, sizeof buf, "#%02X%02X%02X", r, g, b);
    } else {
        std::snprintf(buf, sizeof buf, "#%02X%02X%02X%02X", r, g, b, a);
    }
    return buf;
}

void WritePaletteJson(std::string& out, const char* key, const ModernThemePalette& p, bool& need_comma) {
    const struct { const char* name; std::uint32_t val; } fields[] = {
        {"bg", p.bg}, {"bgBottom", p.bg_bottom}, {"card", p.card}, {"cardSoft", p.card_soft},
        {"raised", p.raised}, {"pill", p.pill}, {"border", p.border}, {"text", p.text},
        {"textDim", p.text_dim}, {"textFaint", p.text_faint}, {"accent", p.accent},
        {"accentOn", p.accent_on}, {"sw2", p.sw2}, {"sw1", p.sw1},
    };
    bool any = false;
    for (const auto& f : fields) if (f.val != 0) any = true;
    if (!any) return;

    if (need_comma) out += ",\n";
    need_comma = true;
    out += std::string("  \"") + key + "\": {\n";
    bool fc = false;
    for (const auto& f : fields) {
        if (f.val == 0) continue;
        if (fc) out += ",\n";
        fc = true;
        out += std::string("    \"") + f.name + "\": \"" + HexColorStr(f.val) + "\"";
    }
    out += "\n  }";
}

int ParseLayoutName(const std::string& s) {
    if (s == "grid") return 0;
    if (s == "compact") return 1;
    if (s == "docket") return 2;
    if (s == "carousel" || s == "coverflow") return 3;
    if (s == "list") return 4;
    return -1;
}

const char* LayoutKey(int idx) {
    static const char* const kKeys[] = {"grid", "compact", "docket", "carousel", "list"};
    return (idx >= 0 && idx < 5) ? kKeys[idx] : "";
}

bool IsSafeRelPath(const std::string& rel) {
    if (rel.empty() || rel[0] == '/' || rel.find("..") != std::string::npos) return false;
    return true;
}

void ReadPaletteObj(const JVal& obj, ModernThemePalette& dst) {
    if (obj.type != JVal::Type::Object) return;
    const auto read_col = [&](const char* k, std::uint32_t& field) {
        if (const JVal* v = obj.get(k)) {
            if (const std::string* s = v->as_str()) {
                bool ok = false;
                const std::uint32_t c = ParseThemeHexColor(*s, &ok);
                if (ok) field = c;
            }
        }
    };
    read_col("bg", dst.bg);
    read_col("bgBottom", dst.bg_bottom);
    read_col("card", dst.card);
    read_col("cardSoft", dst.card_soft);
    read_col("raised", dst.raised);
    read_col("pill", dst.pill);
    read_col("border", dst.border);
    read_col("text", dst.text);
    read_col("textDim", dst.text_dim);
    read_col("textFaint", dst.text_faint);
    read_col("accent", dst.accent);
    read_col("accentOn", dst.accent_on);
    read_col("sw2", dst.sw2);
    read_col("sw1", dst.sw1);
}

std::string Slugify(const std::string& s) {
    std::string out;
    for (unsigned char c : s) {
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) out.push_back(static_cast<char>(c));
        else if (c >= 'A' && c <= 'Z') out.push_back(static_cast<char>(c - 'A' + 'a'));
        else if (c == ' ' || c == '-' || c == '_') {
            if (!out.empty() && out.back() != '-') out.push_back('-');
        }
    }
    while (!out.empty() && out.back() == '-') out.pop_back();
    return out.empty() ? std::string{"theme"} : out;
}

std::vector<ModernTheme> BuiltinThemes() {
    std::vector<ModernTheme> out;

    {
        ModernTheme t;
        t.id = "default";
        t.name = "Default (Cocoon)";
        t.author = "nx2-flow";
        t.description = "Clean Cocoon dark/light surfaces with dynamic per-game accents and blurred hero art.";
        t.source = ModernTheme::Source::Builtin;
        t.mode = "auto";
        t.dynamic_accent = true;
        out.push_back(std::move(t));
    }

    {
        ModernTheme t;
        t.id = "midnight";
        t.name = "Midnight Glass";
        t.author = "nx2-flow";
        t.description = "Deep OLED navy with translucent frosted glass cards and dynamic icon accents.";
        t.source = ModernTheme::Source::Builtin;
        t.mode = "dark";
        t.dynamic_accent = true;
        t.card_alpha = 0.74f;
        t.card_radius = 24.0f;
        t.dark.bg = 0xFF080B12u;
        t.dark.bg_bottom = 0xFF04060Au;
        t.dark.card = 0xBC101622u;
        t.dark.card_soft = 0xB0101622u;
        t.dark.raised = 0xFF1A2233u;
        t.dark.pill = 0xDE161E2Du;
        t.dark.border = 0x2E9CC4FFu;
        t.dark.text = 0xF5F2F6FFu;
        t.dark.text_dim = 0xFF98A6BDu;
        t.dark.text_faint = 0xFF63718Au;
        t.dark.accent = 0xFF56C2FFu;
        out.push_back(std::move(t));
    }

    {
        ModernTheme t;
        t.id = "sakura";
        t.name = "Sakura";
        t.author = "nx2-flow";
        t.description = "Soft plum and cherry blossom palette with rounded cards and locked pink accent.";
        t.source = ModernTheme::Source::Builtin;
        t.mode = "auto";
        t.dynamic_accent = false;
        t.card_radius = 26.0f;
        t.dark.bg = 0xFF171017u;
        t.dark.bg_bottom = 0xFF0E0910u;
        t.dark.card = 0xE6221723u;
        t.dark.card_soft = 0xDA221723u;
        t.dark.raised = 0xFF2F2030u;
        t.dark.pill = 0xEC2B1D2Cu;
        t.dark.border = 0x28FFB5D4u;
        t.dark.text = 0xFFF9F1F5u;
        t.dark.text_dim = 0xFFC2A8B8u;
        t.dark.text_faint = 0xFF8C7182u;
        t.dark.accent = 0xFFFF7EB6u;
        t.dark.accent_on = 0xFF210B16u;
        t.light.bg = 0xFFFBF2F6u;
        t.light.bg_bottom = 0xFFF4E4ECu;
        t.light.card = 0xEAFFFFFFu;
        t.light.card_soft = 0xDEFFFFFFu;
        t.light.raised = 0xFFF7EAF0u;
        t.light.pill = 0xF0F2DFE8u;
        t.light.border = 0x24D63B82u;
        t.light.text = 0xFF2C1722u;
        t.light.text_dim = 0xFF6B485Au;
        t.light.text_faint = 0xFF997488u;
        t.light.accent = 0xFFD63B82u;
        t.light.accent_on = 0xFFFFFFFFu;
        out.push_back(std::move(t));
    }

    {
        ModernTheme t;
        t.id = "switch";
        t.name = "Switch Classic";
        t.author = "nx2-flow";
        t.description = "Nintendo charcoal/white surfaces, crisp 12px corners, and iconic Switch Red accent.";
        t.source = ModernTheme::Source::Builtin;
        t.mode = "auto";
        t.dynamic_accent = false;
        t.card_radius = 12.0f;
        t.tile_radius = 12.0f;
        t.dark.bg = 0xFF1F2024u;
        t.dark.bg_bottom = 0xFF16171Au;
        t.dark.card = 0xEA2B2D32u;
        t.dark.card_soft = 0xDF2B2D32u;
        t.dark.raised = 0xFF363940u;
        t.dark.pill = 0xF032353Cu;
        t.dark.border = 0x20FFFFFFu;
        t.dark.accent = 0xFFFF3B4Eu;
        t.dark.accent_on = 0xFFFFFFFFu;
        t.light.bg = 0xFFEFEFEFu;
        t.light.bg_bottom = 0xFFE4E6EAu;
        t.light.card = 0xF2FFFFFFu;
        t.light.card_soft = 0xE8FFFFFFu;
        t.light.raised = 0xFFF3F4F6u;
        t.light.pill = 0xF0E6E8ECu;
        t.light.border = 0x1E000000u;
        t.light.accent = 0xFFE60012u;
        t.light.accent_on = 0xFFFFFFFFu;
        out.push_back(std::move(t));
    }

    {
        ModernTheme t;
        t.id = "phosphor";
        t.name = "Phosphor";
        t.author = "nx2-flow";
        t.description = "Emerald-black CRT palette with sharp 10px corners and bright phosphor mint accent.";
        t.source = ModernTheme::Source::Builtin;
        t.mode = "dark";
        t.dynamic_accent = false;
        t.card_radius = 10.0f;
        t.tile_radius = 10.0f;
        t.dark.bg = 0xFF07120Du;
        t.dark.bg_bottom = 0xFF030A07u;
        t.dark.card = 0xE60B1D15u;
        t.dark.card_soft = 0xDA0B1D15u;
        t.dark.raised = 0xFF122C20u;
        t.dark.pill = 0xEE0F241Bu;
        t.dark.border = 0x2E39FF9Cu;
        t.dark.text = 0xFFE8FFF2u;
        t.dark.text_dim = 0xFF8CC4A8u;
        t.dark.text_faint = 0xFF568A70u;
        t.dark.accent = 0xFF39FF9Cu;
        t.dark.accent_on = 0xFF04140Cu;
        out.push_back(std::move(t));
    }

    {
        ModernTheme t;
        t.id = "matte";
        t.name = "Minimal Matte";
        t.author = "nx2-flow";
        t.description = "Flat high-contrast slate/paper theme with solid cards and no background blur.";
        t.source = ModernTheme::Source::Builtin;
        t.mode = "auto";
        t.dynamic_accent = false;
        t.card_alpha = 1.0f;
        t.backdrop_opacity = 0.0f;
        t.dark.bg = 0xFF141518u;
        t.dark.bg_bottom = 0xFF141518u;
        t.dark.card = 0xFF1C1E22u;
        t.dark.card_soft = 0xFF1C1E22u;
        t.dark.raised = 0xFF262930u;
        t.dark.pill = 0xFF24272Eu;
        t.dark.border = 0x1EFFFFFFu;
        t.dark.accent = 0xFF58A6FFu;
        t.dark.accent_on = 0xFF0A1420u;
        t.light.bg = 0xFFF5F5F2u;
        t.light.bg_bottom = 0xFFF5F5F2u;
        t.light.card = 0xFFFFFFFFu;
        t.light.card_soft = 0xFFFFFFFFu;
        t.light.raised = 0xFFECECE7u;
        t.light.pill = 0xFFE7E7E1u;
        t.light.border = 0x1A161A22u;
        t.light.accent = 0xFF2563EBu;
        t.light.accent_on = 0xFFFFFFFFu;
        out.push_back(std::move(t));
    }

    return out;
}

bool ImportLegacyStyle(const std::string& folder_name, ModernTheme& out) {
    const std::string folder = std::string{kLegacyStylesDir} + "/" + folder_name;
    const std::string json_text = ReadSmallText(folder + "/style.json");
    if (json_text.empty()) return false;
    JVal root;
    std::string err;
    if (!ParseJson(json_text, root, err) || root.type != JVal::Type::Object) return false;

    out = ModernTheme{};
    out.id = "style:" + folder_name;
    out.name = (root.get("name") && root.get("name")->as_str()) ? *root.get("name")->as_str() : folder_name;
    if (const JVal* a = root.get("author"); a && a->as_str()) out.author = *a->as_str();
    if (const JVal* d = root.get("description"); d && d->as_str()) out.description = *d->as_str();
    if (out.description.empty()) out.description = "Imported palette from legacy style.";
    out.folder = folder;
    out.source = ModernTheme::Source::LegacyStyle;
    out.dynamic_accent = false;

    std::string mode = "dark";
    if (const JVal* th = root.get("theme"); th && th->as_str()) {
        if (*th->as_str() == "light") mode = "light";
        else if (*th->as_str() == "dark") mode = "dark";
        else mode = "auto";
    }
    out.mode = mode;

    ModernThemePalette& pal = (mode == "light") ? out.light : out.dark;
    if (const JVal* p = root.get("palette"); p && p->type == JVal::Type::Object) {
        const auto pick = [&](const char* k, std::uint32_t& dst) {
            if (const JVal* v = p->get(k); v && v->as_str()) {
                bool ok = false;
                const std::uint32_t c = ParseThemeHexColor(*v->as_str(), &ok);
                if (ok) dst = c;
            }
        };
        pick("background", pal.bg);
        pick("background2", pal.bg_bottom);
        pick("panel", pal.card);
        pick("panel", pal.card_soft);
        pick("panelHi", pal.raised);
        pick("badge", pal.pill);
        pick("line", pal.border);
        pick("text", pal.text);
        pick("textDim", pal.text_dim);
        pick("accent", pal.accent);
        pick("onAccent", pal.accent_on);
    }

    if (const JVal* bg = root.get("background"); bg && bg->type == JVal::Type::Array) {
        for (const JVal& layer : bg->arr) {
            const JVal* type = layer.get("type");
            const JVal* file = layer.get("file");
            if (type && type->as_str() && *type->as_str() == "image" && file && file->as_str()) {
                const std::string& rel = *file->as_str();
                if (IsSafeRelPath(rel) && Exists(folder + "/" + rel)) {
                    out.wallpaper_path = folder + "/" + rel;
                    out.wallpaper_over_hero = true;
                    break;
                }
            }
        }
    }
    return true;
}

void CopyPaletteToSkin(const ModernThemePalette& p, Nx2ThemeSkin& sk) {
    sk.bg = p.bg;
    sk.bg_bottom = p.bg_bottom;
    sk.card = p.card;
    sk.card_soft = p.card_soft;
    sk.raised = p.raised;
    sk.pill = p.pill;
    sk.border = p.border;
    sk.text = p.text;
    sk.text_dim = p.text_dim;
    sk.text_faint = p.text_faint;
    sk.accent = p.accent;
    sk.accent_on = p.accent_on;
    sk.sw2 = p.sw2;
    sk.sw1 = p.sw1;
}

} // namespace

std::uint32_t ParseThemeHexColor(const std::string& raw, bool* ok) {
    if (ok) *ok = false;
    if (raw.empty()) return 0;
    std::string s = raw;
    if (s[0] == '#') s.erase(0, 1);
    if (s.size() != 3 && s.size() != 6 && s.size() != 8) return 0;
    for (char c : s) {
        if (!std::isxdigit(static_cast<unsigned char>(c))) return 0;
    }
    if (s.size() == 3) {
        std::string exp;
        for (char c : s) { exp.push_back(c); exp.push_back(c); }
        s = exp;
    }
    const unsigned long v = std::strtoul(s.c_str(), nullptr, 16);
    if (ok) *ok = true;
    if (s.size() == 6) {
        return 0xFF000000u | static_cast<std::uint32_t>(v);
    }
    // CSS #RRGGBBAA -> internal 0xAARRGGBB
    const std::uint32_t r = (static_cast<std::uint32_t>(v) >> 24) & 0xFFu;
    const std::uint32_t g = (static_cast<std::uint32_t>(v) >> 16) & 0xFFu;
    const std::uint32_t b = (static_cast<std::uint32_t>(v) >> 8) & 0xFFu;
    const std::uint32_t a = static_cast<std::uint32_t>(v) & 0xFFu;
    return (a << 24) | (r << 16) | (g << 8) | b;
}

bool ParseModernThemeJson(const std::string& json_text,
                          const std::string& folder,
                          ModernTheme& out,
                          std::string& err) {
    JVal root;
    if (!ParseJson(json_text, root, err)) return false;
    if (root.type != JVal::Type::Object) {
        err = "theme.json root must be an object";
        return false;
    }

    out = ModernTheme{};
    out.folder = folder;
    out.source = ModernTheme::Source::Custom;
    const std::size_t slash = folder.rfind('/');
    const std::string base = slash == std::string::npos ? folder : folder.substr(slash + 1);
    out.id = base;
    out.name = base;

    if (const JVal* v = root.get("name"); v && v->as_str() && !v->as_str()->empty()) out.name = *v->as_str();
    if (const JVal* v = root.get("author"); v && v->as_str()) out.author = *v->as_str();
    if (const JVal* v = root.get("description"); v && v->as_str()) out.description = *v->as_str();
    if (const JVal* v = root.get("mode"); v && v->as_str()) {
        const std::string& m = *v->as_str();
        if (m == "dark" || m == "light" || m == "auto") out.mode = m;
    }
    if (const JVal* v = root.get("dynamicAccent")) out.dynamic_accent = v->as_bool(true);
    if (const JVal* v = root.get("defaultLayout"); v && v->as_str()) out.default_layout = ParseLayoutName(*v->as_str());
    if (const JVal* v = root.get("wallpaper"); v && v->as_str()) {
        const std::string& rel = *v->as_str();
        if (IsSafeRelPath(rel)) {
            const std::string cand = folder.empty() ? rel : (folder + "/" + rel);
            if (folder.empty() || Exists(cand)) out.wallpaper_path = cand;
        }
    }
    if (const JVal* v = root.get("wallpaperOverHero")) out.wallpaper_over_hero = v->as_bool(false);
    if (const JVal* v = root.get("cardRadius")) out.card_radius = static_cast<float>(v->as_num(0.0));
    if (const JVal* v = root.get("tileRadius")) out.tile_radius = static_cast<float>(v->as_num(0.0));
    if (const JVal* v = root.get("cardAlpha")) out.card_alpha = static_cast<float>(v->as_num(0.0));
    if (const JVal* v = root.get("backdropBlur")) out.backdrop_blur = static_cast<float>(v->as_num(-1.0));
    if (const JVal* v = root.get("backdropDim")) out.backdrop_dim = static_cast<float>(v->as_num(-1.0));
    if (const JVal* v = root.get("backdropOpacity")) out.backdrop_opacity = static_cast<float>(v->as_num(-1.0));

    // Optional flat "palette" populates whichever mode(s) aren't explicitly given.
    if (const JVal* p = root.get("palette"); p && p->type == JVal::Type::Object) {
        if (out.mode != "light") ReadPaletteObj(*p, out.dark);
        if (out.mode != "dark") ReadPaletteObj(*p, out.light);
    }
    if (const JVal* d = root.get("dark"); d && d->type == JVal::Type::Object) ReadPaletteObj(*d, out.dark);
    if (const JVal* l = root.get("light"); l && l->type == JVal::Type::Object) ReadPaletteObj(*l, out.light);
    return true;
}

void EnsureModernThemesFolder() {
    MakeFolders(kModernThemesDir);
    const std::string readme = std::string{kModernThemesDir} + "/readme.txt";
    if (Exists(readme)) return;
    const std::string body =
        "Modern UI theme packs for nx2-flow (1080p Rust GLES2 renderer).\n\n"
        "Place each theme in its own subfolder: /nx2-flow/themes/<id>/theme.json\n"
        "Optional wallpaper image in the same folder: \"wallpaper\": \"bg.jpg\" (or .png).\n"
        "Legacy /nx2-flow/styles/<id>/style.json palettes are also imported automatically.\n\n"
        "Example theme.json:\n"
        "{\n"
        "  \"name\": \"My Theme\",\n"
        "  \"author\": \"You\",\n"
        "  \"description\": \"Custom dark theme with glass cards.\",\n"
        "  \"mode\": \"dark\",\n"
        "  \"dynamicAccent\": true,\n"
        "  \"cardRadius\": 20,\n"
        "  \"tileRadius\": 18,\n"
        "  \"cardAlpha\": 0.80,\n"
        "  \"backdropBlur\": 0.85,\n"
        "  \"backdropDim\": 0.30,\n"
        "  \"backdropOpacity\": 0.65,\n"
        "  \"wallpaper\": \"bg.jpg\",\n"
        "  \"wallpaperOverHero\": false,\n"
        "  \"dark\": {\n"
        "    \"bg\": \"#0B0E14\",\n"
        "    \"bgBottom\": \"#06080C\",\n"
        "    \"card\": \"#141923\",\n"
        "    \"accent\": \"#2CE5A7\"\n"
        "  }\n"
        "}\n";
    WriteTextFile(readme, body);
}

std::vector<ModernTheme> LoadModernThemes() {
    std::vector<ModernTheme> out = BuiltinThemes();

    if (IsFolder(kModernThemesDir)) {
        for (const std::string& sub : ListFolders(kModernThemesDir)) {
            if (sub.empty() || sub[0] == '.') continue;
            const std::string folder = std::string{kModernThemesDir} + "/" + sub;
            const std::string json_path = folder + "/theme.json";
            if (!Exists(json_path)) continue;
            const std::string text = ReadSmallText(json_path);
            ModernTheme t;
            std::string err;
            if (!ParseModernThemeJson(text, folder, t, err)) {
                t = ModernTheme{};
                t.id = sub;
                t.name = sub;
                t.folder = folder;
                t.source = ModernTheme::Source::Custom;
                t.problem = err.empty() ? "Could not parse theme.json" : err;
            }
            out.push_back(std::move(t));
        }
    }

    if (IsFolder(kLegacyStylesDir)) {
        for (const std::string& sub : ListFolders(kLegacyStylesDir)) {
            if (sub.empty() || sub[0] == '.') continue;
            ModernTheme t;
            if (ImportLegacyStyle(sub, t)) {
                out.push_back(std::move(t));
            }
        }
    }

    return out;
}

bool ExportModernTheme(const ModernTheme& theme, std::string& out_dir, std::string& out_err) {
    MakeFolders(kModernThemesDir);
    const std::string base = Slugify(theme.id == "default" ? "cocoon" : theme.name) + "-custom";
    std::string dir = std::string{kModernThemesDir} + "/" + base;
    for (int n = 2; Exists(dir) && n < 100; ++n) {
        dir = std::string{kModernThemesDir} + "/" + base + "-" + std::to_string(n);
    }
    MakeFolders(dir);

    std::string j = "{\n";
    j += "  \"name\": \"" + JsonEscape(theme.name + " (Custom)") + "\",\n";
    j += "  \"author\": \"" + JsonEscape(theme.author.empty() ? "User" : theme.author) + "\",\n";
    j += "  \"description\": \"" + JsonEscape(theme.description) + "\",\n";
    j += "  \"mode\": \"" + JsonEscape(theme.mode) + "\",\n";
    j += std::string("  \"dynamicAccent\": ") + (theme.dynamic_accent ? "true" : "false");
    if (theme.default_layout >= 0 && theme.default_layout < 5) {
        j += std::string(",\n  \"defaultLayout\": \"") + LayoutKey(theme.default_layout) + "\"";
    }
    char num[64]{};
    if (theme.card_radius > 0.0f) {
        std::snprintf(num, sizeof num, ",\n  \"cardRadius\": %.1f", theme.card_radius);
        j += num;
    }
    if (theme.tile_radius > 0.0f) {
        std::snprintf(num, sizeof num, ",\n  \"tileRadius\": %.1f", theme.tile_radius);
        j += num;
    }
    if (theme.card_alpha > 0.0f) {
        std::snprintf(num, sizeof num, ",\n  \"cardAlpha\": %.2f", theme.card_alpha);
        j += num;
    }
    if (theme.backdrop_blur >= 0.0f) {
        std::snprintf(num, sizeof num, ",\n  \"backdropBlur\": %.2f", theme.backdrop_blur);
        j += num;
    }
    if (theme.backdrop_dim >= 0.0f) {
        std::snprintf(num, sizeof num, ",\n  \"backdropDim\": %.2f", theme.backdrop_dim);
        j += num;
    }
    if (theme.backdrop_opacity >= 0.0f) {
        std::snprintf(num, sizeof num, ",\n  \"backdropOpacity\": %.2f", theme.backdrop_opacity);
        j += num;
    }
    if (theme.wallpaper_over_hero) {
        j += ",\n  \"wallpaperOverHero\": true";
    }

    bool need_comma = true;
    WritePaletteJson(j, "dark", theme.dark, need_comma);
    WritePaletteJson(j, "light", theme.light, need_comma);
    j += "\n}\n";

    if (!WriteTextFile(dir + "/theme.json", j)) {
        out_err = "Could not write " + dir + "/theme.json";
        return false;
    }
    out_dir = dir;
    return true;
}

void FillModernThemeSkin(const ModernTheme& theme,
                         bool user_light,
                         std::uint64_t wallpaper_tex_key,
                         bool& out_light,
                         Nx2ThemeSkin& out_skin) {
    out_light = (theme.mode == "light") ? true : (theme.mode == "dark") ? false : user_light;
    out_skin = Nx2ThemeSkin{};
    if (theme.id == "default" && theme.source == ModernTheme::Source::Builtin && wallpaper_tex_key == 0) {
        out_skin.active = 0;
        out_skin.dynamic_accent = 1;
        out_skin.backdrop_blur = -1.0f;
        out_skin.backdrop_dim = -1.0f;
        out_skin.backdrop_opacity = -1.0f;
        return;
    }
    out_skin.active = 1;
    out_skin.dynamic_accent = theme.dynamic_accent ? 1 : 0;
    const ModernThemePalette& pal = out_light ? theme.light : theme.dark;
    CopyPaletteToSkin(pal, out_skin);
    out_skin.card_radius = theme.card_radius;
    out_skin.tile_radius = theme.tile_radius;
    out_skin.card_alpha = theme.card_alpha;
    out_skin.backdrop_blur = theme.backdrop_blur;
    out_skin.backdrop_dim = theme.backdrop_dim;
    out_skin.backdrop_opacity = theme.backdrop_opacity;
    out_skin.wallpaper_tex_key = wallpaper_tex_key;
    out_skin.wallpaper_over_hero = theme.wallpaper_over_hero ? 1 : 0;
}

} // namespace Flow
