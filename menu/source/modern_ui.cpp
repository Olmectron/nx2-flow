// SPDX-License-Identifier: GPL-2.0-or-later
// C++ adapter bridging Flow::App state to the modern Rust GLES2 renderer (menu/rust).

#include "app.h"
#include "modern_ffi.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "covers.h"
#include "extract.h"
#include "images.h"
#include "parts.h"
#include "transfer.h"

namespace Flow {
namespace {

constexpr int kMaxHitsOut = 192;

std::uint64_t FnvKey(std::string_view s) {
    std::uint64_t h = 14695981039346656037ull;
    for (unsigned char ch : s) {
        h ^= ch;
        h *= 1099511628211ull;
    }
    return h ? h : 1ull;
}

std::string HumanBytes(std::uint64_t bytes) {
    char buf[40];
    if (bytes >= (1ull << 30)) {
        std::snprintf(buf, sizeof buf, "%.2f GB", static_cast<double>(bytes) / static_cast<double>(1ull << 30));
    } else if (bytes >= (1ull << 20)) {
        std::snprintf(buf, sizeof buf, "%.1f MB", static_cast<double>(bytes) / static_cast<double>(1ull << 20));
    } else if (bytes >= (1ull << 10)) {
        std::snprintf(buf, sizeof buf, "%.0f KB", static_cast<double>(bytes) / static_cast<double>(1ull << 10));
    } else {
        std::snprintf(buf, sizeof buf, "%llu B", static_cast<unsigned long long>(bytes));
    }
    return buf;
}

const char* BadgeFor(const Game& g) {
    if (g.form == Game::Form::Group) return "FOLDER";
    if (g.form == Game::Form::Homebrew) return "NRO";
    if (g.form == Game::Form::Plugin) return "PLUGIN";
    if (g.form == Game::Form::Installed) return "INSTALLED";
    if (g.form == Game::Form::Movie) return "MOVIE";
    if (g.kind == 2) return "NS2";
    if (g.kind == 3) return "NS2 ENH";
    if (g.kind == 4) return "NS1 32B";
    if (g.kind == 1) return "NS1";
    if (g.form == Game::Form::Nup) return "NUP";
    if (g.form == Game::Form::Nsp) return g.card_dump ? "XCI" : "NSP";
    return "FOLDER";
}

int PlatformToneFor(const Game& g) {
    if (g.form == Game::Form::Group) return 5;
    if (g.form == Game::Form::Homebrew) return 3;
    if (g.form == Game::Form::Plugin) return 4;
    if (g.kind == 2 || g.kind == 3) return 1;
    if (g.kind == 1 || g.kind == 4) return 2;
    return 0;
}

const char* LaunchModeFor(bool layered, const Game& g) {
    if (g.form == Game::Form::Group) return "";
    if (g.form == Game::Form::Homebrew) return "Homebrew";
    if (g.form == Game::Form::Plugin) return "Plugin";
    if (g.form == Game::Form::Installed) return "Console";
    if (g.form == Game::Form::Movie) return "Video";
    return layered ? "LayeredFS" : "Game Loader";
}

std::string UpperHex(const std::string& s) {
    std::string out = s;
    for (char& ch : out) {
        if (ch >= 'a' && ch <= 'f') {
            ch = static_cast<char>(ch - 'a' + 'A');
        }
    }
    return out;
}

std::string FormatFor(const Game& g) {
    switch (g.form) {
    case Game::Form::Nup:
        return g.parts.size() > 1 ? ("NUP (" + std::to_string(g.parts.size()) + " parts)") : "NUP Container";
    case Game::Form::Nsp: {
        std::string s = g.card_dump ? "XCI Game Card" : "NSP Archive";
        if (g.parts.size() > 1) {
            s += " (" + std::to_string(g.parts.size()) + " parts)";
        }
        return s;
    }
    case Game::Form::Folder:
        return g.Nx2Layered() ? "nx2-layered Folder" : (g.loader_folder ? "Game Folder (Loader + LFS)" : "LayeredFS Folder");
    case Game::Form::Homebrew:
        return "Homebrew NRO";
    case Game::Form::Installed:
        return "Console Title";
    case Game::Form::Plugin:
        return g.plugin.empty() ? "Plugin" : ("Plugin (" + g.plugin + ")");
    case Game::Form::Movie:
        return "Video";
    case Game::Form::Group:
        return std::to_string(g.members.size()) + (g.members.size() == 1 ? " item" : " items");
    }
    return "";
}

std::string LocationFor(const Game& g) {
    if (g.form == Game::Form::Installed) return "Console";
    if (!g.net_host.empty()) return "PC (" + g.net_host + ")";
    if (g.OnUsb() || g.path.rfind("usb:", 0) == 0) return "USB Drive";
    return "SD Card";
}

std::string ContentFor(const Game& g) {
    std::string s = g.note;
    if (!g.dups.empty()) {
        s += (s.empty() ? "+" : ", +") + std::to_string(g.dups.size()) + (g.dups.size() == 1 ? " archive" : " archives");
    }
    if (s.empty() && g.IsGame()) {
        return "Base";
    }
    return s;
}

std::string SaveInfoFor(const Game& g) {
    if (g.form == Game::Form::Group || g.form == Game::Form::Homebrew || g.form == Game::Form::Movie) {
        return "";
    }
    std::string s = (!g.slot.empty() && g.slot != "default") ? ("Slot: " + g.slot) : "Default";
    if (g.save_size > 0) {
        s += "  ·  " + HumanBytes(g.save_size);
    }
    return s;
}

std::string ModifiedFor(std::int64_t mtime) {
    if (mtime <= 0) {
        return "";
    }
    const std::time_t t = static_cast<std::time_t>(mtime);
    const std::tm* tm = std::localtime(&t);
    if (!tm) {
        return "";
    }
    char buf[32]{};
    if (!std::strftime(buf, sizeof buf, "%b %d, %Y", tm)) {
        return "";
    }
    return buf;
}

/// Uploads a raw RGBA8 image or cropped front panel of a full-wrap cover.
std::uint64_t EnsureImageTexture(const std::string& tag,
                                 const std::vector<SwitchFrontend::Ui::u32>& px,
                                 int w,
                                 int h,
                                 bool crop_front,
                                 bool stale,
                                 int& upload_budget) {
    if (px.empty() || w <= 0 || h <= 0) {
        return 0;
    }
    const std::uint64_t key = FnvKey(tag);
    if (stale) {
        nx2_modern_invalidate_texture(key);
    } else if (nx2_modern_has_texture(key)) {
        return key;
    }
    if (upload_budget <= 0) {
        return 0;
    }
    --upload_budget;

    if (crop_front && w > h) {
        // GameTDB full wraps put the front cover on the right ~47.5%.
        const int x0 = (w * 525) / 1000;
        const int fw = std::max(1, w - x0);
        std::vector<std::uint8_t> front(static_cast<std::size_t>(fw) * static_cast<std::size_t>(h) * 4);
        const auto* src = reinterpret_cast<const std::uint8_t*>(px.data());
        for (int y = 0; y < h; ++y) {
            std::memcpy(front.data() + static_cast<std::size_t>(y) * fw * 4,
                        src + (static_cast<std::size_t>(y) * w + x0) * 4,
                        static_cast<std::size_t>(fw) * 4);
        }
        return nx2_modern_upload_texture(key, front.data(), fw, h) ? key : 0;
    }
    return nx2_modern_upload_texture(key, reinterpret_cast<const std::uint8_t*>(px.data()), w, h) ? key : 0;
}

std::uint64_t EnsureIconTexture(const Game& g, int& icon_budget, int& upload_budget) {
    if (g.icon.empty() || g.icon_size <= 0) {
        Game& mg = const_cast<Game&>(g);
        if (!mg.icon_tried && icon_budget > 0) {
            LoadIcon(mg, icon_budget);
        }
    }
    if (g.icon.empty() || g.icon_size <= 0) {
        return 0;
    }
    const std::string tag = "icon:" + g.path + ":" + std::to_string(g.anim_frame);
    return EnsureImageTexture(tag, g.icon, g.icon_size, g.icon_size, false, false, upload_budget);
}

std::uint64_t EnsureModernTileTexture(Game& g,
                                      bool prefer_cover,
                                      bool covers_shown,
                                      int& cover_budget,
                                      int& icon_budget,
                                      int& upload_budget,
                                      std::vector<std::shared_ptr<const Covers::Art>>& held,
                                      int& out_w,
                                      int& out_h,
                                      int& out_wrap) {
    out_w = 0;
    out_h = 0;
    out_wrap = 0;
    if (g.form == Game::Form::Group) {
        return 0;
    }
    const auto try_cover = [&]() -> std::uint64_t {
        if (!covers_shown || g.form == Game::Form::Movie) {
            return 0;
        }
        std::shared_ptr<const Covers::Art> art = Covers::Get(g, cover_budget);
        if (!art || art->image.Empty()) {
            return 0;
        }
        held.push_back(art);
        const bool is_wrap = art->full_wrap && art->image.w > art->image.h;
        const std::string tag = std::string(is_wrap ? "wrap:" : "cover:") + g.path;
        out_w = is_wrap ? (art->image.w * 475) / 1000 : art->image.w;
        out_h = art->image.h;
        out_wrap = is_wrap ? 1 : 0;
        return EnsureImageTexture(tag, art->image.px, art->image.w, art->image.h, is_wrap, false, upload_budget);
    };
    const auto try_icon = [&]() -> std::uint64_t {
        if (const std::uint64_t k = EnsureIconTexture(g, icon_budget, upload_budget)) {
            out_w = g.icon_size;
            out_h = g.icon_size;
            out_wrap = 0;
            return k;
        }
        return 0;
    };

    if (prefer_cover) {
        if (const std::uint64_t k = try_cover()) {
            return k;
        }
        return try_icon();
    }
    if (const std::uint64_t k = try_icon()) {
        return k;
    }
    return try_cover();
}

std::uint64_t EnsureHeroTexture(const std::string& hero_path, int& upload_budget) {
    static std::string s_hero_path;
    static std::uint64_t s_hero_key = 0;
    if (hero_path.empty()) {
        return 0;
    }
    const std::string tag = "hero:" + hero_path;
    const std::uint64_t key = FnvKey(tag);
    if (hero_path == s_hero_path && s_hero_key == key && nx2_modern_has_texture(key)) {
        return key;
    }
    if (nx2_modern_has_texture(key)) {
        s_hero_path = hero_path;
        s_hero_key = key;
        return key;
    }
    if (upload_budget <= 0) {
        return 0;
    }
    SwitchFrontend::Ui::Image img;
    if (!Images::LoadFile(OnCard(hero_path), img, 1920) || img.Empty()) {
        return 0;
    }
    const std::uint64_t uploaded = EnsureImageTexture(tag, img.px, img.w, img.h, false, false, upload_budget);
    if (uploaded) {
        s_hero_path = hero_path;
        s_hero_key = uploaded;
    }
    return uploaded;
}

std::uint64_t EnsureWallpaperTexture(const std::string& wp_path, int& upload_budget) {
    static std::string s_wp_path;
    static std::uint64_t s_wp_key = 0;
    if (wp_path.empty()) {
        return 0;
    }
    const std::string tag = "wp:" + wp_path;
    const std::uint64_t key = FnvKey(tag);
    if (wp_path == s_wp_path && s_wp_key == key && nx2_modern_has_texture(key)) {
        return key;
    }
    if (nx2_modern_has_texture(key)) {
        s_wp_path = wp_path;
        s_wp_key = key;
        return key;
    }
    if (upload_budget <= 0) {
        return 0;
    }
    SwitchFrontend::Ui::Image img;
    if (!Images::LoadFile(OnCard(wp_path), img, 1920) || img.Empty()) {
        return 0;
    }
    const std::uint64_t uploaded = EnsureImageTexture(tag, img.px, img.w, img.h, false, false, upload_budget);
    if (uploaded) {
        s_wp_path = wp_path;
        s_wp_key = uploaded;
    }
    return uploaded;
}

std::uint32_t ExtractIconAccentRgb(const std::vector<SwitchFrontend::Ui::u32>& px, int size) {
    if (px.empty() || size <= 4) {
        return 0;
    }
    struct Bin {
        float r = 0.0f, g = 0.0f, b = 0.0f, w = 0.0f;
    };
    Bin bins[12]{};
    const int lo = (size * 8) / 100;
    const int hi = std::max(lo + 1, (size * 92) / 100);
    const int span = hi - lo;
    constexpr int kSamples = 32;

    for (int sy = 0; sy < kSamples; ++sy) {
        const int y = lo + (sy * span) / kSamples;
        for (int sx = 0; sx < kSamples; ++sx) {
            const int x = lo + (sx * span) / kSamples;
            const std::size_t idx = static_cast<std::size_t>(y) * static_cast<std::size_t>(size) + static_cast<std::size_t>(x);
            if (idx >= px.size()) {
                continue;
            }
            const std::uint32_t p = px[idx];
            const std::uint8_t a = static_cast<std::uint8_t>((p >> 24) & 0xFF);
            if (a < 180) {
                continue;
            }
            const float r = static_cast<float>(p & 0xFF) / 255.0f;
            const float g = static_cast<float>((p >> 8) & 0xFF) / 255.0f;
            const float b = static_cast<float>((p >> 16) & 0xFF) / 255.0f;

            const float mx = std::max({r, g, b});
            const float mn = std::min({r, g, b});
            const float d = mx - mn;
            const float v = mx;
            const float s = mx > 0.0001f ? (d / mx) : 0.0f;

            if (s < 0.22f || v < 0.18f || (v > 0.94f && s < 0.25f)) {
                continue;
            }
            float h = 0.0f;
            if (d > 0.0001f) {
                if (mx == r) {
                    h = std::fmod((g - b) / d + 6.0f, 6.0f);
                } else if (mx == g) {
                    h = (b - r) / d + 2.0f;
                } else {
                    h = (r - g) / d + 4.0f;
                }
                h *= 60.0f;
            }
            const int bi = std::clamp(static_cast<int>(h / 30.0f), 0, 11);
            const float wt = std::pow(s, 1.8f) * (0.25f + 0.75f * v);
            bins[bi].r += r * wt;
            bins[bi].g += g * wt;
            bins[bi].b += b * wt;
            bins[bi].w += wt;
        }
    }

    int best = -1;
    float best_w = 0.5f;
    for (int i = 0; i < 12; ++i) {
        if (bins[i].w > best_w) {
            best_w = bins[i].w;
            best = i;
        }
    }
    if (best < 0) {
        return 0;
    }
    const Bin& b = bins[best];
    const auto clamp_u8 = [](float x) -> std::uint32_t {
        return static_cast<std::uint32_t>(std::clamp(static_cast<int>(x * 255.0f + 0.5f), 0, 255));
    };
    const std::uint32_t R = clamp_u8(b.r / b.w);
    const std::uint32_t G = clamp_u8(b.g / b.w);
    const std::uint32_t B = clamp_u8(b.b / b.w);
    return (R << 16) | (G << 8) | B;
}

std::uint32_t AccentForGame(const Game& g) {
    static std::unordered_map<std::string, std::uint32_t> s_accent_cache;
    if (g.form == Game::Form::Group && g.tint != 0) {
        return g.tint & 0x00FFFFFFu;
    }
    if (auto it = s_accent_cache.find(g.path); it != s_accent_cache.end()) {
        return it->second;
    }
    if (!g.icon.empty() && g.icon_size > 0) {
        const std::uint32_t rgb = ExtractIconAccentRgb(g.icon, g.icon_size);
        s_accent_cache.emplace(g.path, rgb);
        return rgb;
    }
    return 0;
}

std::uint32_t SmoothAccentRgb(std::uint32_t target_rgb, bool light, float now_sec) {
    static bool s_inited = false;
    static float s_last_t = 0.0f;
    static float s_cur[3] = {0.0f, 0.0f, 0.0f};

    const std::uint32_t eff = target_rgb ? target_rgb : (light ? 0x0EB881u : 0x2CE5A7u);
    const float tr = static_cast<float>((eff >> 16) & 0xFF);
    const float tg = static_cast<float>((eff >> 8) & 0xFF);
    const float tb = static_cast<float>(eff & 0xFF);

    const float dt = now_sec - s_last_t;
    s_last_t = now_sec;
    if (!s_inited || dt < 0.0f || dt > 0.5f) {
        s_cur[0] = tr;
        s_cur[1] = tg;
        s_cur[2] = tb;
        s_inited = true;
    } else {
        const float alpha = std::min(1.0f, dt * 10.0f);
        s_cur[0] += (tr - s_cur[0]) * alpha;
        s_cur[1] += (tg - s_cur[1]) * alpha;
        s_cur[2] += (tb - s_cur[2]) * alpha;
    }
    const auto u = [](float v) -> std::uint32_t {
        return static_cast<std::uint32_t>(std::clamp(static_cast<int>(v + 0.5f), 0, 255));
    };
    return (u(s_cur[0]) << 16) | (u(s_cur[1]) << 8) | u(s_cur[2]);
}

} // namespace

void App::DrawProgressModern(const std::string& title, const std::string& line, int files, float seconds) {
    Nx2Theme theme{};
    bool eff_light = light;
    if (!modern_themes.empty()) {
        const ModernTheme& mt = CurModernTheme();
        int wp_budget = 1;
        const std::uint64_t wp_key = EnsureWallpaperTexture(mt.wallpaper_path, wp_budget);
        FillModernThemeSkin(mt, light, wp_key, eff_light, theme.skin);
    } else {
        theme.skin.dynamic_accent = 1;
        theme.skin.backdrop_blur = -1.0f;
        theme.skin.backdrop_dim = -1.0f;
        theme.skin.backdrop_opacity = -1.0f;
    }
    theme.light = eff_light ? 1 : 0;
    theme.show_labels = show_labels ? 1 : 0;
    theme.time_sec = seconds;

    const std::string sub = files > 0 ? (std::to_string(files) + (files == 1 ? " file processed" : " files processed")) : "Please wait...";
    Nx2ProgressFrame frame{};
    frame.title = "nx2-flow";
    frame.subtitle = sub.c_str();
    frame.stage = title.c_str();
    frame.detail = line.c_str();
    frame.path_text = "";
    frame.fraction = -1.0f;
    frame.seconds = seconds;
    nx2_modern_render_progress(&theme, &frame, nullptr, nullptr, 0);
}

void App::DrawModern(SwitchFrontend::Ui::Canvas& fallback_canvas) {
    hits.clear();
    row_hits.clear();
    ask_hits.clear();
    row_lists_active = 0;

    // Modes that rely on direct CPU pixel frames (FFmpeg video / QuickJS style thumbnail previews)
    // render through the classic path into `fallback_canvas` and blit smoothly via GLES2 texture slot 0.
    if (mode == Mode::Player || mode == Mode::Layouts || mode == Mode::StyleLook) {
        Draw(fallback_canvas);
        nx2_modern_render_rgba_fallback(
            reinterpret_cast<const std::uint8_t*>(fallback_canvas.Data()),
            fallback_canvas.Width(),
            fallback_canvas.Height());
        return;
    }

    Nx2Theme theme{};
    bool eff_light = light;
    int wp_budget = 1;
    if (!modern_themes.empty()) {
        const bool live_preview = mode == Mode::Styles && modern_now && modern_studio_tab == 1 &&
                                  styles_cursor >= 0 && styles_cursor < static_cast<int>(modern_themes.size()) &&
                                  modern_themes[styles_cursor].problem.empty();
        const ModernTheme& mt = live_preview ? modern_themes[styles_cursor] : CurModernTheme();
        const std::uint64_t wp_key = EnsureWallpaperTexture(mt.wallpaper_path, wp_budget);
        FillModernThemeSkin(mt, light, wp_key, eff_light, theme.skin);
    } else {
        theme.skin.dynamic_accent = 1;
        theme.skin.backdrop_blur = -1.0f;
        theme.skin.backdrop_dim = -1.0f;
        theme.skin.backdrop_opacity = -1.0f;
    }
    theme.light = eff_light ? 1 : 0;
    theme.show_fps = show_fps ? 1 : 0;
    theme.show_labels = Labels() ? 1 : 0;
    theme.fps = frame_rate;
    theme.time_sec = time;
    theme.pointer_on = pointer_on ? 1 : 0;
    theme.pointer_x = pointer_x;
    theme.pointer_y = pointer_y;
    theme.pointer_note = pointer_note.empty() ? nullptr : pointer_note.c_str();
    theme.source_kind = Source();
    theme.source_label = source_pc ? "PC" : source_usb ? "USB" : "SD Card";
    theme.notice = (notice_left > 0.0f && !notice.empty()) ? notice.c_str() : nullptr;
    theme.notice_error = notice_error ? 1 : 0;
    theme.busy = busy.empty() ? nullptr : busy.c_str();
    std::string loading_str;
    if (mode == Mode::Shelf && (view_scanning || usb_scanning)) {
        loading_str = !view_line.empty() ? view_line : "Scanning library...";
    }
    theme.loading_line = loading_str.empty() ? nullptr : loading_str.c_str();

    Nx2Ask ask_in{};
    if (ask != Ask::None) {
        ask_in.active = 1;
        ask_in.warning = ask_warning ? 1 : 0;
        ask_in.title = ask_title.c_str();
        ask_in.text = ask_text.c_str();
        ask_in.yes = ask_yes.c_str();
        ask_in.no = ask_no.c_str();
        ask_in.extra = ask_x.c_str();
        ask_in.extra_is_y = ask_x_is_y ? 1 : 0;
    }

    Nx2HitOut out_hits[kMaxHitsOut]{};
    int hit_count = 0;

    int cover_budget = 3;
    int icon_budget = 10;
    int upload_budget = 10;
    std::vector<std::shared_ptr<const Covers::Art>> held_art;

    const auto apply_hits = [&](int n, bool has_list) {
        if (has_list) {
            row_lists_active = 1;
        }
        for (int i = 0; i < n && i < kMaxHitsOut; ++i) {
            const Nx2HitOut& h = out_hits[i];
            if (h.kind == 0) {
                hits.push_back({h.x0, h.y0, h.x1, h.y1, h.index, h.cursor, {}});
            } else if (h.kind == 1) {
                hits.push_back({h.x0, h.y0, h.x1, h.y1, -1, -1, h.action});
            } else if (h.kind == 2) {
                row_hits.push_back({static_cast<int>(h.x0), static_cast<int>(h.y0), static_cast<int>(h.x1), static_cast<int>(h.y1),
                                    h.index, h.cursor});
            } else if (h.kind == 3) {
                ask_hits.push_back({static_cast<int>(h.x0), static_cast<int>(h.y0), static_cast<int>(h.x1), static_cast<int>(h.y1),
                                    h.key});
            }
        }
    };

    const auto pack_rows = [](const std::vector<Row>& src, std::vector<Nx2Row>& dst) {
        dst.clear();
        dst.reserve(src.size());
        for (const Row& r : src) {
            dst.push_back({r.label.c_str(), r.value.c_str(), r.help.c_str(), r.arrows ? 1 : 0, r.check ? 1 : 0, r.primary ? 1 : 0, r.id});
        }
    };

    switch (mode) {
    case Mode::Shelf:
    case Mode::Zoom:
    case Mode::Launch: {
        std::vector<const char*> vnames;
        vnames.reserve(views.size());
        int active_vis_view = 0;
        for (int vi = 0; vi < static_cast<int>(views.size()); ++vi) {
            const ViewDef& v = views[vi];
            if (vi == view || (!v.hidden && ViewMissing(v).empty())) {
                if (vi == view) {
                    active_vis_view = static_cast<int>(vnames.size());
                }
                vnames.push_back(v.name.c_str());
            }
        }

        const int count = static_cast<int>(games.size());
        std::vector<std::string> ver_buf(count), sz_buf(count), slot_buf(count);
        std::vector<Nx2ShelfItem> sitems(count);

        const int sel = count > 0 ? std::clamp(selected, 0, count - 1) : 0;
        const int cols = ModernCols();
        const int vis_rows = ModernRows();
        const bool is_strip = (modern_layout == 2 || modern_layout == 3);
        const bool is_list = (modern_layout == 4);
        const bool prefer_cover = (modern_layout == 3);

        // Compute the visible index window matching ui.rs for crisp, fast texture streaming.
        auto in_window = [&](int i) -> bool {
            if (count <= 0) return false;
            if (is_strip) {
                const int center_i = std::clamp(static_cast<int>(std::lround(position)), 0, count - 1);
                return std::abs(i - center_i) <= 9;
            }
            if (is_list) {
                const int first = std::clamp(static_cast<int>(std::floor(modern_scroll)) - 1, 0, std::max(0, count - 1));
                return i >= first && i < std::min(count, first + 14);
            }
            const int first_row = std::max(0, static_cast<int>(std::floor(modern_scroll)) - 1);
            const int lo = first_row * cols;
            const int hi = std::min(count - 1, (first_row + vis_rows + 2) * cols - 1);
            return i >= lo && i <= hi;
        };

        std::uint64_t hero_key = 0;
        std::uint32_t accent_target = 0;
        if (count > 0) {
            Game& sel_g = games[sel];
            if (sel_g.form != Game::Form::Group) {
                std::string hero_path;
                if (ModernHeroCache(sel_g, hero_path)) {
                    hero_key = EnsureHeroTexture(hero_path, upload_budget);
                }
                if ((sel_g.icon.empty() || sel_g.icon_size <= 0) && !sel_g.icon_tried && icon_budget > 0) {
                    LoadIcon(sel_g, icon_budget);
                }
            }
            accent_target = AccentForGame(sel_g);
        }
        const std::uint32_t accent_rgb = SmoothAccentRgb(accent_target, light, time);

        for (int i = 0; i < count; ++i) {
            Game& g = games[i];
            if (!g.version.empty()) {
                ver_buf[i] = "v" + g.version;
            }
            if (g.size > 0 && g.form != Game::Form::Group) {
                sz_buf[i] = HumanBytes(g.size);
            }
            if (!g.slot.empty() && g.slot != "default") {
                slot_buf[i] = "Save: " + g.slot;
            }
            std::uint64_t tkey = 0;
            int tw = 0, th = 0, wrap = 0;
            if (in_window(i) && g.form != Game::Form::Group) {
                StepIcon(g);
                tkey = EnsureModernTileTexture(g, prefer_cover, covers_shown, cover_budget, icon_budget, upload_budget, held_art, tw, th, wrap);
            }
            sitems[i] = {
                g.title.c_str(),
                g.publisher.c_str(),
                ver_buf[i].c_str(),
                sz_buf[i].c_str(),
                BadgeFor(g),
                slot_buf[i].c_str(),
                g.note.c_str(),
                g.error.c_str(),
                LaunchModeFor(StartsLayered(g), g),
                PlatformToneFor(g),
                tkey,
                tw,
                th,
                wrap,
                g.form == Game::Form::Group ? 1 : 0,
                g.tint,
                i,
                -1,
            };
        }

        const std::vector<Nx2Hint> hints =
            mode == Mode::Zoom
                ? std::vector<Nx2Hint>{{"A", "Select", 1}, {"X", "Options", 0}, {"B", "Back", 0}}
                : mode == Mode::Launch
                      ? std::vector<Nx2Hint>{{"A", "Start", 1}, {"X", "Options", 0}, {"B", "Back", 0}}
                      : std::vector<Nx2Hint>{{"A", "Play", 1}, {"X", "Options", 0}, {"RS", "Layout", 0}, {"L / R", "Views", 0},
                                             {"+", "Transfer / MTP", 0}, {"-", "Settings", 0}};

        std::string sel_title_id, sel_format, sel_location, sel_path, sel_content, sel_save_info, sel_modified;
        if (count > 0) {
            const Game& sel_g = games[sel];
            sel_title_id = UpperHex(sel_g.id);
            sel_format = FormatFor(sel_g);
            sel_location = LocationFor(sel_g);
            sel_path = sel_g.path;
            sel_content = ContentFor(sel_g);
            sel_save_info = SaveInfoFor(sel_g);
            sel_modified = ModifiedFor(sel_g.mtime);
        }

        Nx2ShelfFrame sf{};
        sf.view_names = vnames.empty() ? nullptr : vnames.data();
        sf.view_count = static_cast<int>(vnames.size());
        sf.active_view = active_vis_view;
        sf.open_group = open_group.c_str();
        sf.items = sitems.empty() ? nullptr : sitems.data();
        sf.item_count = static_cast<int>(sitems.size());
        sf.selected_index = sel;
        sf.position = position;
        sf.total_count = count;
        sf.hero_tex_key = hero_key;
        sf.accent_rgb = accent_rgb;
        sf.grid_cols = cols;
        sf.grid_rows = vis_rows;
        sf.dock_focus = -1;
        sf.layout_mode = modern_layout;
        sf.zoom_mode = mode == Mode::Zoom ? 1 : mode == Mode::Launch ? 2 : 0;
        sf.zoom_focus = mode == Mode::Zoom ? zoom_focus : launch_focus;
        sf.zoom_t = zoom;
        sf.empty_title = source_pc ? "No games found on PC" : source_usb ? "No games found on USB drive" : "No games found";
        sf.empty_body = "Press + to open Transfer / USB MTP and add games, or press - to configure folders in Settings.";
        sf.hints = hints.data();
        sf.hint_count = static_cast<int>(hints.size());
        sf.sel_title_id = sel_title_id.empty() ? nullptr : sel_title_id.c_str();
        sf.sel_format = sel_format.empty() ? nullptr : sel_format.c_str();
        sf.sel_location = sel_location.empty() ? nullptr : sel_location.c_str();
        sf.sel_path = sel_path.empty() ? nullptr : sel_path.c_str();
        sf.sel_content = sel_content.empty() ? nullptr : sel_content.c_str();
        sf.sel_save_info = sel_save_info.empty() ? nullptr : sel_save_info.c_str();
        sf.sel_modified = sel_modified.empty() ? nullptr : sel_modified.c_str();
        sf.scroll_pos = modern_scroll;

        hit_count = nx2_modern_render_shelf(&theme, &sf, &ask_in, out_hits, kMaxHitsOut);
        apply_hits(hit_count, false);
        return;
    }

    case Mode::Sheet: {
        const Game* game = Selected();
        if (!game) {
            return;
        }
        std::string sub = game->publisher;
        if (!game->version.empty()) {
            sub += (sub.empty() ? "" : "   ·   ") + std::string("v") + game->version;
        }
        if (game->size > 0) {
            sub += (sub.empty() ? "" : "   ·   ") + HumanBytes(game->size);
        }
        if (!game->note.empty()) {
            sub += (sub.empty() ? "" : "   ·   ") + game->note;
        }

        const std::vector<int> cats_ids = SheetCats();
        std::vector<std::string> cat_tags(cats_ids.size());
        std::vector<Nx2Cat> cats;
        cats.reserve(cats_ids.size());
        for (std::size_t i = 0; i < cats_ids.size(); ++i) {
            cat_tags[i] = ModernSheetTag(cats_ids[i]);
            cats.push_back({SheetCatName(cats_ids[i]), cat_tags[i].c_str(), 0, cats_ids[i] == sheet_cat ? 1 : 0});
        }

        std::string b1h, b1b, b2h, b2b, info_line;
        int b1t = 0, b2t = 0;
        if (IsSheetStartCat(sheet_cat)) {
            bool hwarn = false;
            const std::string hs = ModernHostSummary(hwarn);
            if (hwarn && !hs.empty()) {
                b1h = "Host compatibility notice";
                b1b = hs;
                b1t = 2;
            }
            info_line = ModernSheetBanner(b2h, b2b, b2t);
            if (!info_line.empty()) {
                b2h = "";
                b2b = info_line;
                b2t = 1;
            }
        }

        std::vector<Row> rows = SheetPage();
        bool has_cta = !rows.empty() && rows.back().primary;
        Row cta_row{};
        if (has_cta) {
            cta_row = rows.back();
            rows.pop_back();
        }
        std::vector<Nx2Row> nrows;
        pack_rows(rows, nrows);
        const bool cta_focused = has_cta && !sheet_on_cats && sheet_cursor >= static_cast<int>(rows.size());
        const int cur = std::clamp(sheet_cursor, 0, std::max(0, static_cast<int>(rows.size() + (has_cta ? 1 : 0)) - 1));
        const std::string help = (!sheet_on_cats && cur < static_cast<int>(rows.size())) ? rows[cur].help
                                 : (cta_focused ? cta_row.help : std::string{});

        std::vector<std::string> fk, fv;
        std::vector<int> fw;
        if (IsSheetTroubleCat(sheet_cat)) {
            const std::string folder = game->Folder();
            const bool has_crash = Exists(folder + "/crash.txt");
            fk = {"Folder", "Log", "Crash report", "Path"};
            fv = {folder + "/", Exists(folder + "/log.txt") ? folder + "/log.txt" : "(none yet)",
                  has_crash ? folder + "/crash.txt (crash recorded)" : "(none)", game->path};
            fw = {0, 0, has_crash ? 1 : 0, 0};
        }
        std::vector<const char*> fkp, fvp;
        for (std::size_t i = 0; i < fk.size(); ++i) {
            fkp.push_back(fk[i].c_str());
            fvp.push_back(fv[i].c_str());
        }

        const std::vector<Nx2Hint> hints = {{"A", "Select", 1}, {"< >", "Change", 0}, {"L / R", "Tabs", 0}, {"+", "Start game", 0}, {"B", "Close", 0}};

        std::string meta1 = game->version.empty() ? std::string{} : ("v" + game->version);
        std::string meta2 = game->size > 0 ? HumanBytes(game->size) : std::string{};

        std::uint64_t sheet_hero_key = 0;
        if (game->form != Game::Form::Group) {
            std::string hero_path;
            if (ModernHeroCache(*game, hero_path)) {
                sheet_hero_key = EnsureHeroTexture(hero_path, upload_budget);
            }
        }
        const std::uint64_t sheet_icon_key = EnsureIconTexture(*game, icon_budget, upload_budget);
        const std::uint32_t sheet_accent_rgb = SmoothAccentRgb(AccentForGame(*game), light, time);

        Nx2TwoColFrame tf{};
        tf.is_game_sheet = 1;
        tf.header_title = game->title.c_str();
        tf.header_sub = sub.c_str();
        tf.header_badge = BadgeFor(*game);
        tf.header_platform_tone = PlatformToneFor(*game);
        tf.header_meta1 = meta1.empty() ? nullptr : meta1.c_str();
        tf.header_meta2 = meta2.empty() ? nullptr : meta2.c_str();
        tf.header_icon_key = sheet_icon_key;
        tf.hero_tex_key = sheet_hero_key;
        tf.accent_rgb = sheet_accent_rgb;
        tf.cats = cats.data();
        tf.cat_count = static_cast<int>(cats.size());
        tf.on_cats = sheet_on_cats ? 1 : 0;
        tf.banner = {b1h.c_str(), b1b.c_str(), b1t};
        tf.banner2 = {b2h.c_str(), b2b.c_str(), b2t};
        tf.rows = nrows.empty() ? nullptr : nrows.data();
        tf.row_count = static_cast<int>(nrows.size());
        tf.cursor = sheet_on_cats ? -1 : std::min(cur, std::max(0, static_cast<int>(nrows.size()) - 1));
        tf.pinned_cta = {cta_row.label.c_str(), cta_row.value.c_str(), cta_row.help.c_str(), 0, 0, 1, cta_row.id};
        tf.has_pinned_cta = has_cta ? 1 : 0;
        tf.pinned_focused = cta_focused ? 1 : 0;
        tf.help_text = help.c_str();
        tf.footer_lines = fkp.empty() ? nullptr : fkp.data();
        tf.footer_values = fvp.empty() ? nullptr : fvp.data();
        tf.footer_warn = fw.empty() ? nullptr : fw.data();
        tf.footer_count = static_cast<int>(fkp.size());
        tf.hints = hints.data();
        tf.hint_count = static_cast<int>(hints.size());

        hit_count = nx2_modern_render_two_col(&theme, &tf, &ask_in, out_hits, kMaxHitsOut);
        apply_hits(hit_count, !sheet_on_cats);
        return;
    }

    case Mode::Settings: {
        const std::vector<int> cats_ids = SettingsCats();
        std::vector<Nx2Cat> cats;
        cats.reserve(cats_ids.size());
        for (int cat : cats_ids) {
            cats.push_back({SettingsCatName(cat), "", SettingsCatHasSep(cat) ? 1 : 0, cat == settings_cat ? 1 : 0});
        }
        const std::vector<Row> rows = SettingsPage();
        std::vector<Nx2Row> nrows;
        pack_rows(rows, nrows);
        const int cur = std::clamp(settings_cursor, 0, std::max(0, static_cast<int>(rows.size()) - 1));
        const std::string help = (!settings_on_cats && !rows.empty()) ? rows[cur].help : std::string{};
        const std::string sub = std::string(kName) + " " + kVersion;
        const std::string from = source_pc ? "PC" : source_usb ? "USB drive" : "SD card";

        bool hwarn = false;
        const std::string hsum = ModernHostSummary(hwarn);
        std::vector<const char*> fkp, fvp;
        std::vector<int> fw;
        std::string missing_loader;
        if (!hsum.empty()) {
            fkp.push_back("Host");
            fvp.push_back(hsum.c_str());
            fw.push_back(hwarn ? 1 : 0);
        }
        if (!Exists(kGameNro)) {
            missing_loader = std::string("Missing ") + kGameNro;
            fkp.push_back("Loader");
            fvp.push_back(missing_loader.c_str());
            fw.push_back(1);
        }

        const bool more = use_usb || use_net;
        std::vector<Nx2Hint> hints = {{"A", "Select", 1}, {"< >", "Change", 0}, {"L / R", "Tabs", 0}};
        if (more) {
            hints.push_back({"Y", "Games from", 0});
        }
        hints.push_back({"B", "Close", 0});

        Nx2TwoColFrame tf{};
        tf.is_game_sheet = 0;
        tf.header_title = "Settings";
        tf.header_sub = sub.c_str();
        tf.header_badge = nullptr;
        tf.header_platform_tone = 0;
        tf.header_meta1 = nullptr;
        tf.header_meta2 = nullptr;
        tf.hero_tex_key = 0;
        tf.accent_rgb = 0;
        tf.header_chip_label = "Games from";
        tf.header_chip_value = from.c_str();
        tf.cats = cats.data();
        tf.cat_count = static_cast<int>(cats.size());
        tf.on_cats = settings_on_cats ? 1 : 0;
        tf.rows = nrows.empty() ? nullptr : nrows.data();
        tf.row_count = static_cast<int>(nrows.size());
        tf.cursor = settings_on_cats ? -1 : cur;
        tf.help_text = help.c_str();
        tf.footer_lines = fkp.empty() ? nullptr : fkp.data();
        tf.footer_values = fvp.empty() ? nullptr : fvp.data();
        tf.footer_warn = fw.empty() ? nullptr : fw.data();
        tf.footer_count = static_cast<int>(fkp.size());
        tf.hints = hints.data();
        tf.hint_count = static_cast<int>(hints.size());

        hit_count = nx2_modern_render_two_col(&theme, &tf, &ask_in, out_hits, kMaxHitsOut);
        apply_hits(hit_count, !settings_on_cats);
        return;
    }

    case Mode::Transfer: {
        const Transfer::State st = Transfer::Look();
        std::string doing = !st.running ? "Stopped"
                            : !st.listening ? "Opening port..."
                            : address.empty() ? "Waiting for Wi-Fi..."
                            : "Waiting for connection...";
        if (st.busy) {
            doing = st.current;
        } else if (st.connected && !address.empty()) {
            doing = "Connected";
        }
        const std::uint32_t sfiles = st.files >= transfer_files_before ? st.files - transfer_files_before : st.files;
        const std::uint64_t sbytes = st.bytes >= transfer_bytes_before ? st.bytes - transfer_bytes_before : st.bytes;
        std::string note;
        if (transfer_kbps > 0) {
            note = "Limit: " + ModernTransferCapText();
        } else if (st.busy && st.queue_size > 0 && st.queue_now * 2 >= st.queue_size) {
            note = "Buffer: " + std::to_string(st.queue_now) + "/" + std::to_string(st.queue_size);
        }
        std::vector<const char*> lines;
        lines.reserve(st.lines.size());
        for (const std::string& l : st.lines) {
            lines.push_back(l.c_str());
        }
        const char* mtp_btn = nx2_mtp_is_active() ? "Stop USB MTP" : "Start USB MTP";
        const Nx2Hint hints[] = {{"Y", mtp_btn, 0}, {"B", "Back", 0}};

        Nx2TransferFrame tr{};
        tr.address = address.c_str();
        tr.port = Transfer::kPort;
        tr.net_status = doing.c_str();
        tr.net_busy = st.busy ? 1 : 0;
        tr.net_done = st.done;
        tr.net_total = st.total;
        tr.net_speed_bps = transfer_speed;
        tr.net_files = sfiles;
        tr.net_bytes = sbytes;
        tr.net_note = note.c_str();
        tr.log_lines = lines.empty() ? nullptr : lines.data();
        tr.log_count = static_cast<int>(lines.size());
        tr.hints = hints;
        tr.hint_count = 2;

        hit_count = nx2_modern_render_transfer(&theme, &tr, &ask_in, out_hits, kMaxHitsOut);
        apply_hits(hit_count, false);
        return;
    }

    case Mode::LogViewer: {
        const Game* game = Selected();
        const std::string title = log_is_crash ? "Crash report" : "Last log";
        const std::string meta = (game ? game->title : std::string{}) + "  ·  " + (log_is_crash ? "crash.txt" : "log.txt") +
                                 (log_preview.ok ? "  ·  " + HumanBytes(log_preview.file_size) : "");
        constexpr int kVis = 24;
        std::vector<const char*> lptrs;
        std::vector<int> ltones;
        const int total = static_cast<int>(log_wrapped.size());
        for (int i = 0; i < kVis && log_scroll + i < total; ++i) {
            const std::string& s = log_wrapped[log_scroll + i];
            lptrs.push_back(s.c_str());
            int tone = 0;
            if (s.rfind("--- ", 0) == 0) tone = 1;
            else if (log_is_crash && (s.rfind("ended:", 0) == 0 || s.rfind("console's record:", 0) == 0)) tone = 2;
            ltones.push_back(tone);
        }
        std::string fright;
        if (log_preview.ok && total > 0) {
            fright = "Lines " + std::to_string(log_scroll + 1) + "-" + std::to_string(std::min(total, log_scroll + kVis)) + " of " +
                     std::to_string(total);
        }
        const Nx2Hint hints[] = {{"Up / Dn", "Scroll", 0}, {"B", "Back", 0}};
        Nx2LogFrame lf{};
        lf.title = title.c_str();
        lf.meta = meta.c_str();
        lf.is_warning = log_is_crash ? 1 : 0;
        lf.lines = lptrs.empty() ? nullptr : lptrs.data();
        lf.line_tones = ltones.empty() ? nullptr : ltones.data();
        lf.line_count = static_cast<int>(lptrs.size());
        lf.scroll = log_scroll;
        lf.total_lines = total;
        lf.visible_lines = kVis;
        lf.footer_left = log_card_path.c_str();
        lf.footer_right = fright.c_str();
        lf.hints = hints;
        lf.hint_count = 2;
        hit_count = nx2_modern_render_log(&theme, &lf, &ask_in, out_hits, kMaxHitsOut);
        apply_hits(hit_count, false);
        return;
    }

    case Mode::Health: {
        const Game* game = Selected();
        const auto hlines = BuildHealthLines();
        std::vector<const char*> lptrs;
        std::vector<int> ltones;
        for (const auto& [txt, tone] : hlines) {
            lptrs.push_back(txt.c_str());
            ltones.push_back(tone);
        }
        const Nx2Hint hints[] = {{"B", "Back", 0}};
        Nx2LogFrame lf{};
        lf.title = "Container check";
        lf.meta = game ? game->title.c_str() : "";
        lf.is_warning = health_report.status != Nup::HealthStatus::Ok ? 1 : 0;
        lf.lines = lptrs.empty() ? nullptr : lptrs.data();
        lf.line_tones = ltones.empty() ? nullptr : ltones.data();
        lf.line_count = static_cast<int>(lptrs.size());
        lf.total_lines = static_cast<int>(lptrs.size());
        lf.visible_lines = static_cast<int>(lptrs.size());
        lf.footer_left = game ? game->path.c_str() : "";
        lf.footer_right = "";
        lf.hints = hints;
        lf.hint_count = 1;
        hit_count = nx2_modern_render_log(&theme, &lf, &ask_in, out_hits, kMaxHitsOut);
        apply_hits(hit_count, false);
        return;
    }

    case Mode::Unpack: {
        const Extract::Progress p = Extract::Look();
        const float frac = p.total ? std::clamp(static_cast<float>(p.done) / static_cast<float>(p.total), 0.0f, 1.0f) : -1.0f;
        std::string detail = HumanBytes(p.done) + " of " + HumanBytes(p.total);
        const float secs = time - unpack_since;
        if (secs > 2.0f && p.done > 0) {
            char mb[32];
            std::snprintf(mb, sizeof mb, "   ·   %.1f MB/s", static_cast<double>(p.done) / secs / 1048576.0);
            detail += mb;
        }
        const char* sub = !dumping ? (unpack_prepare ? "Preparing 32-bit game" : unpack_prepare64 ? "Preparing for LayeredFS" : "Unpacking for LayeredFS")
                          : dump_xci ? "Backing up game card" : "Backing up game card for LayeredFS";
        const Nx2Hint hints[] = {{"B", "Cancel", 0}};
        Nx2ProgressFrame pf{};
        pf.title = unpacking.title.c_str();
        pf.subtitle = sub;
        pf.header_icon_key = EnsureIconTexture(unpacking, icon_budget, upload_budget);
        pf.stage = p.stage.c_str();
        pf.detail = detail.c_str();
        pf.path_text = unpack_into.c_str();
        pf.fraction = frac;
        pf.seconds = secs;
        pf.hints = hints;
        pf.hint_count = 1;
        hit_count = nx2_modern_render_progress(&theme, &pf, &ask_in, out_hits, kMaxHitsOut);
        apply_hits(hit_count, false);
        return;
    }

    case Mode::Cutting: {
        const Parts::Progress p = Parts::Look();
        const float frac = p.total ? std::clamp(static_cast<float>(p.done) / static_cast<float>(p.total), 0.0f, 1.0f) : -1.0f;
        std::string detail = HumanBytes(p.done) + " of " + HumanBytes(p.total);
        const float secs = time - cut_since;
        if (secs > 2.0f && p.done > 0) {
            char mb[32];
            std::snprintf(mb, sizeof mb, "   ·   %.1f MB/s", static_cast<double>(p.done) / secs / 1048576.0);
            detail += mb;
        }
        const Nx2Hint hints[] = {{"B", "Back", 0}};
        Nx2ProgressFrame pf{};
        pf.title = cutting.title.c_str();
        pf.subtitle = p.joining ? "Joining parts" : "Cutting into parts";
        pf.header_icon_key = EnsureIconTexture(cutting, icon_budget, upload_budget);
        pf.stage = p.stage.c_str();
        pf.detail = detail.c_str();
        pf.path_text = "Do not turn off the console while this runs.";
        pf.fraction = frac;
        pf.seconds = secs;
        pf.hints = hints;
        pf.hint_count = 1;
        hit_count = nx2_modern_render_progress(&theme, &pf, &ask_in, out_hits, kMaxHitsOut);
        apply_hits(hit_count, false);
        return;
    }

    case Mode::Styles: {
        if (modern_now) {
            std::vector<Nx2AppearanceItem> aitems;
            std::vector<std::string> str_subs, str_badges, str_s1, str_s2, str_s3, str_s4;
            int cursor = 0;
            int preview_layout = modern_layout;
            std::vector<Nx2Hint> hints;

            if (modern_studio_tab == 0) {
                static const char* const kLayoutSubs[5] = {
                    "Full-canvas icon wall",
                    "Icon grid + info sidebar",
                    "Dock + technical inspector",
                    "Clamped vertical cover flow",
                    "10-row list + preview panel",
                };
                static const char* const kLayoutDescs[5] = {
                    "Pure 6x3 icon grid maximizing cover art with hover badges and clean bottom hints.",
                    "Left 70% dense 6x4 icon grid paired with a right 30% vertical selected-game sidebar.",
                    "Full-width 8-slot sliding icon dock over a dual-card hero showcase and Title ID inspector.",
                    "Cohesive vertical box art stage with borderless centered title and metadata pills.",
                    "Fast scannable 10-row list with border-only focus ring and dynamic right details card.",
                };
                static const char* const kSpec1[5] = {"6 x 3 Grid", "6 x 4 Grid", "8-Slot Dock", "Cover Stage", "10-Row List"};
                static const char* const kSpec2[5] = {"Icons", "Icons + Hero", "Hero + Facts", "Vertical Art", "Mini Icons"};
                static const char* const kSpec3[5] = {"No Sidebar", "30% Sidebar", "9-Row Table", "Borderless", "Details Card"};
                static const char* const kSpec4[5] = {"Fast Browse", "Balanced", "Power User", "Showcase", "Compact Info"};

                aitems.reserve(kModernLayoutCount);
                for (int i = 0; i < kModernLayoutCount; ++i) {
                    aitems.push_back({
                        ModernLayoutName(i),
                        kLayoutSubs[i],
                        kLayoutDescs[i],
                        "",
                        i == modern_layout ? "ACTIVE" : "",
                        i == modern_layout ? 1 : 0,
                        i,
                        0, 0, 0, 0,
                        kSpec1[i], kSpec2[i], kSpec3[i], kSpec4[i],
                    });
                }
                cursor = std::clamp(styles_cursor, 0, kModernLayoutCount - 1);
                preview_layout = cursor;
                hints = {{"A", "Apply", 1}, {"L / R", "Tab", 0}, {"ZL / ZR", eff_light ? "Dark" : "Light", 0}, {"B", "Back", 0}};
            } else {
                const std::size_t n = modern_themes.size();
                aitems.reserve(n);
                str_subs.resize(n);
                str_badges.resize(n);
                str_s1.resize(n);
                str_s2.resize(n);
                str_s3.resize(n);
                str_s4.resize(n);
                for (std::size_t k = 0; k < n; ++k) {
                    const ModernTheme& mt = modern_themes[k];
                    const bool is_lt = (mt.mode == "light") ? true : (mt.mode == "dark") ? false : light;
                    const ModernThemePalette& p = is_lt ? mt.light : mt.dark;
                    const std::uint32_t def_bg = is_lt ? 0xFFECEFF4u : 0xFF111317u;
                    const std::uint32_t def_card = is_lt ? 0xFFFFFFFFu : 0xFF1B1E24u;
                    const std::uint32_t def_acc = is_lt ? 0xFF0EB881u : 0xFF2CE5A7u;
                    const std::uint32_t def_txt = is_lt ? 0xFF161A22u : 0xFFFFFFFFu;
                    const char* src_lbl = mt.source == ModernTheme::Source::Builtin
                                              ? "Built-in"
                                              : mt.source == ModernTheme::Source::LegacyStyle ? "Legacy Style" : "Custom";
                    str_subs[k] = mt.author.empty() ? std::string{src_lbl} : (std::string{src_lbl} + "  ·  " + mt.author);
                    str_badges[k] = !mt.problem.empty() ? "ERROR" : (static_cast<int>(k) == modern_theme ? "ACTIVE" : "");
                    str_s1[k] = mt.mode == "light" ? "Light Only" : mt.mode == "dark" ? "Dark Only" : "Auto Dark/Light";
                    str_s2[k] = mt.dynamic_accent ? "Dynamic Accent" : "Locked Accent";
                    if (mt.card_radius > 0.0f) {
                        str_s3[k] = std::to_string(static_cast<int>(mt.card_radius + 0.5f)) + "px Corners";
                    } else {
                        str_s3[k] = "22px Corners";
                    }
                    if (!mt.wallpaper_path.empty()) {
                        str_s4[k] = "Wallpaper";
                    } else if (mt.backdrop_opacity >= 0.0f && mt.backdrop_opacity <= 0.01f) {
                        str_s4[k] = "Flat Backdrop";
                    } else {
                        str_s4[k] = "Blurred Hero";
                    }
                    aitems.push_back({
                        mt.name.c_str(),
                        str_subs[k].c_str(),
                        mt.description.c_str(),
                        mt.problem.c_str(),
                        str_badges[k].c_str(),
                        static_cast<int>(k) == modern_theme ? 1 : 0,
                        mt.default_layout,
                        p.bg ? p.bg : def_bg,
                        p.card ? p.card : def_card,
                        p.accent ? p.accent : def_acc,
                        p.text ? p.text : def_txt,
                        str_s1[k].c_str(),
                        str_s2[k].c_str(),
                        str_s3[k].c_str(),
                        str_s4[k].c_str(),
                    });
                }
                cursor = n > 0 ? std::clamp(styles_cursor, 0, static_cast<int>(n) - 1) : 0;
                hints = {{"A", "Apply", 1}, {"L / R", "Tab", 0}, {"ZL / ZR", eff_light ? "Dark" : "Light", 0},
                         {"X", "Export", 0}, {"Y", "Reload", 0}, {"B", "Back", 0}};
            }

            Nx2AppearanceFrame af{};
            af.active_tab = modern_studio_tab;
            af.active_layout = modern_layout;
            af.preview_layout = preview_layout;
            af.is_light = eff_light ? 1 : 0;
            af.items = aitems.empty() ? nullptr : aitems.data();
            af.item_count = static_cast<int>(aitems.size());
            af.cursor = cursor;
            af.hints = hints.data();
            af.hint_count = static_cast<int>(hints.size());

            hit_count = nx2_modern_render_appearance(&theme, &af, &ask_in, out_hits, kMaxHitsOut);
            apply_hits(hit_count, true);
            return;
        }
        [[fallthrough]];
    }

    default: {
        // Unified modern list screen for every remaining management view.
        std::string title, subtitle, right_meta, empty_text;
        std::uint64_t icon_key = 0;
        Nx2Banner banner{};
        std::vector<Row> rows;
        int cursor = 0;
        std::vector<Nx2Hint> hints = {{"A", "Select", 1}, {"B", "Back", 0}};

        const Game* sel = Selected();

        if (mode == Mode::Advanced && sel) {
            title = sel->title;
            subtitle = "Advanced options";
            icon_key = EnsureIconTexture(*sel, icon_budget, upload_budget);
            banner = {"Game loader overrides", "Incorrect values can prevent games from starting. Press X to reset a row.", 2};
            rows = AdvancedRows();
            cursor = advanced_cursor;
            hints = {{"< >", "Change", 1}, {"X", "Reset", 0}, {"B", "Back", 0}};
        } else if (mode == Mode::Saves && sel) {
            title = sel->title;
            subtitle = "Saved data";
            icon_key = EnsureIconTexture(*sel, icon_budget, upload_budget);
            rows = SaveRows();
            cursor = saves_cursor;
            hints = {{"A", "Use slot", 1}, {"Y", "Backups", 0}, {"X", "Delete", 0}, {"B", "Back", 0}};
        } else if (mode == Mode::Backups && sel) {
            title = sel->title;
            subtitle = "Save backups";
            icon_key = EnsureIconTexture(*sel, icon_budget, upload_budget);
            rows = BuildBackupsRows();
            cursor = backups_cursor;
            empty_text = "No backups yet. Press Y to back up now.";
            hints = {{"Y", "Back up now", 1}, {"A", "Restore", 0}, {"X", "Delete", 0}, {"B", "Back", 0}};
        } else if (mode == Mode::Views) {
            title = "Views and folders";
            rows = ViewsRows();
            cursor = views_cursor;
            hints = {{"A", "Edit", 1}, {"< >", "Shows", 0}, {"Y", "Show now", 0}, {"X", "Delete", 0}, {"B", "Back", 0}};
        } else if (mode == Mode::ViewEdit && view_edit >= 0 && view_edit < static_cast<int>(views.size())) {
            title = "View: " + views[view_edit].name;
            rows = ViewEditRows();
            cursor = view_edit_cursor;
            hints = {{"A", "Choose", 1}, {"< >", "Change", 0}, {"X", "Remove", 0}, {"B", "Back", 0}};
        } else if (mode == Mode::Styles) {
            if (modern_now) {
                title = "Modern Themes";
                right_meta = "/nx2-flow/themes/";
                for (std::size_t k = 0; k < modern_themes.size(); ++k) {
                    const ModernTheme& mt = modern_themes[k];
                    Row r;
                    r.label = mt.name;
                    r.check = static_cast<int>(k) == modern_theme;
                    r.arrows = false;
                    if (!mt.problem.empty()) {
                        r.value = "Error";
                        r.help = "Cannot use theme: " + mt.problem;
                    } else {
                        const char* src_lbl = mt.source == ModernTheme::Source::Builtin
                                                  ? "Built-in"
                                                  : mt.source == ModernTheme::Source::LegacyStyle ? "Legacy Style" : "Custom";
                        r.value = mt.author.empty() ? std::string{src_lbl} : (std::string{src_lbl} + " · " + mt.author);
                        r.help = mt.description.empty() ? std::string{"Custom modern theme pack."} : mt.description;
                    }
                    rows.push_back(std::move(r));
                }
                cursor = styles_cursor;
                hints = {{"A", "Apply", 1}, {"X", "Export", 0}, {"Y", "Reload", 0}, {"B", "Back", 0}};
            } else {
                title = "Styles";
                right_meta = "/nx2-flow/styles/";
                for (std::size_t k = 0; k < styles.size(); ++k) {
                    const Style& st = styles[k];
                    Row r;
                    r.label = st.name + (st.builtin ? "" : "  (custom)");
                    r.check = static_cast<int>(k) == style;
                    r.arrows = st.problem.empty();
                    r.value = !st.problem.empty() ? "Error" : styles_off.count(st.id) ? "Hidden in L / R" : "In L / R";
                    r.help = st.problem.empty() ? st.description : ("Cannot use style: " + st.problem);
                    rows.push_back(std::move(r));
                }
                cursor = styles_cursor;
                hints = {{"A", "Apply", 1}, {"< >", "In L / R", 0}, {"X", "Export", 0}, {"Y", "Reload", 0}, {"B", "Back", 0}};
            }
        } else if (mode == Mode::Sources) {
            title = sources_welcome ? "Where are your games?" : "USB drive and PC";
            if (sources_welcome) {
                banner = {"The SD card is always read", "Turn on USB drive or PC network sources if you use them.", 1};
            }
            rows = SourcesRows();
            cursor = sources_cursor;
        } else if (mode == Mode::Files) {
            title = "Extraction";
            right_meta = std::string("Card: ") + Parts::CardKindName(card_kind);
            rows = BuildFilesRows();
            cursor = files_cursor;
            hints = {{"A", "Unpack / Change", 1}, {"X", "Cut / Join", 0}, {"Y", "Delete", 0}, {"B", "Back", 0}};
        } else if (mode == Mode::Dups) {
            title = "Duplicates";
            rows = BuildDupsRows();
            cursor = dup_cursor;
            empty_text = "No duplicate archives found for unpacked games.";
            hints = {{"A", "Mark", 1}, {"Y", "Mark all", 0}, {"X", "Delete marked", 0}, {"B", "Back", 0}};
        } else if (mode == Mode::Picker) {
            title = "Games folder";
            subtitle = picker_path.empty() ? "/" : picker_path;
            right_meta = std::to_string(picker_nups) + (picker_nups == 1 ? " game" : " games");
            for (const std::string& d : picker_folders) {
                rows.push_back({d, "", "A to open subfolder, X to use this folder."});
            }
            cursor = picker_cursor;
            empty_text = "No subfolders. Press X to use this folder.";
            hints = {{"A", "Open", 0}, {"X", "Use folder", 1}, {"B", picker_path.empty() ? "Cancel" : "Up", 0}};
        } else if (mode == Mode::PickGame) {
            title = unpacking.title;
            subtitle = "Select title to unpack";
            rows = BuildPickGameRows();
            cursor = pick_cursor;
        } else if (mode == Mode::PickFolder) {
            title = "Unrestored game files";
            subtitle = "Select destination folder";
            rows = BuildPickFolderRows();
            cursor = left_cursor;
        } else if (mode == Mode::OverlayKeys) {
            title = "Overlay buttons";
            rows = OverlayKeysRows();
            cursor = keys_cursor;
            hints = {{"< >", "Hold time", 0}, {"A", "Buttons", 1}, {"X", "Remove", 0}, {"B", "Back", 0}};
        } else if (mode == Mode::ComboButtons) {
            title = combo_editing >= static_cast<int>(overlay_combos.size()) ? "New button combination" : "Combination buttons";
            rows = BuildComboButtonsRows();
            cursor = combo_cursor;
            hints = {{"A", "Toggle", 1}, {"B", "Done", 0}};
        } else if (mode == Mode::Place && sel) {
            title = sel->title;
            subtitle = "Views and folders";
            rows = BuildPlaceRows();
            cursor = place_cursor;
            empty_text = "No custom views or folders yet. Create them in Settings > Views.";
        } else if (mode == Mode::Nro) {
            if (const Game* g = NroItem()) {
                title = g->title;
                subtitle = nro_page == 1 ? "Move to folder" : g->publisher;
                icon_key = EnsureIconTexture(*g, icon_budget, upload_budget);
                rows = NroRows();
                cursor = nro_cursor;
            }
        }

        std::vector<Nx2Row> nrows;
        pack_rows(rows, nrows);
        const int cur = std::clamp(cursor, 0, std::max(0, static_cast<int>(rows.size()) - 1));
        const std::string help = !rows.empty() ? rows[cur].help : std::string{};

        Nx2ListFrame lf{};
        lf.title = title.c_str();
        lf.subtitle = subtitle.c_str();
        lf.right_meta = right_meta.c_str();
        lf.header_icon_key = icon_key;
        lf.banner = banner;
        lf.rows = nrows.empty() ? nullptr : nrows.data();
        lf.row_count = static_cast<int>(nrows.size());
        lf.cursor = rows.empty() ? -1 : cur;
        lf.help_text = help.c_str();
        lf.empty_text = empty_text.c_str();
        lf.hints = hints.data();
        lf.hint_count = static_cast<int>(hints.size());

        hit_count = nx2_modern_render_list(&theme, &lf, &ask_in, out_hits, kMaxHitsOut);
        apply_hits(hit_count, !rows.empty());
        return;
    }
    }
}

} // namespace Flow
