// SPDX-License-Identifier: GPL-2.0-or-later
// C-ABI bridge to menu/rust (`libnx2flow_modern.a`): Switch 2 USB MTP server and modern GLES2 UI renderer.
#pragma once

#include <cstddef>
#include <cstdint>

struct Nx2MtpStatus {
    // 0 = Starting, 1 = WaitingCable, 2 = Connected, 3 = Session, 4 = Transfer, 5 = Error
    int state;
    int active;
    // 0 = None, 1 = ToPc, 2 = ToSwitch, 3 = Copy
    int dir;
    std::uint64_t current_done;
    std::uint64_t current_total;
    std::uint64_t total_files;
    std::uint64_t total_bytes;
    std::uint64_t speed_bps;
    std::uint64_t elapsed_ms;
    std::uint32_t usb_mps;
    char current_file[96];
    char error_msg[96];
};

struct Nx2HitOut {
    float x0;
    float y0;
    float x1;
    float y1;
    // 0 = shelf_item, 1 = action_button, 2 = row, 3 = ask_button
    int kind;
    int index;
    int cursor;
    char key;
    char action[32];
};

struct Nx2ThemeSkin {
    int active;                // 0 = Default (Cocoon), 1 = custom skin active
    int dynamic_accent;        // 1 = extract per-game icon accent, 0 = lock to skin accent
    std::uint32_t bg;          // 0xAARRGGBB (0 = inherit dark/light default)
    std::uint32_t bg_bottom;
    std::uint32_t card;
    std::uint32_t card_soft;
    std::uint32_t raised;
    std::uint32_t pill;
    std::uint32_t border;
    std::uint32_t text;
    std::uint32_t text_dim;
    std::uint32_t text_faint;
    std::uint32_t accent;      // 0xAARRGGBB (0 = default Cocoon Mint)
    std::uint32_t accent_on;   // 0xAARRGGBB (0 = auto contrast from accent)
    std::uint32_t sw2;         // 0 = default Switch 2 badge color
    std::uint32_t sw1;         // 0 = default Switch 1 badge color
    float card_radius;         // <= 0 = default (22.0), else clamped 6..32
    float tile_radius;         // <= 0 = layout default, else clamped 4..32
    float card_alpha;          // <= 0 = default, else clamped 0.35..1.0
    float backdrop_blur;       // < 0 = default (1.0), else 0.0 (sharp) .. 1.0 (full blur)
    float backdrop_dim;        // < 0 = default, else 0.0..0.85
    float backdrop_opacity;    // < 0 = default, else 0.0 (off) .. 1.0
    std::uint64_t wallpaper_tex_key; // optional custom wallpaper texture key
    int wallpaper_over_hero;   // 1 = always show theme wallpaper; 0 = game hero takes priority
};

struct Nx2Theme {
    int light;
    int show_fps;
    int show_labels;
    float fps;
    float time_sec;
    int pointer_on;
    int pointer_x;
    int pointer_y;
    const char* pointer_note;
    int source_kind;
    const char* source_label;
    const char* notice;
    int notice_error;
    const char* busy;
    const char* loading_line;
    Nx2ThemeSkin skin;
};

struct Nx2Hint {
    const char* key;
    const char* label;
    int primary;
};

struct Nx2Row {
    const char* label;
    const char* value;
    const char* help;
    int arrows;
    int check;
    int primary;
    int id;
};

struct Nx2Cat {
    const char* name;
    const char* tag;
    int separator_before;
    int active;
};

struct Nx2Banner {
    const char* title;
    const char* body;
    // 0 = none, 1 = info, 2 = warning, 3 = error
    int tone;
};

struct Nx2Ask {
    int active;
    int warning;
    const char* title;
    const char* text;
    const char* yes;
    const char* no;
    const char* extra;
    int extra_is_y;
};

struct Nx2ShelfItem {
    const char* title;
    const char* publisher;
    const char* version;
    const char* size_text;
    const char* badge;
    const char* slot_text;
    const char* note;
    const char* error;
    const char* launch_mode;
    // 0=neutral, 1=switch2_mint, 2=switch1_coral, 3=homebrew_indigo, 4=plugin_amber, 5=folder_gold
    int platform_tone;
    std::uint64_t tex_key;
    int tex_w;
    int tex_h;
    int is_full_wrap;
    int is_folder;
    std::uint32_t folder_rgb;
    int place;
    int slot;
};

struct Nx2ShelfFrame {
    const char* const* view_names;
    int view_count;
    int active_view;
    const char* open_group;
    const Nx2ShelfItem* items;
    int item_count;
    int selected_index;
    float position;
    int total_count;
    std::uint64_t hero_tex_key;
    // 0 = default Cocoon Mint, 0x00RRGGBB = smoothly blended accent from highlighted game icon
    std::uint32_t accent_rgb;
    int grid_cols;
    int grid_rows;
    int dock_focus;
    // 0 = Grid (6x2), 1 = Compact (8x3), 2 = Docket, 3 = Cover Flow, 4 = List Detail
    int layout_mode;
    // 0 = shelf, 1 = zoom, 2 = launch
    int zoom_mode;
    int zoom_focus;
    float zoom_t;
    const char* empty_title;
    const char* empty_body;
    const Nx2Hint* hints;
    int hint_count;
    // Selected-item technical metadata (for Docket inspector card).
    const char* sel_title_id;
    const char* sel_format;
    const char* sel_location;
    const char* sel_path;
    const char* sel_content;
    const char* sel_save_info;
    const char* sel_modified;
    float scroll_pos;
};

struct Nx2TwoColFrame {
    // 1 = Game Detail + Tabbed Options, 0 = Full-Width Top-Tabbed Settings
    int is_game_sheet;
    const char* header_title;
    const char* header_sub;
    const char* header_badge;
    int header_platform_tone;
    const char* header_meta1;
    const char* header_meta2;
    std::uint64_t header_icon_key;
    std::uint64_t hero_tex_key;
    std::uint32_t accent_rgb;
    const char* header_chip_label;
    const char* header_chip_value;
    const Nx2Cat* cats;
    int cat_count;
    int on_cats;
    Nx2Banner banner;
    Nx2Banner banner2;
    const Nx2Row* rows;
    int row_count;
    int cursor;
    Nx2Row pinned_cta;
    int has_pinned_cta;
    int pinned_focused;
    const char* help_text;
    const char* const* footer_lines;
    const char* const* footer_values;
    const int* footer_warn;
    int footer_count;
    const Nx2Hint* hints;
    int hint_count;
};

struct Nx2ListFrame {
    const char* title;
    const char* subtitle;
    const char* right_meta;
    std::uint64_t header_icon_key;
    Nx2Banner banner;
    const Nx2Row* rows;
    int row_count;
    int cursor;
    const char* help_text;
    const char* empty_text;
    const Nx2Hint* hints;
    int hint_count;
};

struct Nx2TransferFrame {
    const char* address;
    int port;
    const char* net_status;
    int net_busy;
    std::uint64_t net_done;
    std::uint64_t net_total;
    float net_speed_bps;
    std::uint32_t net_files;
    std::uint64_t net_bytes;
    const char* net_note;
    const char* const* log_lines;
    int log_count;
    const Nx2Hint* hints;
    int hint_count;
};

struct Nx2LogFrame {
    const char* title;
    const char* meta;
    int is_warning;
    const char* const* lines;
    const int* line_tones;
    int line_count;
    int scroll;
    int total_lines;
    int visible_lines;
    const char* footer_left;
    const char* footer_right;
    const Nx2Hint* hints;
    int hint_count;
};

struct Nx2ProgressFrame {
    const char* title;
    const char* subtitle;
    std::uint64_t header_icon_key;
    const char* stage;
    const char* detail;
    const char* path_text;
    float fraction;
    float seconds;
    const Nx2Hint* hints;
    int hint_count;
};

struct Nx2AppearanceItem {
    const char* name;
    const char* sub;
    const char* description;
    const char* error;
    const char* badge;
    int is_active;
    int layout_id;
    std::uint32_t swatch_bg;
    std::uint32_t swatch_card;
    std::uint32_t swatch_accent;
    std::uint32_t swatch_text;
    const char* spec1;
    const char* spec2;
    const char* spec3;
    const char* spec4;
};

struct Nx2AppearanceFrame {
    int active_tab;     // 0 = Layouts, 1 = Themes
    int active_layout;  // 0..4
    int preview_layout; // 0..4 (live stage layout preview)
    int is_light;       // 0 = dark, 1 = light
    const Nx2AppearanceItem* items;
    int item_count;
    int cursor;
    const Nx2Hint* hints;
    int hint_count;
};

#ifdef __SWITCH2__
extern "C" {
int nx2_mtp_start(int prio, int core, char* err_buf, std::size_t err_len);
void nx2_mtp_stop(void);
int nx2_mtp_is_active(void);
void nx2_mtp_get_status(Nx2MtpStatus* out);

int nx2_modern_init(void);
void nx2_modern_shutdown(void);
int nx2_modern_has_texture(std::uint64_t key);
int nx2_modern_upload_texture(std::uint64_t key, const std::uint8_t* rgba, int w, int h);
void nx2_modern_invalidate_texture(std::uint64_t key);
void nx2_modern_clear_textures(void);

int nx2_modern_render_shelf(const Nx2Theme* theme, const Nx2ShelfFrame* frame, const Nx2Ask* ask, Nx2HitOut* hits_out, int max_hits);
int nx2_modern_render_two_col(const Nx2Theme* theme, const Nx2TwoColFrame* frame, const Nx2Ask* ask, Nx2HitOut* hits_out, int max_hits);
int nx2_modern_render_list(const Nx2Theme* theme, const Nx2ListFrame* frame, const Nx2Ask* ask, Nx2HitOut* hits_out, int max_hits);
int nx2_modern_render_transfer(const Nx2Theme* theme, const Nx2TransferFrame* frame, const Nx2Ask* ask, Nx2HitOut* hits_out, int max_hits);
int nx2_modern_render_log(const Nx2Theme* theme, const Nx2LogFrame* frame, const Nx2Ask* ask, Nx2HitOut* hits_out, int max_hits);
int nx2_modern_render_progress(const Nx2Theme* theme, const Nx2ProgressFrame* frame, const Nx2Ask* ask, Nx2HitOut* hits_out, int max_hits);
int nx2_modern_render_appearance(const Nx2Theme* theme, const Nx2AppearanceFrame* frame, const Nx2Ask* ask, Nx2HitOut* hits_out, int max_hits);
int nx2_modern_render_rgba_fallback(const std::uint8_t* rgba, int w, int h);
}
#else
inline int nx2_mtp_start(int, int, char*, std::size_t) { return 0; }
inline void nx2_mtp_stop(void) {}
inline int nx2_mtp_is_active(void) { return 0; }
inline void nx2_mtp_get_status(Nx2MtpStatus* out) {
    if (out) {
        *out = Nx2MtpStatus{};
    }
}
inline int nx2_modern_init(void) { return -1; }
inline void nx2_modern_shutdown(void) {}
inline int nx2_modern_has_texture(std::uint64_t) { return 0; }
inline int nx2_modern_upload_texture(std::uint64_t, const std::uint8_t*, int, int) { return 0; }
inline void nx2_modern_invalidate_texture(std::uint64_t) {}
inline void nx2_modern_clear_textures(void) {}
inline int nx2_modern_render_shelf(const Nx2Theme*, const Nx2ShelfFrame*, const Nx2Ask*, Nx2HitOut*, int) { return 0; }
inline int nx2_modern_render_two_col(const Nx2Theme*, const Nx2TwoColFrame*, const Nx2Ask*, Nx2HitOut*, int) { return 0; }
inline int nx2_modern_render_list(const Nx2Theme*, const Nx2ListFrame*, const Nx2Ask*, Nx2HitOut*, int) { return 0; }
inline int nx2_modern_render_transfer(const Nx2Theme*, const Nx2TransferFrame*, const Nx2Ask*, Nx2HitOut*, int) { return 0; }
inline int nx2_modern_render_log(const Nx2Theme*, const Nx2LogFrame*, const Nx2Ask*, Nx2HitOut*, int) { return 0; }
inline int nx2_modern_render_progress(const Nx2Theme*, const Nx2ProgressFrame*, const Nx2Ask*, Nx2HitOut*, int) { return 0; }
inline int nx2_modern_render_appearance(const Nx2Theme*, const Nx2AppearanceFrame*, const Nx2Ask*, Nx2HitOut*, int) { return 0; }
inline int nx2_modern_render_rgba_fallback(const std::uint8_t*, int, int) { return 0; }
#endif
