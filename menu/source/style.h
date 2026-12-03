// SPDX-License-Identifier: GPL-2.0-or-later

// The menu's styles: how the library looks and moves. A style is a folder: style.json (its colours, background, text,
// buttons, cursor and rules) and layout.js (where each game stands, each frame: JavaScript, run by QuickJS-ng). The ones
// that come with the menu are built in (styles/ in the source, styles_builtin.h); a user's go in /nx2-flow/styles/<id>/.
// The wiki's Styles pages (docs/wiki/Styles.md) say everything a style can say.
#pragma once

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "ui_views.h"

namespace Flow {

using SwitchFrontend::Ui::Canvas;
using SwitchFrontend::Ui::Image;
using SwitchFrontend::Ui::u32;
using SwitchFrontend::Ui::Model;

/// One layer of a style's background, drawn back to front.
struct StyleLayer {
    std::string type;          // gradient, image, waves, bubbles, particles, glow, selected, shapes, checker, scanlines, grid, bar
    u32 color{0xFFFFFFFFu}, top{}, bottom{};
    float from{0.0f}, to{1.0f}; // (gradient: from where to where down the screen, 0..1; to_floor: down to the shelf's floor)
    bool from_floor{}, to_floor{};
    std::string file;          // (image: a PNG, JPEG or GIF in the style's folder)
    std::string fit{"cover"};  // cover, contain, stretch, tile
    float alpha{1.0f};
    float pulse_min{1.0f}, pulse_max{1.0f}, pulse_period{0.0f}; // (alpha going between the two, over the period in seconds)
    float scroll_x{}, scroll_y{}; // (pixels a second)
    float x{0.5f}, y{0.5f}, radius{300.0f};
    int count{3};
    float size_min{20.0f}, size_max{60.0f};
    float speed{1.0f}, amplitude{30.0f}, wavelength{400.0f}, thickness{80.0f};
    float line{1.0f};          // (grid, bar: a line's width in pixels)
    float flat{0.6f};          // (bar: the share of the screen's width, in its middle, where its edge is level)
    int seed{1};
    // (selected: where a game's own pictures are, and what to show without them)
    std::string images{"/nx2-flow/backgrounds"};
    std::string fallback{"cover"}; // cover, none
    std::string shown_for;  // (the game they were picked for)
    float shown_at{};
    // (the pictures, loaded when first drawn)
    bool loaded{};
    std::vector<Image> frames;
    std::vector<int> delays_ms;
    int total_ms{};
};

/// A button shown on the shelf: what it does stays the menu's (the button is fixed), the label is the style's.
struct StylePill {
    std::string action; // play, flip, options, start_settings, shelf, views
    std::string label;
};

struct Style {
    std::string id;             // the folder's name (a built-in's own)
    std::string name, author, description;
    bool builtin{};
    std::string folder;         // a user's: its folder on the card (as a path of the card); a built-in's: empty
    std::string native;         // a built-in's: the menu's own drawing of it, used when the menu draws in software
    std::string layout_source;  // layout.js
    std::string layout_name;    // (where it came from, for messages)
    bool endless{true};
    bool folders{};
    std::string navigation{"line"}; // line (left and right), grid, vertical
    bool arrange{};              // the games in places of pages, moved by hand (A held), with empty places
    int arrange_columns{4}, arrange_rows{3};
    int columns{1};
    std::string theme{"user"};  // dark, light, or the user's setting
    std::map<std::string, u32> colors;
    std::vector<StyleLayer> background; // empty: the menu's own wall and floor
    bool reflection{true}, floating{true}, cases{true};
    bool show_header{true}, show_host{true}, show_counter{true};
    bool show_title{true}, show_subtitle{true};
    bool show_clock{};
    int clock_x{-1}, clock_y{40}, clock_size{20}; // (x -1: the middle)
    bool show_battery{};
    int battery_x{1180}, battery_y{40}, battery_size{18};
    // (an open folder's name, with an arrow back: where, how large, its colours; 0: the theme's)
    bool folder_title{true};
    int folder_x{32}, folder_y{30}, folder_size{24};
    u32 folder_color{}, folder_background{};
    int pixel_font{};        // (a pixel font: each of its pixels this many wide; 0 the menu's own font)
    int pixelate{};          // (the games' pictures in squares of this many pixels)
    struct Text {
        std::string text;           // ({time}, {date}, {battery}, {title}, {publisher}, {index}, {count}, {style} are filled in)
        int x{-1}, y{40}, size{20}; // (x -1: the middle)
        u32 color{};                // (0: the text's colour)
        float blink{};              // (seconds a blink; 0 none)
        std::string align{"left"};  // (where x is: left, center, right; x -1 is always the middle)
    };
    /// A rounded box of its own (behind a clock, a title), or a picture of the style's folder (a logo), or the battery.
    struct Panel {
        std::string kind{"box"};    // box, image, battery
        float x{}, y{}, w{100}, h{40}, radius{12};
        u32 top{0xC0FFFFFFu}, bottom{0xC0FFFFFFu};
        std::string file;           // (image: in the style's folder)
        float alpha{1.0f};
        bool shadow{};
        bool loaded{};
        Image img;
    };
    std::vector<Panel> panels;
    /// A button of its own, where the style puts it: what it does stays the menu's (the button's own), how it looks is the
    /// style's: its shape, its colours, a picture of the style's folder or one of the menu's icons.
    struct Button {
        std::string action;         // settings, transfer, style, options, start_settings, flip, exit, play
        float x{}, y{}, size{64};   // (its middle)
        float w{}, h{};             // (its own width and height; 0: size)
        std::string shape{"circle"}; // circle, rounded, square
        u32 background{0xFFFFFFFFu}, color{0xFF505050u};
        std::string icon;           // one of the menu's (gear, power, link, info, shelf, flip, check, search, refresh, back), or
        std::string file;           // a picture of the style's folder
        bool hint{true};            // the button's name on a small badge
        bool shadow{true};
        u32 ring{};                 // (a ring round it, of this colour; 0: none)
        float ring_width{3};
        std::string text;           // (words on it, under its icon or alone: placeholders as in texts)
        float text_size{16};
        bool loaded{};
        Image img;
    };
    std::vector<Button> buttons;
    std::vector<Text> texts;     // (its own words on the screen: a heading, a line of help)
    std::vector<std::string> button_row; // (round buttons in a row: settings, transfer, style, options, start_settings, flip, exit)
    int button_row_y{560}, button_row_gap{100};
    bool start_hint{};           // ("A Start" at the bottom right)
    u32 outline_color{};   // (0: the accent's)
    int title_y{-126}, title_size{28}, subtitle_y{-100}, subtitle_size{17}; // (from the bottom when negative)
    // (where across, and how: x -1 is the middle; align left, center, right; width wraps it, lines at most; 0 colours: the theme's)
    int title_x{-1}, title_width{0}, title_lines{1}, subtitle_x{-1};
    std::string title_align{"center"}, subtitle_align{"center"};
    u32 title_color{}, subtitle_color{};
    bool show_pills{true}, show_corners{true};
    bool focus_sides{};
    std::string key_x{"start_settings"}, key_y{"options"}; // (what X and Y do on the shelf: any button's action)
    bool labels{true};           // (the pad's button on each of the menu's buttons, where one does its work)          // (left and right past the games' ends reach buttons at the sides: only a style that has them there)
    std::vector<StylePill> pills; // empty: the menu's own
    // (its sounds: an effect's name to a WAV file of its folder, in place of the menu's own; its music, a WAV file of its folder)
    std::map<std::string, std::string> sounds;
    float sounds_volume{1.0f};
    std::string music;
    float music_volume{0.7f};
    std::string music_per_game;  // (a folder: <its title id>.wav or <its name>.wav there, the selected game's own music)
    bool music_loop{true};
    std::string cursor_file;
    std::string cursor_shape;    // (with no picture: hand, or the menu's arrow)
    int cursor_hot_x{}, cursor_hot_y{}, cursor_size{48};
    bool cursor_player{};
    std::string cursor_player_text{"P1"};
    u32 cursor_player_color{0xFFE0B000u};
    bool cursor_loaded{};
    std::map<std::string, Model> models; // (style.json's "models": made of boxes, or read from an OBJ file of its folder)
    Image cursor;
    std::string problem;        // what was wrong with it (it is listed, and not used)
};

/// Every style: the built-in ones first, then the card's (/nx2-flow/styles/*/style.json), each by its folder's name.
std::vector<Style> LoadStyles();

/// A built-in style written to /nx2-flow/styles/<id>-copy/ (or -copy2...), to start one's own from. `to`: the folder made.
bool CopyStyle(const Style& style, std::string& to, std::string& error);

/// The menu's colours as the style says (after the dark or light theme is applied).
void ApplyStyleColors(const Style& style);

/// The selected game, for a background layer of type "selected": its own pictures in a folder (by its title id or its name),
/// else its cover.
struct StyleSelected {
    const Image* cover{};
    std::string id;   // its title id (16 hex digits), or empty
    std::string name;
};

/// The style's background, its layers back to front. False when it has none (the menu draws its own).
bool DrawStyleBackground(Canvas& c, Style& style, float time, float floor, const StyleSelected& selected = {});

/// A picture of the style's folder (a panel's, a button's), loaded the first time; null when it isn't there.
const Image* StylePicture(Style& style, const std::string& file, Image& img, bool& loaded);

/// The style's cursor (its picture loaded the first time); null when it has none.
const Image* StyleCursor(Style& style);

/// What layout.js is given each frame.
struct LayoutInput {
    int count{};
    float position{};      // the eased place of the selected game (on an endless shelf, past the games' own places)
    int selected{};        // the selected game's place
    float time{}, flip{};
    int x{}, y{}, w{}, h{}; // the shelf's area
    float case_h{}, floor{};
    bool loop{}, gpu{};
    int columns{1};
    // (an arranged style: each place's game or -1, the place selected, the page shown (eased), the game being moved)
    const std::vector<int>* slots{};
    int selected_slot{}, carrying{-1}, page_columns{4}, page_rows{3};
    float page{};
};

/// What layout.js says of one game: where it stands, how it is turned, what it is.
struct LayoutItem {
    int place{};           // its place (the game: the place's index, round the games on an endless shelf)
    float x{}, y{}, h{};   // its middle on screen, and its height
    float yaw{}, pitch{}, roll{};
    float shade{};
    float aspect{0.615f}, depth{0.105f};
    bool plain{};          // a plain card, no case's rim or hinge
    bool crop{};           // its picture keeps its shape: its middle fills the front, the rest is cut off
    bool reflect{true};
    float z{};             // drawn from the lowest to the highest
    bool icon{};           // its face is the game's icon, not its cover
    float gloss{};         // a glassy shine over its face, 0..1
    bool outline{};        // a ring round it (the selected one, say)
    float radius{0.024f};  // its corners' roundness, a share of its height
    float plate_pad{}, plate_pad_y{}, plate_radius{};  // a plate behind it, round its edges (glass, a frame): how far out, how round
    u32 plate_top{}, plate_bottom{};
    bool empty{};          // an empty place of an arranged grid (only its plate is drawn)
    int slot{-1};          // its place in an arranged style (for the pointer)
    std::string model;     // a model of the style's, in place of a case
    // (its title written beside it: dx, dy from its middle; align left, center or right)
    bool label{};
    float label_dx{}, label_dy{};
    int label_size{18};
    std::string label_align{"center"};
    bool label_accent{};   // in the accent's colour
    bool label_title{true}; // the game's name first (false: only its facts)
    std::vector<std::string> fields; // facts under it, a line each: publisher, version, size, kind, id, slot, start, note, ...
    int line_size{15};
    float label_width{560}; // (longer lines are cut short)
    bool label_sub{};      // the publisher under the title
    float label_alpha{1.0f};
};

/// A style's layout.js, run each frame. One at a time: the style in use.
class StyleScript {
public:
    StyleScript();
    ~StyleScript();
    StyleScript(const StyleScript&) = delete;
    StyleScript& operator=(const StyleScript&) = delete;

    /// False, with `error`, when it doesn't load (a mistake in it, no function layout).
    bool Load(const Style& style, std::string& error);
    /// False, with `error`, when it fails or takes too long (a frame's budget).
    bool Layout(const LayoutInput& in, std::vector<LayoutItem>& out, std::string& error);
    void Unload();
    const std::string& Loaded() const { return loaded; }

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
    std::string loaded;
};

} // namespace Flow
