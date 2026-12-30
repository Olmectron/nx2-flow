//! Flat `#[repr(C)]` snapshot structs mirrored verbatim in `menu/source/modern_ffi.h`.
//!
//! All `*const c_char` pointers are borrowed for the duration of a single `nx2_modern_render_*`
//! call (zero heap allocations across the C++/Rust boundary).

use core::ffi::{c_char, c_int};

/// Output hit rectangle returned to C++ in **1280x720 virtual coordinates** so existing
/// Joy-Con 2 mouse pointer and touch hit-testing continues to work unchanged.
#[repr(C)]
#[derive(Copy, Clone, Debug)]
pub struct Nx2HitOut {
    pub x0: f32,
    pub y0: f32,
    pub x1: f32,
    pub y1: f32,
    /// 0 = shelf_item, 1 = action_button, 2 = row, 3 = ask_button
    pub kind: c_int,
    /// shelf place or row index
    pub index: c_int,
    /// shelf slot or list cursor
    pub cursor: c_int,
    /// 'a', 'x', 'y', or 'b' for kind == 3
    pub key: c_char,
    /// Null-terminated action string for kind == 1
    pub action: [u8; 32],
}

impl Default for Nx2HitOut {
    fn default() -> Self {
        Self {
            x0: 0.0,
            y0: 0.0,
            x1: 0.0,
            y1: 0.0,
            kind: 0,
            index: -1,
            cursor: -1,
            key: 0,
            action: [0; 32],
        }
    }
}

#[repr(C)]
#[derive(Copy, Clone, Debug)]
pub struct Nx2ThemeSkin {
    /// 0 = Default (Cocoon), 1 = custom skin active
    pub active: c_int,
    /// 1 = extract per-game icon accent, 0 = lock to skin accent
    pub dynamic_accent: c_int,
    /// Colors in `0xAARRGGBB` (`0` = inherit dark/light default)
    pub bg: u32,
    pub bg_bottom: u32,
    pub card: u32,
    pub card_soft: u32,
    pub raised: u32,
    pub pill: u32,
    pub border: u32,
    pub text: u32,
    pub text_dim: u32,
    pub text_faint: u32,
    pub accent: u32,
    pub accent_on: u32,
    pub sw2: u32,
    pub sw1: u32,
    pub card_radius: f32,
    pub tile_radius: f32,
    pub card_alpha: f32,
    pub backdrop_blur: f32,
    pub backdrop_dim: f32,
    pub backdrop_opacity: f32,
    pub wallpaper_tex_key: u64,
    /// 1 = always prefer theme wallpaper; 0 = game hero takes priority
    pub wallpaper_over_hero: c_int,
}

impl Default for Nx2ThemeSkin {
    fn default() -> Self {
        Self {
            active: 0,
            dynamic_accent: 1,
            bg: 0,
            bg_bottom: 0,
            card: 0,
            card_soft: 0,
            raised: 0,
            pill: 0,
            border: 0,
            text: 0,
            text_dim: 0,
            text_faint: 0,
            accent: 0,
            accent_on: 0,
            sw2: 0,
            sw1: 0,
            card_radius: 0.0,
            tile_radius: 0.0,
            card_alpha: 0.0,
            backdrop_blur: -1.0,
            backdrop_dim: -1.0,
            backdrop_opacity: -1.0,
            wallpaper_tex_key: 0,
            wallpaper_over_hero: 0,
        }
    }
}

#[repr(C)]
#[derive(Copy, Clone)]
pub struct Nx2Theme {
    pub light: c_int,
    pub show_fps: c_int,
    pub show_labels: c_int,
    pub fps: f32,
    pub time_sec: f32,
    pub pointer_on: c_int,
    pub pointer_x: c_int,
    pub pointer_y: c_int,
    pub pointer_note: *const c_char,
    /// 0 = SD, 1 = USB, 2 = PC
    pub source_kind: c_int,
    pub source_label: *const c_char,
    pub notice: *const c_char,
    pub notice_error: c_int,
    pub busy: *const c_char,
    pub loading_line: *const c_char,
    pub skin: Nx2ThemeSkin,
}

impl Default for Nx2Theme {
    fn default() -> Self {
        Self {
            light: 0,
            show_fps: 0,
            show_labels: 1,
            fps: 60.0,
            time_sec: 0.0,
            pointer_on: 0,
            pointer_x: 0,
            pointer_y: 0,
            pointer_note: core::ptr::null(),
            source_kind: 0,
            source_label: core::ptr::null(),
            notice: core::ptr::null(),
            notice_error: 0,
            busy: core::ptr::null(),
            loading_line: core::ptr::null(),
            skin: Nx2ThemeSkin::default(),
        }
    }
}

#[repr(C)]
#[derive(Copy, Clone)]
pub struct Nx2Hint {
    pub key: *const c_char,
    pub label: *const c_char,
    pub primary: c_int,
}

#[repr(C)]
#[derive(Copy, Clone)]
pub struct Nx2Row {
    pub label: *const c_char,
    pub value: *const c_char,
    pub help: *const c_char,
    pub arrows: c_int,
    pub check: c_int,
    pub primary: c_int,
    pub id: c_int,
}

impl Default for Nx2Row {
    fn default() -> Self {
        Self {
            label: core::ptr::null(),
            value: core::ptr::null(),
            help: core::ptr::null(),
            arrows: 0,
            check: 0,
            primary: 0,
            id: -1,
        }
    }
}

#[repr(C)]
#[derive(Copy, Clone)]
pub struct Nx2Cat {
    pub name: *const c_char,
    pub tag: *const c_char,
    pub separator_before: c_int,
    pub active: c_int,
}

#[repr(C)]
#[derive(Copy, Clone)]
pub struct Nx2Banner {
    pub title: *const c_char,
    pub body: *const c_char,
    /// 0 = none, 1 = info, 2 = warning, 3 = error
    pub tone: c_int,
}

impl Default for Nx2Banner {
    fn default() -> Self {
        Self {
            title: core::ptr::null(),
            body: core::ptr::null(),
            tone: 0,
        }
    }
}

#[repr(C)]
#[derive(Copy, Clone)]
pub struct Nx2Ask {
    pub active: c_int,
    pub warning: c_int,
    pub title: *const c_char,
    pub text: *const c_char,
    pub yes: *const c_char,
    pub no: *const c_char,
    pub extra: *const c_char,
    pub extra_is_y: c_int,
}

impl Default for Nx2Ask {
    fn default() -> Self {
        Self {
            active: 0,
            warning: 0,
            title: core::ptr::null(),
            text: core::ptr::null(),
            yes: core::ptr::null(),
            no: core::ptr::null(),
            extra: core::ptr::null(),
            extra_is_y: 0,
        }
    }
}

#[repr(C)]
#[derive(Copy, Clone)]
pub struct Nx2ShelfItem {
    pub title: *const c_char,
    pub publisher: *const c_char,
    pub version: *const c_char,
    pub size_text: *const c_char,
    pub badge: *const c_char,
    pub slot_text: *const c_char,
    pub note: *const c_char,
    pub error: *const c_char,
    pub launch_mode: *const c_char,
    /// 0=neutral, 1=switch2_mint, 2=switch1_coral, 3=homebrew_indigo, 4=plugin_amber, 5=folder_gold
    pub platform_tone: c_int,
    pub tex_key: u64,
    pub tex_w: c_int,
    pub tex_h: c_int,
    pub is_full_wrap: c_int,
    pub is_folder: c_int,
    pub folder_rgb: u32,
    pub place: c_int,
    pub slot: c_int,
}

#[repr(C)]
#[derive(Copy, Clone)]
pub struct Nx2ShelfFrame {
    pub view_names: *const *const c_char,
    pub view_count: c_int,
    pub active_view: c_int,
    pub open_group: *const c_char,
    pub items: *const Nx2ShelfItem,
    pub item_count: c_int,
    pub selected_index: c_int,
    pub position: f32,
    pub total_count: c_int,
    pub hero_tex_key: u64,
    /// 0 = default Cocoon Mint, 0x00RRGGBB = smoothly blended accent from highlighted game icon
    pub accent_rgb: u32,
    pub grid_cols: c_int,
    pub grid_rows: c_int,
    /// -1 = grid focused, 0..5 = floating bottom utility dock item focused
    pub dock_focus: c_int,
    /// 0 = Grid (6x2), 1 = Compact (8x3), 2 = Docket, 3 = Cover Flow, 4 = List Detail
    pub layout_mode: c_int,
    /// 0 = shelf, 1 = zoom, 2 = launch
    pub zoom_mode: c_int,
    pub zoom_focus: c_int,
    pub zoom_t: f32,
    pub empty_title: *const c_char,
    pub empty_body: *const c_char,
    pub hints: *const Nx2Hint,
    pub hint_count: c_int,
    /// Selected-item technical metadata (for Docket inspector card).
    pub sel_title_id: *const c_char,
    pub sel_format: *const c_char,
    pub sel_location: *const c_char,
    pub sel_path: *const c_char,
    pub sel_content: *const c_char,
    pub sel_save_info: *const c_char,
    pub sel_modified: *const c_char,
    pub scroll_pos: f32,
}

#[repr(C)]
#[derive(Copy, Clone)]
pub struct Nx2TwoColFrame {
    /// 1 = Game Detail + Tabbed Options, 0 = Full-Width Top-Tabbed Settings
    pub is_game_sheet: c_int,
    pub header_title: *const c_char,
    pub header_sub: *const c_char,
    pub header_badge: *const c_char,
    pub header_platform_tone: c_int,
    pub header_meta1: *const c_char,
    pub header_meta2: *const c_char,
    pub header_icon_key: u64,
    pub hero_tex_key: u64,
    pub accent_rgb: u32,
    pub header_chip_label: *const c_char,
    pub header_chip_value: *const c_char,
    pub cats: *const Nx2Cat,
    pub cat_count: c_int,
    pub on_cats: c_int,
    pub banner: Nx2Banner,
    pub banner2: Nx2Banner,
    pub rows: *const Nx2Row,
    pub row_count: c_int,
    pub cursor: c_int,
    pub pinned_cta: Nx2Row,
    pub has_pinned_cta: c_int,
    pub pinned_focused: c_int,
    pub help_text: *const c_char,
    pub footer_lines: *const *const c_char,
    pub footer_values: *const *const c_char,
    pub footer_warn: *const c_int,
    pub footer_count: c_int,
    pub hints: *const Nx2Hint,
    pub hint_count: c_int,
}

#[repr(C)]
#[derive(Copy, Clone)]
pub struct Nx2ListFrame {
    pub title: *const c_char,
    pub subtitle: *const c_char,
    pub right_meta: *const c_char,
    pub header_icon_key: u64,
    pub banner: Nx2Banner,
    pub rows: *const Nx2Row,
    pub row_count: c_int,
    pub cursor: c_int,
    pub help_text: *const c_char,
    pub empty_text: *const c_char,
    pub hints: *const Nx2Hint,
    pub hint_count: c_int,
}

#[repr(C)]
#[derive(Copy, Clone)]
pub struct Nx2TransferFrame {
    pub address: *const c_char,
    pub port: c_int,
    pub net_status: *const c_char,
    pub net_busy: c_int,
    pub net_done: u64,
    pub net_total: u64,
    pub net_speed_bps: f32,
    pub net_files: u32,
    pub net_bytes: u64,
    pub net_note: *const c_char,
    pub log_lines: *const *const c_char,
    pub log_count: c_int,
    pub hints: *const Nx2Hint,
    pub hint_count: c_int,
}

#[repr(C)]
#[derive(Copy, Clone)]
pub struct Nx2LogFrame {
    pub title: *const c_char,
    pub meta: *const c_char,
    pub is_warning: c_int,
    pub lines: *const *const c_char,
    /// 0 = normal, 1 = accent, 2 = warn, 3 = error, 4 = dim
    pub line_tones: *const c_int,
    pub line_count: c_int,
    pub scroll: c_int,
    pub total_lines: c_int,
    pub visible_lines: c_int,
    pub footer_left: *const c_char,
    pub footer_right: *const c_char,
    pub hints: *const Nx2Hint,
    pub hint_count: c_int,
}

#[repr(C)]
#[derive(Copy, Clone)]
pub struct Nx2ProgressFrame {
    pub title: *const c_char,
    pub subtitle: *const c_char,
    pub header_icon_key: u64,
    pub stage: *const c_char,
    pub detail: *const c_char,
    pub path_text: *const c_char,
    /// < 0 draws an indeterminate rotating arc spinner
    pub fraction: f32,
    pub seconds: f32,
    pub hints: *const Nx2Hint,
    pub hint_count: c_int,
}

#[repr(C)]
#[derive(Copy, Clone)]
pub struct Nx2AppearanceItem {
    pub name: *const c_char,
    pub sub: *const c_char,
    pub description: *const c_char,
    pub error: *const c_char,
    pub badge: *const c_char,
    pub is_active: c_int,
    pub layout_id: c_int,
    pub swatch_bg: u32,
    pub swatch_card: u32,
    pub swatch_accent: u32,
    pub swatch_text: u32,
    pub spec1: *const c_char,
    pub spec2: *const c_char,
    pub spec3: *const c_char,
    pub spec4: *const c_char,
}

#[repr(C)]
#[derive(Copy, Clone)]
pub struct Nx2AppearanceFrame {
    /// 0 = Layouts, 1 = Themes
    pub active_tab: c_int,
    pub active_layout: c_int,
    pub preview_layout: c_int,
    pub is_light: c_int,
    pub items: *const Nx2AppearanceItem,
    pub item_count: c_int,
    pub cursor: c_int,
    pub hints: *const Nx2Hint,
    pub hint_count: c_int,
}

/// Safely decodes a possibly-null C string pointer to `&str`.
///
/// # Safety
/// If non-null, `ptr` must point to a valid NUL-terminated buffer readable for this call.
pub unsafe fn cstr<'a>(ptr: *const c_char) -> &'a str {
    if ptr.is_null() {
        return "";
    }
    let mut len = 0usize;
    while *ptr.add(len) != 0 && len < 4096 {
        len += 1;
    }
    let bytes = core::slice::from_raw_parts(ptr as *const u8, len);
    core::str::from_utf8(bytes).unwrap_or("")
}

pub fn copy_action(dst: &mut [u8; 32], src: &str) {
    dst.fill(0);
    let b = src.as_bytes();
    let n = b.len().min(31);
    dst[..n].copy_from_slice(&b[..n]);
}
