// SPDX-License-Identifier: GPL-2.0-or-later
// Declarative theme packs for the native 1080p Rust GLES2 modern UI.
//
// Built-in presets plus custom JSON packs in `/nx2-flow/themes/<id>/theme.json`
// and automatic palette/wallpaper imports from legacy `/nx2-flow/styles/<id>/style.json`.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct Nx2ThemeSkin;

namespace Flow {

inline constexpr const char* kModernThemesDir = "/nx2-flow/themes";

struct ModernThemePalette {
    // All colors packed as 0xAARRGGBB (`0` = inherit built-in dark/light default).
    std::uint32_t bg{};
    std::uint32_t bg_bottom{};
    std::uint32_t card{};
    std::uint32_t card_soft{};
    std::uint32_t raised{};
    std::uint32_t pill{};
    std::uint32_t border{};
    std::uint32_t text{};
    std::uint32_t text_dim{};
    std::uint32_t text_faint{};
    std::uint32_t accent{};
    std::uint32_t accent_on{};
    std::uint32_t sw2{};
    std::uint32_t sw1{};
};

struct ModernTheme {
    enum class Source { Builtin, Custom, LegacyStyle };

    std::string id;
    std::string name;
    std::string author;
    std::string description;
    std::string folder;
    std::string problem;
    Source source{Source::Builtin};

    std::string mode{"auto"}; // "auto", "dark", "light"
    bool dynamic_accent{true};
    std::string wallpaper_path; // card path `/nx2-flow/...` or empty
    bool wallpaper_over_hero{false};
    int default_layout{-1}; // -1 = keep user's choice, 0..4 = grid/compact/docket/carousel/list

    float card_radius{0.0f};
    float tile_radius{0.0f};
    float card_alpha{0.0f};
    float backdrop_blur{-1.0f};
    float backdrop_dim{-1.0f};
    float backdrop_opacity{-1.0f};

    ModernThemePalette dark;
    ModernThemePalette light;
};

void EnsureModernThemesFolder();
std::vector<ModernTheme> LoadModernThemes();
bool ExportModernTheme(const ModernTheme& theme, std::string& out_dir, std::string& out_err);
void FillModernThemeSkin(const ModernTheme& theme,
                         bool user_light,
                         std::uint64_t wallpaper_tex_key,
                         bool& out_light,
                         Nx2ThemeSkin& out_skin);
bool ParseModernThemeJson(const std::string& json_text,
                          const std::string& folder,
                          ModernTheme& out,
                          std::string& err);
std::uint32_t ParseThemeHexColor(const std::string& s, bool* ok = nullptr);

} // namespace Flow
