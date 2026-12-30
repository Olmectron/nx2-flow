//! CocoonFE-inspired Modern GPU UI builder for `nx2-flow`.
//!
//! Logical canvas is **1600x900** (exact 16:9), rendered onto native **1920x1080** by `nx2flow-gl`
//! (`dpi = 1.2x` glyph oversampling for razor-sharp typography on both handheld and TV).
//! Emits hit-test rects in **1280x720** virtual space for Touch & Joy-Con 2 Mouse.

use alloc::format;
use alloc::string::String;
use alloc::vec::Vec;
use core::ffi::{c_char, c_int};

use nx2flow_gl::core::draw::{DrawCmd, DrawList, GradientDir, Rect, TextAlign, TextureId};
use nx2flow_gl::core::font::{FontAtlas, FontWeight};
use nx2flow_gl::core::logo_glyphs::{SWITCH1, SWITCH2};
use nx2flow_gl::core::tokens::Color;

use crate::ffi_types::*;
use crate::tex_cache::{TextureCache, FALLBACK_SLOT};
use crate::Nx2MtpStatus;

pub const CANVAS_W: f32 = 1600.0;
pub const CANVAS_H: f32 = 900.0;
const HIT_SCALE: f32 = 1280.0 / 1600.0;
const PTR_SCALE: f32 = 1600.0 / 1280.0;

const MARGIN_X: f32 = 36.0;
const TOP_Y: f32 = 18.0;
const TOP_H: f32 = 40.0;
const CONTENT_Y: f32 = 74.0;
const CONTENT_H: f32 = 752.0; // ends at 826.0
const BOTTOM_Y: f32 = 842.0;
const BOTTOM_H: f32 = 40.0;
const CARD_RAD: f32 = 22.0;

#[derive(Copy, Clone)]
pub struct Palette {
    bg: Color,
    bg_bottom: Color,
    card: Color,
    card_soft: Color,
    raised: Color,
    pill: Color,
    border: Color,
    sep: Color,
    text: Color,
    text_dim: Color,
    text_faint: Color,
    accent: Color,
    accent_on: Color,
    accent_soft: Color,
    sw2: Color,
    sw1: Color,
    indigo: Color,
    amber: Color,
    ready: Color,
    warn: Color,
    warn_bg: Color,
    error: Color,
    error_bg: Color,
    info_bg: Color,
    shadow: Color,
}

impl Palette {
    fn for_theme(light: bool) -> Self {
        if light {
            Self {
                bg: Color::rgb(0xEC, 0xEF, 0xF4),
                bg_bottom: Color::rgb(0xE1, 0xE6, 0xEE),
                card: Color::rgb(0xFF, 0xFF, 0xFF),
                card_soft: Color::rgba_u8(0xFF, 0xFF, 0xFF, 0xDE),
                raised: Color::rgb(0xF1, 0xF4, 0xF8),
                pill: Color::rgba_u8(0xE4, 0xE9, 0xF1, 0xF2),
                border: Color::rgba_u8(0x14, 0x1A, 0x24, 0x18),
                sep: Color::rgba_u8(0x14, 0x1A, 0x24, 0x14),
                text: Color::rgb(0x16, 0x1A, 0x22),
                text_dim: Color::rgb(0x52, 0x5C, 0x6D),
                text_faint: Color::rgb(0x7C, 0x86, 0x96),
                accent: Color::rgb(0x0E, 0xB8, 0x81),
                accent_on: Color::rgb(0xFF, 0xFF, 0xFF),
                accent_soft: Color::rgba_u8(0x0E, 0xB8, 0x81, 0x24),
                sw2: Color::rgb(0xD9, 0x1E, 0x36),
                sw1: Color::rgb(0x3B, 0x67, 0xD9),
                indigo: Color::rgb(0x4F, 0x6E, 0xEC),
                amber: Color::rgb(0xE0, 0x8B, 0x17),
                ready: Color::rgb(0x12, 0xA8, 0x62),
                warn: Color::rgb(0x9E, 0x61, 0x00),
                warn_bg: Color::rgba_u8(0xFF, 0xEE, 0xC4, 0xF2),
                error: Color::rgb(0xC9, 0x33, 0x33),
                error_bg: Color::rgba_u8(0xFF, 0xDE, 0xDE, 0xF2),
                info_bg: Color::rgba_u8(0xDF, 0xEE, 0xFF, 0xF2),
                shadow: Color::rgba_u8(0x0F, 0x17, 0x2A, 0x14),
            }
        } else {
            Self {
                bg: Color::rgb(0x11, 0x13, 0x17),
                bg_bottom: Color::rgb(0x0B, 0x0D, 0x10),
                card: Color::rgb(0x1B, 0x1E, 0x24),
                card_soft: Color::rgba_u8(0x1E, 0x22, 0x2A, 0xEB),
                raised: Color::rgb(0x25, 0x2A, 0x33),
                pill: Color::rgba_u8(0x24, 0x29, 0x33, 0xEC),
                border: Color::rgba_u8(0xFF, 0xFF, 0xFF, 0x1A),
                sep: Color::rgba_u8(0xFF, 0xFF, 0xFF, 0x14),
                text: Color::rgba_u8(0xFF, 0xFF, 0xFF, 0xF2),
                text_dim: Color::rgb(0x9A, 0xA3, 0xB2),
                text_faint: Color::rgb(0x6B, 0x74, 0x84),
                accent: Color::rgb(0x2C, 0xE5, 0xA7),
                accent_on: Color::rgb(0x0C, 0x16, 0x13),
                accent_soft: Color::rgba_u8(0x2C, 0xE5, 0xA7, 0x26),
                sw2: Color::rgb(0xFF, 0x3B, 0x4E),
                sw1: Color::rgb(0x7A, 0xA2, 0xFF),
                indigo: Color::rgb(0x6C, 0x8C, 0xFF),
                amber: Color::rgb(0xFF, 0xB8, 0x4D),
                ready: Color::rgb(0x2C, 0xE5, 0xA7),
                warn: Color::rgb(0xFF, 0xC6, 0x4B),
                warn_bg: Color::rgba_u8(0x3B, 0x2E, 0x12, 0xF0),
                error: Color::rgb(0xFF, 0x6B, 0x6B),
                error_bg: Color::rgba_u8(0x3F, 0x1B, 0x1D, 0xF0),
                info_bg: Color::rgba_u8(0x18, 0x28, 0x3E, 0xF0),
                shadow: Color::rgba_u8(0x00, 0x00, 0x00, 0x42),
            }
        }
    }

    fn tone_color(&self, tone: c_int) -> Color {
        match tone {
            1 => self.sw2,
            2 => self.sw1,
            3 => self.indigo,
            4 => self.amber,
            5 => Color::rgb(0xF2, 0xB5, 0x3A),
            _ => self.text_dim,
        }
    }

    pub fn with_accent(mut self, rgb: u32, light: bool, has_backdrop: bool) -> Self {
        if rgb != 0 {
            let r = ((rgb >> 16) & 0xFF) as f32 / 255.0;
            let g = ((rgb >> 8) & 0xFF) as f32 / 255.0;
            let b = (rgb & 0xFF) as f32 / 255.0;
            let (h, s, v) = rgb_to_hsv(r, g, b);
            let (cs, cv) = if light {
                (s.clamp(0.62, 0.88), v.clamp(0.44, 0.68))
            } else {
                (s.clamp(0.58, 0.88), v.clamp(0.78, 0.96))
            };
            let (nr, ng, nb) = hsv_to_rgb(h, cs, cv);
            let accent = Color::rgb(
                ((nr * 255.0 + 0.5) as i32).clamp(0, 255) as u8,
                ((ng * 255.0 + 0.5) as i32).clamp(0, 255) as u8,
                ((nb * 255.0 + 0.5) as i32).clamp(0, 255) as u8,
            );
            let luma = 0.299 * nr + 0.587 * ng + 0.114 * nb;
            self.accent = accent;
            self.accent_on = if luma > 0.56 {
                Color::rgb(0x0C, 0x12, 0x16)
            } else {
                Color::rgb(0xFF, 0xFF, 0xFF)
            };
            self.accent_soft = accent.with_alpha(if light { 0.18 } else { 0.24 });
        }
        if has_backdrop {
            if light {
                self.card = Color::rgba_u8(0xFF, 0xFF, 0xFF, 0xE0);
                self.card_soft = Color::rgba_u8(0xFF, 0xFF, 0xFF, 0xD4);
            } else {
                self.card = Color::rgba_u8(0x17, 0x1A, 0x21, 0xDC);
                self.card_soft = Color::rgba_u8(0x17, 0x1A, 0x21, 0xCC);
            }
        }
        self
    }
}

fn rgb_to_hsv(r: f32, g: f32, b: f32) -> (f32, f32, f32) {
    let mx = r.max(g).max(b);
    let mn = r.min(g).min(b);
    let d = mx - mn;
    let s = if mx > 0.0001 { d / mx } else { 0.0 };
    let h = if d <= 0.0001 {
        0.0
    } else if (mx - r).abs() <= 0.0001 {
        let mut t = (g - b) / d;
        if t < 0.0 { t += 6.0; }
        t * 60.0
    } else if (mx - g).abs() <= 0.0001 {
        ((b - r) / d + 2.0) * 60.0
    } else {
        ((r - g) / d + 4.0) * 60.0
    };
    (h, s, mx)
}

fn hsv_to_rgb(h: f32, s: f32, v: f32) -> (f32, f32, f32) {
    let h_mod = ((h % 360.0) + 360.0) % 360.0;
    let c = v * s;
    let hh = h_mod / 60.0;
    let x = c * (1.0 - ((hh % 2.0) - 1.0).abs());
    let (r1, g1, b1) = match hh as i32 {
        0 => (c, x, 0.0),
        1 => (x, c, 0.0),
        2 => (0.0, c, x),
        3 => (0.0, x, c),
        4 => (x, 0.0, c),
        _ => (c, 0.0, x),
    };
    let m = v - c;
    (r1 + m, g1 + m, b1 + m)
}

#[derive(Copy, Clone, Debug)]
pub struct SysStatus {
    pub battery_pct: i32,
    pub charging: bool,
    pub clock: [u8; 8],
}

impl Default for SysStatus {
    fn default() -> Self {
        Self {
            battery_pct: -1,
            charging: false,
            clock: [0; 8],
        }
    }
}

impl SysStatus {
    fn clock_str(&self) -> &str {
        let len = self.clock.iter().position(|&b| b == 0).unwrap_or(self.clock.len());
        core::str::from_utf8(&self.clock[..len]).unwrap_or("")
    }
}

pub struct UiCtx<'a> {
    pub dl: &'a mut DrawList,
    pub fonts: &'a mut FontAtlas,
    pub cache: &'a TextureCache,
    pub hits: &'a mut Vec<Nx2HitOut>,
    pub pal: Palette,
    pub theme: &'a Nx2Theme,
    pub sys: SysStatus,
    pub mtp: Nx2MtpStatus,
}

impl<'a> UiCtx<'a> {
    pub fn new(
        dl: &'a mut DrawList,
        fonts: &'a mut FontAtlas,
        cache: &'a TextureCache,
        hits: &'a mut Vec<Nx2HitOut>,
        theme: &'a Nx2Theme,
        sys: SysStatus,
        mtp: Nx2MtpStatus,
    ) -> Self {
        dl.clear(CANVAS_W, CANVAS_H);
        hits.clear();
        let pal = Palette::for_theme(theme.light != 0);
        Self {
            dl,
            fonts,
            cache,
            hits,
            pal,
            theme,
            sys,
            mtp,
        }
    }

    fn tex_id(&self, key: u64) -> Option<TextureId> {
        self.cache.peek(key).map(|slot| TextureId(slot as u32))
    }

    fn push_hit_shelf(&mut self, r: Rect, place: i32, slot: i32) {
        self.hits.push(Nx2HitOut {
            x0: r.x * HIT_SCALE,
            y0: r.y * HIT_SCALE,
            x1: (r.x + r.w) * HIT_SCALE,
            y1: (r.y + r.h) * HIT_SCALE,
            kind: 0,
            index: place,
            cursor: slot,
            key: 0,
            action: [0; 32],
        });
    }

    fn push_hit_action(&mut self, r: Rect, action: &str) {
        let mut h = Nx2HitOut {
            x0: r.x * HIT_SCALE,
            y0: r.y * HIT_SCALE,
            x1: (r.x + r.w) * HIT_SCALE,
            y1: (r.y + r.h) * HIT_SCALE,
            kind: 1,
            index: -1,
            cursor: -1,
            key: 0,
            action: [0; 32],
        };
        copy_action(&mut h.action, action);
        self.hits.push(h);
    }

    fn push_hit_row(&mut self, r: Rect, index: i32, cursor: i32) {
        self.hits.push(Nx2HitOut {
            x0: r.x * HIT_SCALE,
            y0: r.y * HIT_SCALE,
            x1: (r.x + r.w) * HIT_SCALE,
            y1: (r.y + r.h) * HIT_SCALE,
            kind: 2,
            index,
            cursor,
            key: 0,
            action: [0; 32],
        });
    }

    fn push_hit_ask(&mut self, r: Rect, key: char) {
        self.hits.push(Nx2HitOut {
            x0: r.x * HIT_SCALE,
            y0: r.y * HIT_SCALE,
            x1: (r.x + r.w) * HIT_SCALE,
            y1: (r.y + r.h) * HIT_SCALE,
            kind: 3,
            index: -1,
            cursor: -1,
            key: key as c_char,
            action: [0; 32],
        });
    }

    fn draw_bg(&mut self) {
        self.dl.gradient(
            Rect::new(0.0, 0.0, CANVAS_W, CANVAS_H),
            0.0,
            self.pal.bg,
            self.pal.bg_bottom,
            GradientDir::Vertical,
        );
        self.dl.gradient(
            Rect::new(0.0, 0.0, CANVAS_W, 320.0),
            0.0,
            self.pal.accent.with_alpha(if self.theme.light != 0 { 0.06 } else { 0.05 }),
            Color::rgba_u8(0, 0, 0, 0),
            GradientDir::Vertical,
        );
    }

    fn draw_bg_with_backdrop(&mut self, hero_tex_key: u64, fallback_icon_key: u64) {
        let light = self.theme.light != 0;
        let hero_tex = self.tex_id(hero_tex_key);
        let icon_tex = if hero_tex.is_none() { self.tex_id(fallback_icon_key) } else { None };

        self.dl.gradient(
            Rect::new(0.0, 0.0, CANVAS_W, CANVAS_H),
            0.0,
            self.pal.bg,
            self.pal.bg_bottom,
            GradientDir::Vertical,
        );

        if let Some(htex) = hero_tex {
            self.dl.cmds.push(DrawCmd::BlurredBackdrop {
                texture: htex,
                rect: Rect::new(0.0, 0.0, CANVAS_W, CANVAS_H),
                blur_amount: 1.0,
                darken: if light { 0.12 } else { 0.30 },
                opacity: if light { 0.36 } else { 0.64 },
            });
            self.dl.gradient(
                Rect::new(0.0, 0.0, CANVAS_W, CANVAS_H * 0.55),
                0.0,
                self.pal.bg.with_alpha(0.32),
                self.pal.bg.with_alpha(0.18),
                GradientDir::Vertical,
            );
            self.dl.gradient(
                Rect::new(0.0, CANVAS_H * 0.55, CANVAS_W, CANVAS_H * 0.45),
                0.0,
                self.pal.bg.with_alpha(0.18),
                self.pal.bg_bottom.with_alpha(0.62),
                GradientDir::Vertical,
            );
            self.dl.gradient(
                Rect::new(0.0, 0.0, CANVAS_W, 340.0),
                0.0,
                self.pal.accent.with_alpha(if light { 0.06 } else { 0.08 }),
                Color::rgba_u8(0, 0, 0, 0),
                GradientDir::Vertical,
            );
        } else if let Some(itex) = icon_tex {
            self.dl.cmds.push(DrawCmd::BlurredBackdrop {
                texture: itex,
                rect: Rect::new(0.0, 0.0, CANVAS_W, CANVAS_H),
                blur_amount: 1.0,
                darken: if light { 0.20 } else { 0.44 },
                opacity: if light { 0.20 } else { 0.34 },
            });
            self.dl.gradient(
                Rect::new(0.0, 0.0, CANVAS_W, CANVAS_H),
                0.0,
                self.pal.bg.with_alpha(0.32),
                self.pal.bg_bottom.with_alpha(0.62),
                GradientDir::Vertical,
            );
            self.dl.gradient(
                Rect::new(0.0, 0.0, CANVAS_W, 340.0),
                0.0,
                self.pal.accent.with_alpha(if light { 0.06 } else { 0.08 }),
                Color::rgba_u8(0, 0, 0, 0),
                GradientDir::Vertical,
            );
        } else {
            self.dl.gradient(
                Rect::new(0.0, 0.0, CANVAS_W, 320.0),
                0.0,
                self.pal.accent.with_alpha(if light { 0.06 } else { 0.05 }),
                Color::rgba_u8(0, 0, 0, 0),
                GradientDir::Vertical,
            );
        }
    }

    fn draw_card(&mut self, r: Rect, radius: f32) {
        self.dl.rect(Rect::new(r.x, r.y + 5.0, r.w, r.h), radius, self.pal.shadow);
        self.dl.stroked_rect(r, radius, self.pal.card, self.pal.border, 1.25);
    }

    fn draw_tag_pill(&mut self, x: f32, y: f32, h: f32, text: &str, bg: Color, fg: Color) -> f32 {
        let tw = self.fonts.measure_line(text, 14.5, 0.2, FontWeight::ExtraBold);
        let w = tw + 24.0;
        let r = Rect::new(x, y, w, h);
        self.dl.rect(r, h * 0.5, bg);
        let ty = self.fonts.center_y_in(y, h, 14.5, FontWeight::ExtraBold);
        self.dl.text_weighted(text, x, ty, 14.5, 0.2, FontWeight::ExtraBold, fg, w, 1, TextAlign::Center);
        w
    }

    fn measure_shoulder_cap(&mut self, key: &str) -> f32 {
        self.fonts.measure_line(key, 13.5, 0.0, FontWeight::ExtraBold) + 20.0
    }

    fn draw_shoulder_cap(&mut self, x: f32, bar_y: f32, bar_h: f32, key: &str) -> (f32, Rect) {
        let w = self.measure_shoulder_cap(key);
        let h = 28.0;
        let r = Rect::new(x, bar_y + (bar_h - h) * 0.5, w, h);
        self.dl.stroked_rect(r, h * 0.5, self.pal.pill, self.pal.border, 1.0);
        let ty = self.fonts.center_y_in(r.y, r.h, 13.5, FontWeight::ExtraBold);
        self.dl.text_weighted(key, r.x, ty, 13.5, 0.0, FontWeight::ExtraBold, self.pal.text_dim, r.w, 1, TextAlign::Center);
        (w, r)
    }

    fn measure_key_pill(&mut self, key: &str, label: &str) -> f32 {
        if label.is_empty() {
            return if key.is_empty() {
                0.0
            } else {
                self.fonts.measure_line(key, 13.5, 0.0, FontWeight::ExtraBold) + 18.0 + 16.0
            };
        }
        let kw = if key.is_empty() {
            0.0
        } else {
            self.fonts.measure_line(key, 13.5, 0.0, FontWeight::ExtraBold) + 18.0 + 8.0
        };
        let lw = self.fonts.measure_line(label, 15.5, 0.0, FontWeight::SemiBold);
        let pl = if key.is_empty() { 16.0 } else { 8.0 };
        pl + kw + lw + 16.0
    }

    fn draw_key_pill(&mut self, x: f32, y: f32, h: f32, key: &str, label: &str, primary: bool) -> (f32, Rect) {
        let w = self.measure_key_pill(key, label);
        let r = Rect::new(x, y, w, h);
        if primary {
            self.dl.rect(r, h * 0.5, self.pal.accent);
        } else {
            self.dl.stroked_rect(r, h * 0.5, self.pal.pill, self.pal.border, 1.0);
        }
        let mut tx = x + if key.is_empty() { 16.0 } else { 8.0 };
        if !key.is_empty() {
            let kw = self.fonts.measure_line(key, 13.5, 0.0, FontWeight::ExtraBold) + 18.0;
            let kr = Rect::new(tx, y + (h - 24.0) * 0.5, kw, 24.0);
            let kbg = if primary {
                self.pal.accent_on.with_alpha(0.18)
            } else {
                self.pal.text.with_alpha(0.13)
            };
            let kfg = if primary { self.pal.accent_on } else { self.pal.text };
            self.dl.rect(kr, 12.0, kbg);
            let ky = self.fonts.center_y_in(kr.y, kr.h, 13.5, FontWeight::ExtraBold);
            self.dl.text_weighted(key, kr.x, ky, 13.5, 0.0, FontWeight::ExtraBold, kfg, kr.w, 1, TextAlign::Center);
            tx += kw + 8.0;
        }
        if !label.is_empty() {
            let fg = if primary { self.pal.accent_on } else { self.pal.text };
            let ty = self.fonts.center_y_in(y, h, 15.5, FontWeight::SemiBold);
            self.dl.text_weighted(label, tx, ty, 15.5, 0.0, FontWeight::SemiBold, fg, 0.0, 1, TextAlign::Left);
        }
        (w, r)
    }

    fn draw_hint_bar(&mut self, hints: &[Nx2Hint]) {
        if hints.is_empty() || self.theme.show_labels == 0 {
            return;
        }
        let h = BOTTOM_H;
        let y = BOTTOM_Y;
        let mut total = 0.0;
        for (i, hi) in hints.iter().enumerate() {
            total += self.measure_key_pill(unsafe { cstr(hi.key) }, unsafe { cstr(hi.label) });
            if i + 1 < hints.len() {
                total += 10.0;
            }
        }
        let mut x = ((CANVAS_W - total) * 0.5).max(MARGIN_X);
        for hi in hints {
            let (w, _) = self.draw_key_pill(x, y, h, unsafe { cstr(hi.key) }, unsafe { cstr(hi.label) }, hi.primary != 0);
            x += w + 10.0;
            if x > CANVAS_W - MARGIN_X - 8.0 {
                break;
            }
        }
    }

    fn draw_toggle_switch(&mut self, r: Rect, on: bool, focused: bool) {
        let track_col = if on {
            if focused { self.pal.accent_on.with_alpha(0.32) } else { self.pal.accent }
        } else if focused {
            self.pal.accent_on.with_alpha(0.18)
        } else {
            self.pal.text.with_alpha(0.18)
        };
        let thumb_col = if focused {
            self.pal.accent_on
        } else if on {
            Color::rgb(0xFF, 0xFF, 0xFF)
        } else {
            self.pal.text_dim
        };
        self.dl.rect(r, r.h * 0.5, track_col);
        let pad = 4.0;
        let d = r.h - pad * 2.0;
        let tx = if on { r.right() - pad - d } else { r.x + pad };
        self.dl.rect(Rect::new(tx, r.y + pad, d, d), d * 0.5, thumb_col);
    }

    fn draw_top_status_pill(&mut self, right_x: f32, y: f32, h: f32) -> f32 {
        let mtp_live = self.mtp.active != 0 && self.mtp.state >= 2 && self.mtp.state <= 4;
        let src_lbl = unsafe { cstr(self.theme.source_label) };
        let clk = self.sys.clock_str();
        let mut sys_str = String::new();
        if self.sys.battery_pct >= 0 {
            sys_str.push_str(&format!("{}{}%", if self.sys.charging { "+" } else { "" }, self.sys.battery_pct));
        }
        if !clk.is_empty() {
            if !sys_str.is_empty() {
                sys_str.push_str("  ");
            }
            sys_str.push_str(clk);
        }

        let mtp_w = if mtp_live {
            self.fonts.measure_line("MTP", 14.0, 0.2, FontWeight::ExtraBold) + 28.0
        } else {
            0.0
        };
        let src_w = if !src_lbl.is_empty() {
            self.fonts.measure_line(src_lbl, 14.5, 0.0, FontWeight::SemiBold) + 28.0
        } else {
            0.0
        };
        let sys_w = if !sys_str.is_empty() {
            self.fonts.measure_line(&sys_str, 15.0, 0.0, FontWeight::SemiBold) + 12.0
        } else {
            0.0
        };
        let w = (mtp_w + src_w + sys_w + 24.0).max(96.0);
        let r = Rect::new(right_x - w, y, w, h);
        self.dl.stroked_rect(r, h * 0.5, self.pal.card_soft, self.pal.border, 1.0);

        let mut cx = r.x + 16.0;
        if mtp_live {
            self.dl.rect(Rect::new(cx, y + (h - 9.0) * 0.5, 9.0, 9.0), 4.5, self.pal.ready);
            let ty = self.fonts.center_y_in(y, h, 14.0, FontWeight::ExtraBold);
            self.dl.text_weighted("MTP", cx + 14.0, ty, 14.0, 0.2, FontWeight::ExtraBold, self.pal.ready, 0.0, 1, TextAlign::Left);
            cx += mtp_w;
        }
        if !src_lbl.is_empty() {
            let sdot = match self.theme.source_kind {
                1 => Color::rgb(0x4A, 0xA8, 0xFF),
                2 => self.pal.indigo,
                _ => self.pal.accent,
            };
            self.dl.rect(Rect::new(cx, y + (h - 8.0) * 0.5, 8.0, 8.0), 4.0, sdot);
            let ty = self.fonts.center_y_in(y, h, 14.5, FontWeight::SemiBold);
            self.dl.text_weighted(src_lbl, cx + 13.0, ty, 14.5, 0.0, FontWeight::SemiBold, self.pal.text_dim, 0.0, 1, TextAlign::Left);
            cx += src_w;
        }
        if !sys_str.is_empty() {
            let ty = self.fonts.center_y_in(y, h, 15.0, FontWeight::SemiBold);
            self.dl.text_weighted(&sys_str, cx, ty, 15.0, 0.0, FontWeight::SemiBold, self.pal.text, 0.0, 1, TextAlign::Left);
        }
        w
    }

    fn platform_label(badge: &str, verbose: bool) -> String {
        match badge {
            "NS2" => {
                if verbose { String::from("Switch 2") } else { format!("{}", SWITCH2) }
            }
            "NS2 ENH" => {
                if verbose { String::from("Switch 2 Enhanced") } else { format!("{}  ENH", SWITCH2) }
            }
            "NS1" => {
                if verbose { String::from("Switch") } else { format!("{}", SWITCH1) }
            }
            "NS1 32B" => {
                if verbose { String::from("Switch 32-bit") } else { format!("{}  32-bit", SWITCH1) }
            }
            "NRO" => String::from("Homebrew"),
            "INSTALLED" => String::from("Console"),
            "PLUGIN" => String::from("Plugin"),
            "FOLDER" => String::from("Folder"),
            other => String::from(other),
        }
    }

    fn draw_launch_badge(&mut self, r: Rect, lmode: &str, compact: bool) -> Option<Rect> {
        let is_layered = lmode == "LayeredFS";
        let is_loader = lmode == "Game Loader";
        if !is_layered && !is_loader {
            return None;
        }
        let sz = if compact { 22.0 } else { 26.0 };
        let pad = if compact { 7.0 } else { 9.0 };
        let br = Rect::new(r.right() - pad - sz, r.y + pad, sz, sz);
        self.dl.stroked_rect(
            br,
            sz * 0.34,
            Color::rgba_u8(0x0B, 0x0D, 0x12, 0xCC),
            Color::rgba_u8(0xFF, 0xFF, 0xFF, 0x26),
            1.0,
        );
        if is_layered {
            // Minimal 3-bar stacked-layers icon for LayeredFS
            let bw = sz * 0.56;
            let bh = 2.6;
            let gap = if compact { 2.4 } else { 3.0 };
            let total_h = bh * 3.0 + gap * 2.0;
            let bx = br.x + (sz - bw) * 0.5;
            let by0 = br.y + (sz - total_h) * 0.5;
            self.dl.rect(Rect::new(bx, by0, bw, bh), bh * 0.5, Color::rgba_u8(0xFF, 0xFF, 0xFF, 0xFF));
            self.dl.rect(Rect::new(bx, by0 + bh + gap, bw, bh), bh * 0.5, self.pal.accent);
            self.dl.rect(Rect::new(bx, by0 + (bh + gap) * 2.0, bw, bh), bh * 0.5, Color::rgba_u8(0xFF, 0xFF, 0xFF, 0x99));
        } else {
            // Minimal vertical game card / cartridge silhouette for Game Loader
            let cw = sz * 0.44;
            let ch = sz * 0.54;
            let cx = br.x + (sz - cw) * 0.5;
            let cy = br.y + (sz - ch) * 0.5;
            self.dl.rect(Rect::new(cx, cy, cw, ch), 2.5, Color::rgba_u8(0xFF, 0xFF, 0xFF, 0xF0));
            let lx = cx + cw * 0.16;
            let ly = cy + ch * 0.16;
            let lw = cw * 0.68;
            let lh = ch * 0.46;
            self.dl.rect(Rect::new(lx, ly, lw, lh), 1.2, Color::rgba_u8(0x0B, 0x0D, 0x12, 0xB8));
            let pin_h = (ch * 0.15).max(1.8);
            self.dl.rect(Rect::new(cx + cw * 0.18, cy + ch - pin_h - ch * 0.10, cw * 0.64, pin_h), pin_h * 0.5, self.pal.accent);
        }
        Some(br)
    }

    fn draw_tile(&mut self, item: &Nx2ShelfItem, r: Rect, rad: f32, focused: bool, compact: bool) {
        self.dl.rect(Rect::new(r.x, r.y + 4.0, r.w, r.h), rad, self.pal.shadow);

        if item.is_folder != 0 {
            let fr = ((item.folder_rgb >> 16) & 0xFF) as u8;
            let fg = ((item.folder_rgb >> 8) & 0xFF) as u8;
            let fb = (item.folder_rgb & 0xFF) as u8;
            let top = Color::rgb(fr, fg, fb);
            let bot = Color::rgb((fr as f32 * 0.62) as u8, (fg as f32 * 0.62) as u8, (fb as f32 * 0.62) as u8);
            self.dl.rect(Rect::new(r.x + 12.0, r.y - 8.0, r.w * 0.42, 18.0), 7.0, top);
            self.dl.gradient(r, rad, top, bot, GradientDir::Vertical);
            let title = unsafe { cstr(item.title) };
            let fsz = if compact { 16.0 } else { 20.0 };
            let ty = self.fonts.center_y_in(r.y + 12.0, r.h - 24.0, fsz, FontWeight::ExtraBold);
            self.dl.text_weighted(title, r.x + 12.0, ty, fsz, -0.2, FontWeight::ExtraBold, Color::rgb(255, 255, 255), r.w - 24.0, 2, TextAlign::Center);
        } else if let Some(tex) = self.tex_id(item.tex_key) {
            self.dl.image_flat(tex, r, rad, 1.0, if focused { 1.06 } else { 0.96 }, if focused { 0.03 } else { -0.02 });
        } else {
            let title = unsafe { cstr(item.title) };
            let hash = title.bytes().fold(2166136261u32, |h, b| (h ^ b as u32).wrapping_mul(16777619));
            let c1 = Color::rgb(
                (0x28 + (hash & 0x3A)) as u8,
                (0x2B + ((hash >> 8) & 0x3A)) as u8,
                (0x3A + ((hash >> 16) & 0x44)) as u8,
            );
            let c2 = Color::rgb(0x16, 0x19, 0x20);
            self.dl.gradient(r, rad, c1, c2, GradientDir::DiagonalTopLeftToBottomRight);
            let ch = title.chars().next().unwrap_or('?');
            let mut ib = [0u8; 4];
            let is = ch.encode_utf8(&mut ib);
            let fsz = if compact { 44.0 } else { 62.0 };
            let iy = self.fonts.center_y_in(r.y, r.h * 0.72, fsz, FontWeight::ExtraBold);
            self.dl.text_weighted(is, r.x, iy, fsz, 0.0, FontWeight::ExtraBold, Color::rgba_u8(255, 255, 255, 115), r.w, 1, TextAlign::Center);
            if !compact {
                self.dl.text_weighted(title, r.x + 12.0, r.bottom() - 44.0, 14.0, 0.0, FontWeight::SemiBold, Color::rgba_u8(255, 255, 255, 215), r.w - 24.0, 2, TextAlign::Center);
            }
        }

        // Focused icon: minimal top-right launch-mode icon (Game Loader / LayeredFS) + optional error badge
        if focused && item.is_folder == 0 {
            let err_s = unsafe { cstr(item.error) };
            let lmode = unsafe { cstr(item.launch_mode) };
            let badge_r = self.draw_launch_badge(r, lmode, compact);
            if !err_s.is_empty() {
                let pad = if compact { 7.0 } else { 9.0 };
                let es = if compact { 20.0 } else { 24.0 };
                let ex = if let Some(br) = badge_r { br.x - 5.0 - es } else { r.right() - pad - es };
                let er = Rect::new(ex, r.y + pad, es, es);
                self.dl.rect(er, es * 0.5, self.pal.error);
                let efs = if compact { 12.0 } else { 14.0 };
                let ey = self.fonts.center_y_in(er.y, er.h, efs, FontWeight::ExtraBold);
                self.dl.text_weighted("!", er.x, ey, efs, 0.0, FontWeight::ExtraBold, Color::rgb(255, 255, 255), er.w, 1, TextAlign::Center);
            }
        }

        if focused {
            // Soft Cocoon Mint outer glow + crisp 4px ring
            self.dl.stroked_rect(
                Rect::new(r.x - 8.0, r.y - 8.0, r.w + 16.0, r.h + 16.0),
                rad + 8.0,
                Color::rgba_u8(0, 0, 0, 0),
                self.pal.accent.with_alpha(0.30),
                6.0,
            );
            self.dl.stroked_rect(
                Rect::new(r.x - 4.0, r.y - 4.0, r.w + 8.0, r.h + 8.0),
                rad + 4.0,
                Color::rgba_u8(0, 0, 0, 0),
                self.pal.accent,
                4.0,
            );
        } else {
            self.dl.stroked_rect(r, rad, Color::rgba_u8(0, 0, 0, 0), self.pal.border, 1.25);
        }
    }

    fn layout_name(mode: c_int) -> &'static str {
        match mode {
            1 => "Compact",
            2 => "Docket",
            3 => "Cover Flow",
            4 => "List Detail",
            _ => "Grid",
        }
    }

    fn draw_facts_table(&mut self, art_r: Rect, sel: &Nx2ShelfItem, row_step: f32) {
        let badge = unsafe { cstr(sel.badge) };
        let lmode = unsafe { cstr(sel.launch_mode) };
        let ver_s = unsafe { cstr(sel.version) };
        let sz_s = unsafe { cstr(sel.size_text) };
        let slot_s = unsafe { cstr(sel.slot_text) };
        let err_s = unsafe { cstr(sel.error) };

        self.dl.stroked_rect(art_r, 18.0, self.pal.raised.with_alpha(0.75), self.pal.border, 1.0);
        self.dl.text_weighted("DETAILS", art_r.x + 22.0, art_r.y + 18.0, 12.5, 0.6, FontWeight::ExtraBold, self.pal.text_faint, art_r.w - 44.0, 1, TextAlign::Left);
        let plat_lbl = Self::platform_label(badge, true);
        let facts: [(&str, &str); 6] = [
            ("Platform", if plat_lbl.is_empty() { "-" } else { plat_lbl.as_str() }),
            ("Launch", if lmode.is_empty() { "-" } else { lmode }),
            ("Version", if ver_s.is_empty() { "-" } else { ver_s }),
            ("Size", if sz_s.is_empty() { "-" } else { sz_s }),
            ("Save slot", if slot_s.is_empty() { "Default" } else { slot_s }),
            ("Status", if !err_s.is_empty() { "Check File" } else { "Ready" }),
        ];
        let mut fy = art_r.y + 46.0;
        let lbl_w = (art_r.w * 0.34).min(140.0);
        for (i, (k, v)) in facts.iter().enumerate() {
            if fy + 22.0 > art_r.bottom() - 10.0 {
                break;
            }
            if i > 0 {
                self.dl.rect(Rect::new(art_r.x + 22.0, fy - 7.0, art_r.w - 44.0, 1.0), 0.0, self.pal.sep);
            }
            self.dl.text_weighted(*k, art_r.x + 22.0, fy, 14.5, 0.0, FontWeight::Medium, self.pal.text_dim, lbl_w, 1, TextAlign::Left);
            let vcol = if i == 5 && !err_s.is_empty() { self.pal.error } else if i == 5 { self.pal.ready } else { self.pal.text };
            self.dl.text_weighted(*v, art_r.x + 22.0 + lbl_w, fy, 14.5, 0.0, FontWeight::SemiBold, vcol, art_r.w - 44.0 - lbl_w, 1, TextAlign::Right);
            fy += row_step;
        }
    }

    fn draw_meta_pills(&mut self, sel: &Nx2ShelfItem, start_x: f32, y: f32, max_right: f32) {
        let badge = unsafe { cstr(sel.badge) };
        let lmode = unsafe { cstr(sel.launch_mode) };
        let ver_s = unsafe { cstr(sel.version) };
        let sz_s = unsafe { cstr(sel.size_text) };
        let slot_s = unsafe { cstr(sel.slot_text) };
        let note_s = unsafe { cstr(sel.note) };
        let err_s = unsafe { cstr(sel.error) };

        let mut px = start_x;
        let ph = 32.0;
        let try_pill = |ctx: &mut Self, x: &mut f32, text: &str, bg: Color, fg: Color| {
            if text.is_empty() {
                return;
            }
            let est_w = ctx.fonts.measure_line(text, 14.5, 0.2, FontWeight::ExtraBold) + 24.0;
            if *x + est_w <= max_right {
                *x += ctx.draw_tag_pill(*x, y, ph, text, bg, fg) + 8.0;
            }
        };

        let plat_lbl = Self::platform_label(badge, false);
        if !plat_lbl.is_empty() {
            let tc = self.pal.tone_color(sel.platform_tone);
            try_pill(self, &mut px, &plat_lbl, tc.with_alpha(0.24), tc);
        }
        try_pill(self, &mut px, lmode, self.pal.raised, self.pal.text);
        try_pill(self, &mut px, ver_s, self.pal.raised, self.pal.text_dim);
        try_pill(self, &mut px, sz_s, self.pal.raised, self.pal.text_dim);
        if !err_s.is_empty() {
            try_pill(self, &mut px, "Check File", self.pal.error_bg, self.pal.error);
        } else if !slot_s.is_empty() {
            try_pill(self, &mut px, slot_s, self.pal.accent_soft, self.pal.accent);
        } else if !note_s.is_empty() {
            try_pill(self, &mut px, note_s, self.pal.raised, self.pal.text_dim);
        }
    }

    fn draw_meta_pills_centered(&mut self, sel: &Nx2ShelfItem, y: f32, max_w: f32) {
        let badge = unsafe { cstr(sel.badge) };
        let lmode = unsafe { cstr(sel.launch_mode) };
        let ver_s = unsafe { cstr(sel.version) };
        let sz_s = unsafe { cstr(sel.size_text) };
        let slot_s = unsafe { cstr(sel.slot_text) };
        let note_s = unsafe { cstr(sel.note) };
        let err_s = unsafe { cstr(sel.error) };

        let plat_lbl = Self::platform_label(badge, false);
        let mut pills: Vec<(&str, Color, Color)> = Vec::new();
        if !plat_lbl.is_empty() {
            let tc = self.pal.tone_color(sel.platform_tone);
            pills.push((&plat_lbl, tc.with_alpha(0.24), tc));
        }
        if !lmode.is_empty() { pills.push((lmode, self.pal.raised, self.pal.text)); }
        if !ver_s.is_empty() { pills.push((ver_s, self.pal.raised, self.pal.text_dim)); }
        if !sz_s.is_empty() { pills.push((sz_s, self.pal.raised, self.pal.text_dim)); }
        if !err_s.is_empty() {
            pills.push(("Check File", self.pal.error_bg, self.pal.error));
        } else if !slot_s.is_empty() {
            pills.push((slot_s, self.pal.accent_soft, self.pal.accent));
        } else if !note_s.is_empty() {
            pills.push((note_s, self.pal.raised, self.pal.text_dim));
        }

        let gap = 8.0;
        let mut fit: Vec<(&str, Color, Color, f32)> = Vec::new();
        let mut total_w = 0.0;
        for (text, bg, fg) in pills {
            let pw = self.fonts.measure_line(text, 14.5, 0.2, FontWeight::ExtraBold) + 24.0;
            let next_w = if fit.is_empty() { pw } else { total_w + gap + pw };
            if next_w <= max_w {
                fit.push((text, bg, fg, pw));
                total_w = next_w;
            }
        }
        let ph = 32.0;
        let mut px = (CANVAS_W - total_w) * 0.5;
        for (text, bg, fg, _pw) in fit {
            px += self.draw_tag_pill(px, y, ph, text, bg, fg) + gap;
        }
    }

    fn draw_meta_pills_wrap(&mut self, sel: &Nx2ShelfItem, start_x: f32, start_y: f32, max_right: f32, max_rows: usize) -> f32 {
        let badge = unsafe { cstr(sel.badge) };
        let lmode = unsafe { cstr(sel.launch_mode) };
        let ver_s = unsafe { cstr(sel.version) };
        let sz_s = unsafe { cstr(sel.size_text) };
        let slot_s = unsafe { cstr(sel.slot_text) };
        let err_s = unsafe { cstr(sel.error) };

        let tc = self.pal.tone_color(sel.platform_tone);
        let plat_lbl = Self::platform_label(badge, false);
        let mut pills: Vec<(&str, Color, Color)> = Vec::new();
        if !plat_lbl.is_empty() { pills.push((&plat_lbl, tc.with_alpha(0.24), tc)); }
        if !lmode.is_empty() { pills.push((lmode, self.pal.raised, self.pal.text)); }
        if !ver_s.is_empty() { pills.push((ver_s, self.pal.raised, self.pal.text_dim)); }
        if !sz_s.is_empty() { pills.push((sz_s, self.pal.raised, self.pal.text_dim)); }
        if !err_s.is_empty() {
            pills.push(("Check File", self.pal.error_bg, self.pal.error));
        } else if !slot_s.is_empty() {
            pills.push((slot_s, self.pal.accent_soft, self.pal.accent));
        }

        let ph = 30.0;
        let mut px = start_x;
        let mut py = start_y;
        let mut row = 1usize;
        for (text, bg, fg) in pills {
            let est_w = self.fonts.measure_line(text, 14.5, 0.2, FontWeight::ExtraBold) + 24.0;
            if px > start_x && px + est_w > max_right {
                if row >= max_rows {
                    break;
                }
                row += 1;
                px = start_x;
                py += ph + 8.0;
            }
            if px + est_w <= max_right || px == start_x {
                px += self.draw_tag_pill(px, py, ph, text, bg, fg) + 8.0;
            }
        }
        (py + ph) - start_y
    }

    fn draw_top_view_bar(&mut self, frame: &Nx2ShelfFrame, max_tabs_right: f32) {
        let y = TOP_Y;
        let h = TOP_H;
        let mut x = MARGIN_X;

        let (lkw, lr) = self.draw_shoulder_cap(x, y, h, "L");
        self.push_hit_action(lr, "modern_view_prev");
        x += lkw + 10.0;

        let vcount = frame.view_count.max(0) as usize;
        let active_vi = if vcount > 0 { (frame.active_view.max(0) as usize).min(vcount - 1) } else { 0 };
        let r_cap_w = self.measure_shoulder_cap("R") + 10.0;
        let open_group = unsafe { cstr(frame.open_group) };
        let og_reserve = if open_group.is_empty() { 0.0 } else { 180.0 };
        let tabs_limit = max_tabs_right - r_cap_w - og_reserve;

        if vcount > 0 && !frame.view_names.is_null() {
            // Compute labels & widths for all visible tabs so we can window around active_vi if crowded
            let mut labels: Vec<(&str, String, f32)> = Vec::with_capacity(vcount);
            for i in 0..vcount {
                let raw = unsafe { cstr(*frame.view_names.add(i)) };
                let disp = if i == active_vi {
                    format!("{}  ·  {}", raw, frame.total_count.max(0))
                } else {
                    String::from(raw)
                };
                let wt = if i == active_vi { FontWeight::ExtraBold } else { FontWeight::SemiBold };
                let pw = self.fonts.measure_line(&disp, 15.0, 0.0, wt) + 30.0;
                labels.push((raw, disp, pw));
            }

            let avail = (tabs_limit - x).max(120.0);
            let mut lo = active_vi;
            let mut hi = active_vi;
            let mut used = labels[active_vi].2;
            loop {
                let mut grew = false;
                if hi + 1 < vcount && used + 8.0 + labels[hi + 1].2 <= avail {
                    hi += 1;
                    used += 8.0 + labels[hi].2;
                    grew = true;
                }
                if lo > 0 && used + 8.0 + labels[lo - 1].2 <= avail {
                    lo -= 1;
                    used += 8.0 + labels[lo].2;
                    grew = true;
                }
                if !grew {
                    break;
                }
            }

            for i in lo..=hi {
                let (raw, disp, pw) = &labels[i];
                let is_active = i == active_vi;
                let tr = Rect::new(x, y, *pw, h);
                if is_active {
                    self.dl.rect(tr, h * 0.5, self.pal.accent);
                } else {
                    self.dl.stroked_rect(tr, h * 0.5, self.pal.card_soft, self.pal.border, 1.0);
                }
                let fg = if is_active { self.pal.accent_on } else { self.pal.text_dim };
                let wt = if is_active { FontWeight::ExtraBold } else { FontWeight::SemiBold };
                let ty = self.fonts.center_y_in(y, h, 15.0, wt);
                self.dl.text_weighted(disp.as_str(), tr.x, ty, 15.0, 0.0, wt, fg, tr.w, 1, TextAlign::Center);
                if !is_active {
                    if raw.len() <= 26 {
                        let act = format!("view:{}", raw);
                        self.push_hit_action(tr, &act);
                    } else {
                        self.push_hit_action(tr, "views");
                    }
                }
                x += pw + 8.0;
            }
        } else {
            let disp = format!("Library  ·  {}", frame.total_count.max(0));
            let pw = self.fonts.measure_line(&disp, 15.0, 0.0, FontWeight::ExtraBold) + 30.0;
            let tr = Rect::new(x, y, pw, h);
            self.dl.rect(tr, h * 0.5, self.pal.accent);
            let ty = self.fonts.center_y_in(y, h, 15.0, FontWeight::ExtraBold);
            self.dl.text_weighted(&disp, tr.x, ty, 15.0, 0.0, FontWeight::ExtraBold, self.pal.accent_on, tr.w, 1, TextAlign::Center);
            x += pw + 8.0;
        }

        let (rkw, rr) = self.draw_shoulder_cap(x + 2.0, y, h, "R");
        self.push_hit_action(rr, "modern_view_next");
        x += rkw + 12.0;

        if !open_group.is_empty() && x + 80.0 < max_tabs_right {
            let glbl = format!("/ {}", open_group);
            let max_gw = (max_tabs_right - x - 8.0).min(280.0);
            let gw = (self.fonts.measure_line(&glbl, 15.0, 0.0, FontWeight::SemiBold) + 26.0).min(max_gw);
            let gr = Rect::new(x, y, gw, h);
            self.dl.stroked_rect(gr, h * 0.5, self.pal.card_soft, self.pal.border, 1.0);
            let gy = self.fonts.center_y_in(gr.y, gr.h, 15.0, FontWeight::SemiBold);
            self.dl.text_weighted(&glbl, gr.x + 13.0, gy, 15.0, 0.0, FontWeight::SemiBold, self.pal.accent, gr.w - 26.0, 1, TextAlign::Left);
        }
    }

    fn draw_shelf_controls(&mut self, frame: &Nx2ShelfFrame, sel_is_folder: bool) {
        let h = BOTTOM_H;
        let y = BOTTOM_Y;
        let mtp_live = self.mtp.active != 0 && self.mtp.state >= 2 && self.mtp.state <= 4;
        let lname = Self::layout_name(frame.layout_mode);
        let play_lbl = if sel_is_folder { "Open" } else { "Play" };
        let xfer_lbl = if mtp_live { "MTP Live" } else { "Transfer / MTP" };

        let pills: [(&str, &str, bool, &str); 6] = [
            ("A", play_lbl, true, "play"),
            ("X", "Options", false, "modern_options"),
            ("Y", "Info", false, "modern_info"),
            ("RS", lname, false, "modern_layout_next"),
            ("+", xfer_lbl, false, "transfer"),
            ("-", "Settings", false, "settings"),
        ];

        let mut total = 0.0;
        for (i, (k, l, _, act)) in pills.iter().enumerate() {
            total += self.measure_key_pill(k, l) + if *act == "transfer" && mtp_live { 16.0 } else { 0.0 };
            if i + 1 < pills.len() {
                total += 10.0;
            }
        }
        let mut x = ((CANVAS_W - total) * 0.5).max(MARGIN_X);
        for (k, l, primary, act) in pills {
            if act == "transfer" && mtp_live {
                let w = self.measure_key_pill(k, l) + 16.0;
                let r = Rect::new(x, y, w, h);
                self.dl.stroked_rect(r, h * 0.5, self.pal.pill, self.pal.ready.with_alpha(0.75), 1.5);
                let kw = self.fonts.measure_line(k, 13.5, 0.0, FontWeight::ExtraBold) + 18.0;
                let kr = Rect::new(x + 8.0, y + (h - 24.0) * 0.5, kw, 24.0);
                self.dl.rect(kr, 12.0, self.pal.text.with_alpha(0.13));
                let ky = self.fonts.center_y_in(kr.y, kr.h, 13.5, FontWeight::ExtraBold);
                self.dl.text_weighted(k, kr.x, ky, 13.5, 0.0, FontWeight::ExtraBold, self.pal.text, kr.w, 1, TextAlign::Center);
                let dot_x = kr.right() + 8.0;
                self.dl.rect(Rect::new(dot_x, y + (h - 8.0) * 0.5, 8.0, 8.0), 4.0, self.pal.ready);
                let ty = self.fonts.center_y_in(y, h, 15.5, FontWeight::SemiBold);
                self.dl.text_weighted(l, dot_x + 14.0, ty, 15.5, 0.0, FontWeight::SemiBold, self.pal.ready, 0.0, 1, TextAlign::Left);
                self.push_hit_action(r, act);
                x += w + 10.0;
            } else {
                let (w, r) = self.draw_key_pill(x, y, h, k, l, primary);
                self.push_hit_action(r, act);
                x += w + 10.0;
            }
        }

        // Subtle theme toggle button pinned far-right
        let tlbl = if self.theme.light != 0 { "Dark" } else { "Light" };
        let tw = self.fonts.measure_line(tlbl, 14.5, 0.0, FontWeight::SemiBold) + 28.0;
        let tr = Rect::new(CANVAS_W - MARGIN_X - tw, y, tw, h);
        self.dl.stroked_rect(tr, h * 0.5, self.pal.card_soft, self.pal.border, 1.0);
        let ty = self.fonts.center_y_in(tr.y, tr.h, 14.5, FontWeight::SemiBold);
        self.dl.text_weighted(tlbl, tr.x, ty, 14.5, 0.0, FontWeight::SemiBold, self.pal.text_dim, tr.w, 1, TextAlign::Center);
        self.push_hit_action(tr, "modern_theme");
    }

    fn draw_empty_hero(&mut self, frame: &Nx2ShelfFrame, hero_r: Rect) {
        let empty_t = unsafe { cstr(frame.empty_title) };
        let empty_b = unsafe { cstr(frame.empty_body) };
        self.dl.text_weighted(
            if empty_t.is_empty() { "No items in this view" } else { empty_t },
            hero_r.x + 40.0,
            hero_r.y + hero_r.h * 0.34,
            32.0,
            -0.4,
            FontWeight::ExtraBold,
            self.pal.text,
            hero_r.w - 80.0,
            1,
            TextAlign::Center,
        );
        self.dl.text_weighted(
            empty_b,
            hero_r.x + 80.0,
            hero_r.y + hero_r.h * 0.34 + 54.0,
            18.0,
            0.0,
            FontWeight::Medium,
            self.pal.text_dim,
            hero_r.w - 160.0,
            2,
            TextAlign::Center,
        );
    }

    /// Mode 0: Pure full-canvas 6x3 icon grid (no top hero card; hover tags live on focused icon).
    fn draw_shelf_grid(&mut self, frame: &Nx2ShelfFrame, items: &[Nx2ShelfItem], sel_idx: usize) {
        if items.is_empty() {
            let empty_r = Rect::new(36.0, 74.0, CANVAS_W - 72.0, 752.0);
            self.draw_card(empty_r, 22.0);
            self.draw_empty_hero(frame, empty_r);
            return;
        }

        let cols = 6usize;
        let vis_rows = 3usize;
        let grid_x = 36.0;
        let grid_y = 74.0;
        let grid_w = 1512.0;
        let grid_h = 752.0;
        let gap_x = 30.0;
        let gap_y = 20.0;
        let caption_h = 24.0;

        let max_tile_w = (grid_w - gap_x * (cols - 1) as f32) / cols as f32;
        let max_tile_h = (grid_h - gap_y * (vis_rows - 1) as f32) / vis_rows as f32 - caption_h;
        let tile_sz = (max_tile_w.min(max_tile_h) as i32).max(1) as f32;
        let rad = 24.0;

        let total_grid_w = cols as f32 * tile_sz + (cols - 1) as f32 * gap_x;
        let start_x = grid_x + (grid_w - total_grid_w) * 0.5;
        let total_grid_h = vis_rows as f32 * (tile_sz + caption_h) + (vis_rows - 1) as f32 * gap_y;
        let start_y = grid_y + (grid_h - total_grid_h) * 0.5;

        let total_rows = (items.len() + cols - 1) / cols;
        let sel_row = sel_idx / cols;
        let first_row = if total_rows <= vis_rows {
            0
        } else {
            sel_row.saturating_sub(vis_rows / 2).min(total_rows - vis_rows)
        };

        // Draw unfocused tiles first, then focused tile on top so its expanded glow & hover tags never clip.
        let mut focused_draw: Option<(Rect, &Nx2ShelfItem)> = None;
        for r_off in 0..vis_rows {
            let row_i = first_row + r_off;
            if row_i >= total_rows {
                break;
            }
            for col_i in 0..cols {
                let idx = row_i * cols + col_i;
                if idx >= items.len() {
                    break;
                }
                let it = &items[idx];
                let tx = start_x + col_i as f32 * (tile_sz + gap_x);
                let ty = start_y + r_off as f32 * (tile_sz + caption_h + gap_y);
                let tr = Rect::new(tx, ty, tile_sz, tile_sz);
                let focused = idx == sel_idx;
                if focused {
                    focused_draw = Some((tr, it));
                } else {
                    self.draw_tile(it, tr, rad, false, false);
                    let title = unsafe { cstr(it.title) };
                    self.dl.text_weighted(title, tx + 2.0, ty + tile_sz + 6.0, 14.0, 0.0, FontWeight::Medium, self.pal.text_dim, tile_sz - 4.0, 1, TextAlign::Center);
                    self.push_hit_shelf(tr, it.place, it.slot);
                }
            }
        }
        if let Some((tr, it)) = focused_draw {
            let fr = Rect::new(tr.x - 4.0, tr.y - 4.0, tr.w + 8.0, tr.h + 8.0);
            self.draw_tile(it, fr, rad + 2.0, true, false);
            let title = unsafe { cstr(it.title) };
            self.dl.text_weighted(title, tr.x - 2.0, tr.y + tile_sz + 8.0, 14.5, 0.0, FontWeight::ExtraBold, self.pal.text, tile_sz + 4.0, 1, TextAlign::Center);
            self.push_hit_shelf(fr, it.place, it.slot);
        }

        if total_rows > vis_rows {
            let track_x = 1564.0;
            let track_y = grid_y + 18.0;
            let track_h = grid_h - 36.0;
            let thumb_h = (track_h * (vis_rows as f32 / total_rows as f32)).max(40.0);
            let max_fr = (total_rows - vis_rows).max(1) as f32;
            let thumb_y = track_y + (track_h - thumb_h) * (first_row as f32 / max_fr);
            self.dl.rect(Rect::new(track_x, track_y, 5.0, track_h), 2.5, self.pal.text.with_alpha(0.08));
            self.dl.rect(Rect::new(track_x, thumb_y, 5.0, thumb_h), 2.5, self.pal.accent.with_alpha(0.75));
        }
    }

    /// Mode 1: Compact 6x4 icon grid occupying left 70% + vertical selected-game info sidebar on right 30%.
    fn draw_shelf_compact(&mut self, frame: &Nx2ShelfFrame, items: &[Nx2ShelfItem], sel_idx: usize) {
        if items.is_empty() {
            let empty_r = Rect::new(MARGIN_X, CONTENT_Y, CANVAS_W - MARGIN_X * 2.0, CONTENT_H);
            self.draw_card(empty_r, CARD_RAD);
            self.draw_empty_hero(frame, empty_r);
            return;
        }

        // Left 70%: Dense 6x4 icon grid aligned to MARGIN_X (x = 36..1112, w = 1076)
        let cols = 6usize;
        let vis_rows = 4usize;
        let grid_x = MARGIN_X;
        let grid_y = CONTENT_Y;
        let grid_w = 1076.0;
        let grid_h = CONTENT_H;
        let gap_x = 18.0;
        let gap_y = 14.0;
        let caption_h = 20.0;

        let max_tile_w = (grid_w - gap_x * (cols - 1) as f32) / cols as f32;
        let max_tile_h = (grid_h - gap_y * (vis_rows - 1) as f32) / vis_rows as f32 - caption_h;
        let tile_sz = (max_tile_w.min(max_tile_h) as i32).max(1) as f32;
        let rad = 18.0;

        let total_grid_w = cols as f32 * tile_sz + (cols - 1) as f32 * gap_x;
        let start_x = grid_x + (grid_w - total_grid_w) * 0.5;
        let total_grid_h = vis_rows as f32 * (tile_sz + caption_h) + (vis_rows - 1) as f32 * gap_y;
        let start_y = grid_y + (grid_h - total_grid_h) * 0.5;

        let total_rows = (items.len() + cols - 1) / cols;
        let sel_row = sel_idx / cols;
        let first_row = if total_rows <= vis_rows {
            0
        } else {
            sel_row.saturating_sub(vis_rows / 2).min(total_rows - vis_rows)
        };

        let mut focused_draw: Option<(Rect, &Nx2ShelfItem)> = None;
        for r_off in 0..vis_rows {
            let row_i = first_row + r_off;
            if row_i >= total_rows {
                break;
            }
            for col_i in 0..cols {
                let idx = row_i * cols + col_i;
                if idx >= items.len() {
                    break;
                }
                let it = &items[idx];
                let tx = start_x + col_i as f32 * (tile_sz + gap_x);
                let ty = start_y + r_off as f32 * (tile_sz + caption_h + gap_y);
                let tr = Rect::new(tx, ty, tile_sz, tile_sz);
                if idx == sel_idx {
                    focused_draw = Some((tr, it));
                } else {
                    self.draw_tile(it, tr, rad, false, true);
                    let title = unsafe { cstr(it.title) };
                    self.dl.text_weighted(title, tx + 2.0, ty + tile_sz + 4.0, 12.0, 0.0, FontWeight::Medium, self.pal.text_dim, tile_sz - 4.0, 1, TextAlign::Center);
                    self.push_hit_shelf(tr, it.place, it.slot);
                }
            }
        }
        if let Some((tr, it)) = focused_draw {
            let fr = Rect::new(tr.x - 3.0, tr.y - 3.0, tr.w + 6.0, tr.h + 6.0);
            self.draw_tile(it, fr, rad + 2.0, true, true);
            let title = unsafe { cstr(it.title) };
            self.dl.text_weighted(title, tr.x - 2.0, tr.y + tile_sz + 5.0, 12.5, 0.0, FontWeight::ExtraBold, self.pal.text, tile_sz + 4.0, 1, TextAlign::Center);
            self.push_hit_shelf(fr, it.place, it.slot);
        }

        if total_rows > vis_rows {
            let track_x = 1120.0;
            let track_y = grid_y + 12.0;
            let track_h = grid_h - 24.0;
            let thumb_h = (track_h * (vis_rows as f32 / total_rows as f32)).max(36.0);
            let max_fr = (total_rows - vis_rows).max(1) as f32;
            let thumb_y = track_y + (track_h - thumb_h) * (first_row as f32 / max_fr);
            self.dl.rect(Rect::new(track_x, track_y, 5.0, track_h), 2.5, self.pal.text.with_alpha(0.08));
            self.dl.rect(Rect::new(track_x, thumb_y, 5.0, thumb_h), 2.5, self.pal.accent.with_alpha(0.75));
        }

        // Right 30%: Vertical Selected-Game Sidebar Card (x = 1136..1564, w = 428)
        let side_r = Rect::new(1136.0, CONTENT_Y, CANVAS_W - MARGIN_X - 1136.0, CONTENT_H);
        self.draw_card(side_r, CARD_RAD);
        let sel = &items[sel_idx];
        let tc = self.pal.tone_color(sel.platform_tone);

        let art_r = Rect::new(side_r.x + 18.0, side_r.y + 18.0, side_r.w - 36.0, 216.0);
        if let Some(htex) = self.tex_id(frame.hero_tex_key) {
            self.dl.image_flat(htex, art_r, 16.0, 1.0, 1.02, 0.0);
            self.dl.stroked_rect(art_r, 16.0, Color::rgba_u8(0, 0, 0, 0), self.pal.border, 1.25);
        } else {
            self.dl.gradient(
                art_r,
                16.0,
                tc.with_alpha(if self.theme.light != 0 { 0.16 } else { 0.14 }),
                self.pal.raised.with_alpha(0.72),
                GradientDir::DiagonalTopLeftToBottomRight,
            );
            let isz = 176.0;
            let ir = Rect::new(art_r.x + (art_r.w - isz) * 0.5, art_r.y + (art_r.h - isz) * 0.5, isz, isz);
            self.draw_tile(sel, ir, 24.0, false, false);
        }

        let px = side_r.x + 24.0;
        let pw = side_r.w - 48.0;
        let title = unsafe { cstr(sel.title) };
        let pub_s = unsafe { cstr(sel.publisher) };
        let note_s = unsafe { cstr(sel.note) };
        let err_s = unsafe { cstr(sel.error) };

        let mut cy = art_r.bottom() + 20.0;
        self.dl.text_weighted(title, px, cy, 26.0, -0.5, FontWeight::ExtraBold, self.pal.text, pw, 3, TextAlign::Left);
        let tlines = self.fonts.layout_lines(title, 26.0, -0.5, FontWeight::ExtraBold, pw, 3).len().max(1);
        cy += tlines as f32 * 31.0 + 6.0;
        if !pub_s.is_empty() {
            self.dl.text_weighted(pub_s, px, cy, 16.0, 0.0, FontWeight::Medium, self.pal.text_dim, pw, 1, TextAlign::Left);
            cy += 28.0;
        } else {
            cy += 8.0;
        }

        let pills_h = self.draw_meta_pills_wrap(sel, px, cy, side_r.right() - 24.0, 2);
        cy += pills_h + 16.0;

        if !err_s.is_empty() {
            self.dl.stroked_rect(Rect::new(px, cy, pw, 54.0), 12.0, self.pal.error_bg, self.pal.error.with_alpha(0.45), 1.0);
            self.dl.text_weighted(err_s, px + 14.0, cy + 12.0, 14.0, 0.0, FontWeight::SemiBold, self.pal.error, pw - 28.0, 2, TextAlign::Left);
            cy += 66.0;
        } else if !note_s.is_empty() {
            self.dl.rect(Rect::new(px, cy, pw, 50.0), 12.0, self.pal.raised.with_alpha(0.75));
            self.dl.text_weighted(note_s, px + 14.0, cy + 11.0, 14.0, 0.0, FontWeight::Medium, self.pal.text_dim, pw - 28.0, 2, TextAlign::Left);
            cy += 62.0;
        }

        let facts_h = (side_r.bottom() - 20.0 - cy).max(110.0);
        let facts_r = Rect::new(px, side_r.bottom() - 20.0 - facts_h.min(256.0), pw, facts_h.min(256.0));
        self.draw_facts_table(facts_r, sel, 33.0);
    }

    /// Mode 2: Full-width sliding horizontal icon dock + dual-card hero showcase & technical inspector.
    fn draw_shelf_docket(&mut self, frame: &Nx2ShelfFrame, items: &[Nx2ShelfItem], sel_idx: usize) {
        if items.is_empty() {
            let empty_r = Rect::new(MARGIN_X, CONTENT_Y, CANVAS_W - MARGIN_X * 2.0, CONTENT_H);
            self.draw_card(empty_r, CARD_RAD);
            self.draw_empty_hero(frame, empty_r);
            return;
        }

        // Top Sliding Icon Dock (y = 74..268): left-anchored window of 8 square tiles spanning full width.
        let vis = 8usize;
        let tile_sz = 158.0;
        let gap = 34.0;
        let step = tile_sz + gap;
        let start_x = 49.0; // 13px inner margin inside MARGIN_X (36) for focused 8px outer glow
        let n = items.len() as isize;
        let center_pos = if frame.position.is_finite() { frame.position } else { sel_idx as f32 };
        let max_cam = (items.len() as f32 - vis as f32).max(0.0);
        let cam = (center_pos - 2.0).clamp(0.0, max_cam);
        let lo = ((cam as isize) - 1).max(0);
        let hi = ((cam as isize) + vis as isize + 1).min(n - 1);

        let mut focused_draw: Option<(Rect, &Nx2ShelfItem)> = None;
        for raw in lo..=hi {
            let idx = raw as usize;
            let it = &items[idx];
            let x = start_x + (idx as f32 - cam) * step;
            let r = Rect::new(x, 87.0, tile_sz, tile_sz);
            if r.x < MARGIN_X - 36.0 || r.right() > CANVAS_W - MARGIN_X + 36.0 {
                continue;
            }
            if idx == sel_idx {
                let fr = Rect::new(r.x - 5.0, 82.0, 168.0, 168.0);
                focused_draw = Some((fr, it));
            } else {
                self.draw_tile(it, r, 22.0, false, true);
                self.push_hit_shelf(r, it.place, it.slot);
            }
        }
        if let Some((fr, it)) = focused_draw {
            self.draw_tile(it, fr, 24.0, true, true);
            self.push_hit_shelf(fr, it.place, it.slot);
        }

        if items.len() > vis {
            let track_x = MARGIN_X;
            let track_w = CANVAS_W - MARGIN_X * 2.0;
            let track_y = 264.0;
            let thumb_w = (track_w * (vis as f32 / items.len() as f32)).max(64.0);
            let frac = if max_cam > 0.0 { (cam / max_cam).clamp(0.0, 1.0) } else { 0.0 };
            let thumb_x = track_x + (track_w - thumb_w) * frac;
            self.dl.rect(Rect::new(track_x, track_y, track_w, 4.0), 2.0, self.pal.text.with_alpha(0.08));
            self.dl.rect(Rect::new(thumb_x, track_y, thumb_w, 4.0), 2.0, self.pal.accent.with_alpha(0.75));
        }

        // Lower Dual-Card Inspector (y = 278..826, height = 548)
        let card_y = 278.0;
        let card_h = 548.0;
        let left_r = Rect::new(MARGIN_X, card_y, 884.0, card_h);
        let right_r = Rect::new(940.0, card_y, 624.0, card_h);
        self.draw_card(left_r, CARD_RAD);
        self.draw_card(right_r, CARD_RAD);

        let sel = &items[sel_idx];
        let tc = self.pal.tone_color(sel.platform_tone);
        self.dl.gradient(
            left_r,
            CARD_RAD,
            tc.with_alpha(if self.theme.light != 0 { 0.11 } else { 0.09 }),
            Color::rgba_u8(0, 0, 0, 0),
            GradientDir::DiagonalTopLeftToBottomRight,
        );

        let title = unsafe { cstr(sel.title) };
        let pub_s = unsafe { cstr(sel.publisher) };
        let badge = unsafe { cstr(sel.badge) };
        let lmode = unsafe { cstr(sel.launch_mode) };
        let ver_s = unsafe { cstr(sel.version) };
        let sz_s = unsafe { cstr(sel.size_text) };
        let note_s = unsafe { cstr(sel.note) };
        let err_s = unsafe { cstr(sel.error) };
        let has_callout = !err_s.is_empty() || !note_s.is_empty();
        let counter_s = format!("{} of {}", sel_idx + 1, frame.total_count.max(items.len() as c_int));

        // Left Card — Hero Showcase & Overview
        let tx = left_r.x + 28.0;
        let tw = left_r.w - 56.0;
        if let Some(htex) = self.tex_id(frame.hero_tex_key) {
            let hero_h = if has_callout { 286.0 } else { 344.0 };
            let hero_r = Rect::new(left_r.x + 20.0, left_r.y + 20.0, left_r.w - 40.0, hero_h);
            self.dl.image_flat(htex, hero_r, 16.0, 1.0, 1.02, 0.0);
            self.dl.stroked_rect(hero_r, 16.0, Color::rgba_u8(0, 0, 0, 0), self.pal.border, 1.25);

            let mut cy = hero_r.bottom() + 18.0;
            self.dl.text_weighted(title, tx, cy, 32.0, -0.6, FontWeight::ExtraBold, self.pal.text, tw - 120.0, 2, TextAlign::Left);
            self.dl.text_weighted(&counter_s, left_r.right() - 28.0 - 112.0, cy + 8.0, 14.5, 0.2, FontWeight::ExtraBold, self.pal.accent, 112.0, 1, TextAlign::Right);
            let tlines = self.fonts.layout_lines(title, 32.0, -0.6, FontWeight::ExtraBold, tw - 120.0, 2).len().max(1);
            cy += tlines as f32 * 37.0 + 4.0;
            if !pub_s.is_empty() {
                self.dl.text_weighted(pub_s, tx, cy, 16.5, 0.0, FontWeight::Medium, self.pal.text_dim, tw, 1, TextAlign::Left);
                cy += 24.0;
            }
            self.draw_meta_pills(sel, tx, cy + 6.0, left_r.right() - 28.0);
            if has_callout {
                let cr = Rect::new(tx, left_r.bottom() - 68.0, tw, 48.0);
                if !err_s.is_empty() {
                    self.dl.stroked_rect(cr, 12.0, self.pal.error_bg, self.pal.error.with_alpha(0.45), 1.0);
                    let ey = self.fonts.center_y_in(cr.y, cr.h, 14.5, FontWeight::SemiBold);
                    self.dl.text_weighted(err_s, cr.x + 16.0, ey, 14.5, 0.0, FontWeight::SemiBold, self.pal.error, cr.w - 32.0, 1, TextAlign::Left);
                } else {
                    self.dl.rect(cr, 12.0, self.pal.raised.with_alpha(0.75));
                    self.dl.rect(Rect::new(cr.x, cr.y + 8.0, 4.0, cr.h - 16.0), 2.0, self.pal.accent);
                    let ny = self.fonts.center_y_in(cr.y, cr.h, 14.5, FontWeight::Medium);
                    self.dl.text_weighted(note_s, cr.x + 18.0, ny, 14.5, 0.0, FontWeight::Medium, self.pal.text_dim, cr.w - 34.0, 1, TextAlign::Left);
                }
            }
        } else {
            let show_r = Rect::new(left_r.x + 20.0, left_r.y + 20.0, left_r.w - 40.0, 232.0);
            self.dl.gradient(
                show_r,
                16.0,
                tc.with_alpha(if self.theme.light != 0 { 0.16 } else { 0.14 }),
                self.pal.raised.with_alpha(0.70),
                GradientDir::DiagonalTopLeftToBottomRight,
            );
            self.dl.stroked_rect(show_r, 16.0, Color::rgba_u8(0, 0, 0, 0), self.pal.border, 1.0);
            let isz = 184.0;
            let ir = Rect::new(show_r.x + 24.0, show_r.y + (show_r.h - isz) * 0.5, isz, isz);
            self.draw_tile(sel, ir, 24.0, false, false);

            let sx = ir.right() + 28.0;
            let sw = show_r.right() - 28.0 - sx;
            self.dl.text_weighted(&counter_s, sx, show_r.y + 34.0, 14.5, 0.3, FontWeight::ExtraBold, self.pal.accent, sw, 1, TextAlign::Left);
            self.dl.text_weighted(title, sx, show_r.y + 62.0, 32.0, -0.6, FontWeight::ExtraBold, self.pal.text, sw, 3, TextAlign::Left);
            let tlines = self.fonts.layout_lines(title, 32.0, -0.6, FontWeight::ExtraBold, sw, 3).len().max(1);
            if !pub_s.is_empty() {
                self.dl.text_weighted(pub_s, sx, show_r.y + 62.0 + tlines as f32 * 37.0 + 8.0, 17.0, 0.0, FontWeight::Medium, self.pal.text_dim, sw, 1, TextAlign::Left);
            }

            let cy = 548.0;
            self.draw_meta_pills(sel, tx, cy, left_r.right() - 28.0);
            if has_callout {
                let cr = Rect::new(tx, cy + 52.0, tw, 64.0);
                if !err_s.is_empty() {
                    self.dl.stroked_rect(cr, 14.0, self.pal.error_bg, self.pal.error.with_alpha(0.45), 1.0);
                    self.dl.text_weighted(err_s, cr.x + 18.0, cr.y + 16.0, 15.0, 0.0, FontWeight::SemiBold, self.pal.error, cr.w - 36.0, 2, TextAlign::Left);
                } else {
                    self.dl.rect(cr, 14.0, self.pal.raised.with_alpha(0.75));
                    self.dl.rect(Rect::new(cr.x, cr.y + 10.0, 4.0, cr.h - 20.0), 2.0, self.pal.accent);
                    self.dl.text_weighted(note_s, cr.x + 18.0, cr.y + 16.0, 15.0, 0.0, FontWeight::Medium, self.pal.text_dim, cr.w - 36.0, 2, TextAlign::Left);
                }
            }
        }

        // Right Card — Always-Visible GAME DETAILS Technical Inspector
        let rx = right_r.x + 26.0;
        let rw = right_r.w - 52.0;
        let hy = 300.0;
        let status_txt = if !err_s.is_empty() { "Check File" } else { "Ready" };
        let status_bg = if !err_s.is_empty() { self.pal.error_bg } else { self.pal.ready.with_alpha(0.18) };
        let status_fg = if !err_s.is_empty() { self.pal.error } else { self.pal.ready };
        let sw_pill = self.fonts.measure_line(status_txt, 14.5, 0.2, FontWeight::ExtraBold) + 24.0;
        let hdr_y = self.fonts.center_y_in(hy, 26.0, 12.5, FontWeight::ExtraBold);
        self.dl.text_weighted("GAME DETAILS", rx, hdr_y, 12.5, 0.8, FontWeight::ExtraBold, self.pal.text_faint, rw - sw_pill - 12.0, 1, TextAlign::Left);
        self.draw_tag_pill(right_r.right() - 26.0 - sw_pill, hy, 26.0, status_txt, status_bg, status_fg);

        let sel_tid = unsafe { cstr(frame.sel_title_id) };
        let sel_fmt = unsafe { cstr(frame.sel_format) };
        let sel_loc = unsafe { cstr(frame.sel_location) };
        let sel_path = unsafe { cstr(frame.sel_path) };
        let sel_content = unsafe { cstr(frame.sel_content) };
        let sel_save = unsafe { cstr(frame.sel_save_info) };
        let sel_mod = unsafe { cstr(frame.sel_modified) };

        let plat_lbl = Self::platform_label(badge, true);
        let storage_val = if !sel_loc.is_empty() && !sel_mod.is_empty() {
            format!("{}  ·  {}", sel_loc, sel_mod)
        } else if !sel_loc.is_empty() {
            String::from(sel_loc)
        } else if !sel_mod.is_empty() {
            String::from(sel_mod)
        } else {
            String::new()
        };

        fn or_dash(s: &str) -> &str { if s.is_empty() { "-" } else { s } }
        let rows: [(&str, &str); 9] = [
            ("Platform", or_dash(&plat_lbl)),
            ("Title ID", or_dash(sel_tid)),
            ("Launch", or_dash(lmode)),
            ("Format", or_dash(sel_fmt)),
            ("Version", or_dash(ver_s)),
            ("Size", or_dash(sz_s)),
            ("Content", or_dash(sel_content)),
            ("Save Data", or_dash(sel_save)),
            ("Storage", or_dash(&storage_val)),
        ];

        let mut fy = 338.0;
        let row_step = 45.0;
        let lbl_w = 132.0;
        for (i, (k, v)) in rows.iter().enumerate() {
            if i > 0 {
                self.dl.rect(Rect::new(rx, fy - 11.0, rw, 1.0), 0.0, self.pal.sep);
            }
            self.dl.text_weighted(*k, rx, fy, 14.5, 0.0, FontWeight::Medium, self.pal.text_dim, lbl_w, 1, TextAlign::Left);
            self.dl.text_weighted(*v, rx + lbl_w, fy, 14.5, 0.0, FontWeight::SemiBold, self.pal.text, rw - lbl_w, 1, TextAlign::Right);
            fy += row_step;
        }

        // Bottom Path Footer
        let foot_r = Rect::new(rx, right_r.bottom() - 72.0, rw, 52.0);
        self.dl.rect(foot_r, 12.0, self.pal.raised.with_alpha(0.65));
        self.dl.text_weighted("PATH", foot_r.x + 14.0, foot_r.y + 7.0, 10.5, 0.6, FontWeight::ExtraBold, self.pal.text_faint, foot_r.w - 28.0, 1, TextAlign::Left);
        self.dl.text_weighted(or_dash(sel_path), foot_r.x + 14.0, foot_r.y + 24.0, 13.5, 0.0, FontWeight::Medium, self.pal.text_dim, foot_r.w - 28.0, 1, TextAlign::Left);
    }

    fn coverflow_scale(abs_d: f32) -> f32 {
        let stops = [1.0f32, 0.80, 0.64, 0.50, 0.38];
        if abs_d <= 0.0 {
            return stops[0];
        }
        let i = abs_d as usize;
        if i >= stops.len() - 1 {
            return stops[stops.len() - 1];
        }
        let frac = abs_d - i as f32;
        stops[i] + (stops[i + 1] - stops[i]) * frac
    }

    fn coverflow_offset_x(abs_d: f32, is_portrait: bool) -> f32 {
        let steps: [f32; 4] = if is_portrait {
            [298.0, 204.0, 156.0, 124.0]
        } else {
            [350.0, 214.0, 158.0, 124.0]
        };
        let mut rem = abs_d.max(0.0);
        let mut total = 0.0;
        for step in steps {
            if rem <= 0.0 {
                break;
            }
            let take = rem.min(1.0);
            total += take * step;
            rem -= take;
        }
        if rem > 0.0 {
            total += rem * steps[3];
        }
        total
    }

    /// Mode 3: Sharp full-stage Cover Flow with tight, cohesive spacing (no endless wrap, zero blur smear).
    fn draw_shelf_carousel(&mut self, frame: &Nx2ShelfFrame, items: &[Nx2ShelfItem], sel_idx: usize) {
        if items.is_empty() {
            let empty_r = Rect::new(36.0, 74.0, CANVAS_W - 72.0, 752.0);
            self.draw_card(empty_r, 22.0);
            self.draw_empty_hero(frame, empty_r);
            return;
        }

        let sel = &items[sel_idx];
        let tc = self.pal.tone_color(sel.platform_tone);
        self.dl.gradient(
            Rect::new(0.0, 68.0, CANVAS_W, 596.0),
            0.0,
            tc.with_alpha(if self.theme.light != 0 { 0.10 } else { 0.08 }),
            Color::rgba_u8(0, 0, 0, 0),
            GradientDir::Vertical,
        );

        let stage_cx = CANVAS_W * 0.5;
        let stage_cy = 360.0;
        let n = items.len() as isize;
        let center_pos = if frame.position.is_finite() { frame.position } else { sel_idx as f32 };
        let mut draw_list: Vec<(usize, f32)> = Vec::new();
        for off in -4isize..=4isize {
            let raw = sel_idx as isize + off;
            if raw < 0 || raw >= n {
                continue;
            }
            let idx = raw as usize;
            let dx = idx as f32 - center_pos;
            draw_list.push((idx, dx));
        }
        // Draw outer items first, center last so z-order & hit-tests stack cleanly.
        draw_list.sort_by(|a, b| b.1.abs().partial_cmp(&a.1.abs()).unwrap_or(core::cmp::Ordering::Equal));

        for &(idx, dx) in &draw_list {
            let it = &items[idx];
            let abs_d = dx.abs();
            let scale = Self::coverflow_scale(abs_d);
            let is_portrait = it.tex_w > 0 && it.tex_h > 0 && it.tex_h > it.tex_w;
            let (bw, bh) = if is_portrait { (316.0, 458.0) } else { (372.0, 372.0) };
            let w = bw * scale;
            let h = bh * scale;
            let sign = if dx < 0.0 { -1.0 } else { 1.0 };
            let cx = stage_cx + sign * Self::coverflow_offset_x(abs_d, is_portrait);
            if cx + w * 0.5 < -24.0 || cx - w * 0.5 > CANVAS_W + 24.0 {
                continue;
            }
            let cy = stage_cy + abs_d * 8.0;
            let r = Rect::new(cx - w * 0.5, cy - h * 0.5, w, h);
            let is_sel = idx == sel_idx;
            self.draw_tile(it, r, (26.0 * scale).max(16.0), is_sel, abs_d > 1.5);
            if abs_d > 0.25 {
                let dim_a = (abs_d * 0.14).min(0.42);
                self.dl.rect(r, (26.0 * scale).max(16.0), self.pal.bg.with_alpha(dim_a));
            }
            self.push_hit_shelf(r, it.place, it.slot);
        }

        // Borderless centered info block balanced between the cover glow ring (y = 597) and bottom bar (y = 842)
        let info_w = 1240.0;
        let info_x = (CANVAS_W - info_w) * 0.5;
        let title = unsafe { cstr(sel.title) };
        let pub_s = unsafe { cstr(sel.publisher) };
        let counter_s = format!("{} of {}", sel_idx + 1, frame.total_count.max(items.len() as c_int));
        let sub_s = if !pub_s.is_empty() {
            format!("{}   ·   {}", pub_s, counter_s)
        } else {
            counter_s
        };
        if self.theme.light == 0 {
            self.dl.text_weighted(title, info_x, 662.0, 36.0, -0.7, FontWeight::ExtraBold, Color::rgba_u8(0, 0, 0, 115), info_w, 1, TextAlign::Center);
        }
        self.dl.text_weighted(title, info_x, 660.0, 36.0, -0.7, FontWeight::ExtraBold, self.pal.text, info_w, 1, TextAlign::Center);
        self.dl.text_weighted(&sub_s, info_x, 708.0, 17.0, 0.1, FontWeight::Medium, self.pal.text_dim, info_w, 1, TextAlign::Center);
        self.draw_meta_pills_centered(sel, 746.0, info_w);
    }

    /// Mode 4: Two-column List Detail browser (10 crisp rows on left, rich preview/details card on right).
    fn draw_shelf_list(&mut self, frame: &Nx2ShelfFrame, items: &[Nx2ShelfItem], sel_idx: usize) {
        let left_r = Rect::new(36.0, 74.0, 768.0, 752.0);
        let right_r = Rect::new(824.0, 74.0, 740.0, 752.0);
        self.draw_card(left_r, 22.0);
        self.draw_card(right_r, 22.0);

        if items.is_empty() {
            self.draw_empty_hero(frame, Rect::new(36.0, 74.0, CANVAS_W - 72.0, 752.0));
            return;
        }

        let vis = 10usize;
        let row_h = 66.0;
        let gap = 6.0;
        let first = if items.len() <= vis {
            0
        } else {
            sel_idx.saturating_sub(vis / 2).min(items.len() - vis)
        };
        let rx = left_r.x + 18.0;
        let rw = left_r.w - 36.0;
        let ry0 = left_r.y + 19.0;

        for (off, it) in items.iter().skip(first).take(vis).enumerate() {
            let idx = first + off;
            let ry = ry0 + off as f32 * (row_h + gap);
            let rr = Rect::new(rx, ry, rw, row_h);
            let focused = idx == sel_idx;

            if focused {
                self.dl.rect(rr, 15.0, self.pal.raised);
                self.dl.rect(rr, 15.0, self.pal.accent_soft);
                self.dl.stroked_rect(
                    Rect::new(rr.x - 3.0, rr.y - 3.0, rr.w + 6.0, rr.h + 6.0),
                    18.0,
                    Color::rgba_u8(0, 0, 0, 0),
                    self.pal.accent.with_alpha(0.26),
                    4.0,
                );
                self.dl.stroked_rect(rr, 15.0, Color::rgba_u8(0, 0, 0, 0), self.pal.accent, 2.75);
            } else {
                self.dl.rect(rr, 15.0, self.pal.raised.with_alpha(0.65));
            }

            let icon_r = Rect::new(rr.x + 9.0, rr.y + 9.0, 48.0, 48.0);
            if it.is_folder != 0 {
                let fr = ((it.folder_rgb >> 16) & 0xFF) as u8;
                let fg = ((it.folder_rgb >> 8) & 0xFF) as u8;
                let fb = (it.folder_rgb & 0xFF) as u8;
                self.dl.rect(icon_r, 11.0, Color::rgb(fr, fg, fb));
            } else if let Some(tex) = self.tex_id(it.tex_key) {
                self.dl.image_flat(tex, icon_r, 11.0, 1.0, 1.02, 0.0);
            } else {
                self.dl.rect(icon_r, 11.0, self.pal.card);
            }

            let fg = self.pal.text;
            let sub_fg = self.pal.text_dim;
            let title = unsafe { cstr(it.title) };
            let pub_s = unsafe { cstr(it.publisher) };
            let ver_s = unsafe { cstr(it.version) };
            let sz_s = unsafe { cstr(it.size_text) };
            let badge = unsafe { cstr(it.badge) };
            let plat_lbl = Self::platform_label(badge, false);

            let badge_w = if plat_lbl.is_empty() { 0.0 } else { self.fonts.measure_line(&plat_lbl, 12.5, 0.2, FontWeight::ExtraBold) + 20.0 };
            let text_x = icon_r.right() + 14.0;
            let text_max = (rr.right() - badge_w - 28.0 - text_x).max(120.0);
            self.dl.text_weighted(title, text_x, rr.y + 12.0, 17.5, -0.2, FontWeight::ExtraBold, fg, text_max, 1, TextAlign::Left);

            let mut sub = String::new();
            if !pub_s.is_empty() { sub.push_str(pub_s); }
            if !ver_s.is_empty() {
                if !sub.is_empty() { sub.push_str("  ·  "); }
                sub.push_str(ver_s);
            }
            if !sz_s.is_empty() {
                if !sub.is_empty() { sub.push_str("  ·  "); }
                sub.push_str(sz_s);
            }
            if !sub.is_empty() {
                self.dl.text_weighted(&sub, text_x, rr.y + 38.0, 13.5, 0.0, FontWeight::Medium, sub_fg, text_max, 1, TextAlign::Left);
            }
            if !plat_lbl.is_empty() {
                let tc = self.pal.tone_color(it.platform_tone);
                let bbg = tc.with_alpha(0.22);
                let bfg = tc;
                let br = Rect::new(rr.right() - badge_w - 14.0, rr.y + (rr.h - 26.0) * 0.5, badge_w, 26.0);
                self.dl.rect(br, 13.0, bbg);
                let by = self.fonts.center_y_in(br.y, br.h, 12.5, FontWeight::ExtraBold);
                self.dl.text_weighted(&plat_lbl, br.x, by, 12.5, 0.2, FontWeight::ExtraBold, bfg, br.w, 1, TextAlign::Center);
            }
            self.push_hit_shelf(rr, it.place, it.slot);
        }

        if items.len() > vis {
            let track_h = left_r.h - 48.0;
            let thumb_h = (track_h * (vis as f32 / items.len() as f32)).max(36.0);
            let max_f = (items.len() - vis).max(1) as f32;
            let thumb_y = left_r.y + 24.0 + (track_h - thumb_h) * (first as f32 / max_f);
            self.dl.rect(Rect::new(left_r.right() - 12.0, left_r.y + 24.0, 5.0, track_h), 2.5, self.pal.text.with_alpha(0.08));
            self.dl.rect(Rect::new(left_r.right() - 12.0, thumb_y, 5.0, thumb_h), 2.5, self.pal.accent.with_alpha(0.75));
        }

        // Right: Rich Preview & Details Card (no duplicate action buttons)
        let sel = &items[sel_idx];
        let tc = self.pal.tone_color(sel.platform_tone);
        let art_area = Rect::new(right_r.x + 24.0, right_r.y + 24.0, right_r.w - 48.0, 268.0);
        if let Some(htex) = self.tex_id(frame.hero_tex_key) {
            self.dl.image_flat(htex, art_area, 18.0, 1.0, 1.02, 0.0);
            self.dl.stroked_rect(art_area, 18.0, Color::rgba_u8(0, 0, 0, 0), self.pal.border, 1.25);
        } else {
            self.dl.gradient(
                art_area,
                18.0,
                tc.with_alpha(if self.theme.light != 0 { 0.16 } else { 0.14 }),
                self.pal.raised.with_alpha(0.65),
                GradientDir::DiagonalTopLeftToBottomRight,
            );
            let isz = 224.0;
            let ir = Rect::new(art_area.x + (art_area.w - isz) * 0.5, art_area.y + (art_area.h - isz) * 0.5, isz, isz);
            self.draw_tile(sel, ir, 28.0, false, false);
        }

        let px = right_r.x + 32.0;
        let pw = right_r.w - 64.0;
        let title = unsafe { cstr(sel.title) };
        let pub_s = unsafe { cstr(sel.publisher) };
        let note_s = unsafe { cstr(sel.note) };
        let err_s = unsafe { cstr(sel.error) };

        self.dl.text_weighted(title, px, art_area.bottom() + 24.0, 32.0, -0.6, FontWeight::ExtraBold, self.pal.text, pw, 2, TextAlign::Left);
        if !pub_s.is_empty() {
            self.dl.text_weighted(pub_s, px, art_area.bottom() + 106.0, 17.5, 0.0, FontWeight::Medium, self.pal.text_dim, pw, 1, TextAlign::Left);
        }
        self.draw_meta_pills(sel, px, art_area.bottom() + 146.0, right_r.right() - 32.0);

        let mut facts_top = art_area.bottom() + 196.0;
        if !err_s.is_empty() {
            self.dl.stroked_rect(Rect::new(px, facts_top, pw, 54.0), 12.0, self.pal.error_bg, self.pal.error.with_alpha(0.45), 1.0);
            self.dl.text_weighted(err_s, px + 16.0, facts_top + 12.0, 14.5, 0.0, FontWeight::SemiBold, self.pal.error, pw - 32.0, 2, TextAlign::Left);
            facts_top += 66.0;
        } else if !note_s.is_empty() {
            self.dl.rect(Rect::new(px, facts_top, pw, 50.0), 12.0, self.pal.raised.with_alpha(0.70));
            self.dl.text_weighted(note_s, px + 16.0, facts_top + 12.0, 14.5, 0.0, FontWeight::Medium, self.pal.text_dim, pw - 32.0, 2, TextAlign::Left);
            facts_top += 62.0;
        }
        let facts_r = Rect::new(px, facts_top, pw, (right_r.bottom() - 24.0 - facts_top).max(120.0));
        self.draw_facts_table(facts_r, sel, 36.0);
    }

    pub fn draw_shelf(&mut self, frame: &Nx2ShelfFrame) {
        let count = frame.item_count.max(0) as usize;
        let items = if count > 0 && !frame.items.is_null() {
            unsafe { core::slice::from_raw_parts(frame.items, count) }
        } else {
            &[]
        };
        let sel_idx = if !items.is_empty() {
            (frame.selected_index.max(0) as usize).min(items.len() - 1)
        } else {
            0
        };
        let sel_icon_key = items.get(sel_idx).map(|it| it.tex_key).unwrap_or(0);
        let has_backdrop = self.tex_id(frame.hero_tex_key).is_some() || self.tex_id(sel_icon_key).is_some();
        self.pal = self.pal.with_accent(frame.accent_rgb, self.theme.light != 0, has_backdrop);
        self.draw_bg_with_backdrop(frame.hero_tex_key, sel_icon_key);

        // 1. Top Bar: [L] Tab1 Tab2 ... [R] on left, Status pill on right ([RS] <Layout> lives only in bottom bar)
        let status_w = self.draw_top_status_pill(CANVAS_W - MARGIN_X, TOP_Y, TOP_H);
        self.draw_top_view_bar(frame, CANVAS_W - MARGIN_X - status_w - 16.0);

        // 2. Dispatch active modern layout mode
        match frame.layout_mode {
            1 => self.draw_shelf_compact(frame, items, sel_idx),
            2 => self.draw_shelf_docket(frame, items, sel_idx),
            3 => self.draw_shelf_carousel(frame, items, sel_idx),
            4 => self.draw_shelf_list(frame, items, sel_idx),
            _ => self.draw_shelf_grid(frame, items, sel_idx),
        }

        // 3. Unified Bottom Control Hints Bar across all 5 views
        let sel_is_folder = items.get(sel_idx).map(|it| it.is_folder != 0).unwrap_or(false);
        self.draw_shelf_controls(frame, sel_is_folder);
    }

    fn draw_banner(&mut self, x: f32, y: f32, w: f32, b: &Nx2Banner) -> f32 {
        if b.tone == 0 {
            return 0.0;
        }
        let title = unsafe { cstr(b.title) };
        let body = unsafe { cstr(b.body) };
        if title.is_empty() && body.is_empty() {
            return 0.0;
        }
        let (bg, fg) = match b.tone {
            3 => (self.pal.error_bg, self.pal.error),
            2 => (self.pal.warn_bg, self.pal.warn),
            _ => (self.pal.info_bg, self.pal.accent),
        };
        let body_lines = if body.is_empty() {
            0
        } else {
            self.fonts.layout_lines(body, 14.5, 0.0, FontWeight::Medium, w - 34.0, 3).len()
        };
        let h = 24.0 + (if title.is_empty() { 0.0 } else { 22.0 }) + (body_lines as f32 * 20.0);
        self.dl.stroked_rect(Rect::new(x, y, w, h), 14.0, bg, fg.with_alpha(0.45), 1.25);
        let mut cy = y + 12.0;
        if !title.is_empty() {
            self.dl.text_weighted(title, x + 17.0, cy, 15.5, 0.0, FontWeight::ExtraBold, fg, w - 34.0, 1, TextAlign::Left);
            cy += 22.0;
        }
        if !body.is_empty() {
            self.dl.text_weighted(body, x + 17.0, cy, 14.5, 0.0, FontWeight::Medium, self.pal.text.with_alpha(0.92), w - 34.0, 3, TextAlign::Left);
        }
        h + 10.0
    }

    fn draw_row_item(&mut self, r: Rect, row: &Nx2Row, focused: bool, idx: i32, list_cursor: i32) {
        let label = unsafe { cstr(row.label) };
        let value = unsafe { cstr(row.value) };

        if row.primary != 0 {
            let fill = if focused { self.pal.accent } else { self.pal.accent_soft };
            let fg = if focused { self.pal.accent_on } else { self.pal.accent };
            self.dl.stroked_rect(r, 15.0, fill, self.pal.accent.with_alpha(if focused { 1.0 } else { 0.55 }), if focused { 0.0 } else { 1.5 });
            let ty = self.fonts.center_y_in(r.y, r.h, 18.0, FontWeight::ExtraBold);
            self.dl.text_weighted(label, r.x + 20.0, ty, 18.0, 0.0, FontWeight::ExtraBold, fg, r.w - 40.0, 1, TextAlign::Center);
        } else {
            if focused {
                self.dl.rect(r, 14.0, self.pal.raised);
                self.dl.rect(r, 14.0, self.pal.accent_soft);
                self.dl.stroked_rect(
                    Rect::new(r.x - 2.5, r.y - 2.5, r.w + 5.0, r.h + 5.0),
                    16.5,
                    Color::rgba_u8(0, 0, 0, 0),
                    self.pal.accent.with_alpha(0.22),
                    3.5,
                );
                self.dl.stroked_rect(r, 14.0, Color::rgba_u8(0, 0, 0, 0), self.pal.accent, 2.5);
            } else {
                self.dl.stroked_rect(r, 14.0, self.pal.raised.with_alpha(0.72), self.pal.border.with_alpha(0.55), 1.0);
            }
            let fg = self.pal.text;
            let vfg = if focused { self.pal.text } else { self.pal.text_dim };

            let mut tx = r.x + 20.0;
            if row.check != 0 {
                self.dl.rect(Rect::new(tx, r.y + (r.h - 10.0) * 0.5, 10.0, 10.0), 5.0, self.pal.ready);
                tx += 20.0;
            }
            let max_lw = if value.is_empty() { r.w - 40.0 } else { r.w * 0.58 };
            let ty = self.fonts.center_y_in(r.y, r.h, 17.5, FontWeight::SemiBold);
            self.dl.text_weighted(label, tx, ty, 17.5, 0.0, FontWeight::SemiBold, fg, max_lw, 1, TextAlign::Left);

            // Real Cocoon toggle switches for boolean values!
            let is_on = value.eq_ignore_ascii_case("On") || value.eq_ignore_ascii_case("Shown");
            let is_off = value.eq_ignore_ascii_case("Off") || value.eq_ignore_ascii_case("Hidden");
            if is_on || is_off {
                let sw = Rect::new(r.right() - 68.0, r.y + (r.h - 28.0) * 0.5, 50.0, 28.0);
                self.draw_toggle_switch(sw, is_on, false);
            } else if !value.is_empty() {
                if row.arrows != 0 {
                    let vstr = format!("<  {}  >", value);
                    let vw = self.fonts.measure_line(&vstr, 15.5, 0.0, FontWeight::SemiBold).min(r.w * 0.40);
                    let cr = Rect::new(r.right() - vw - 36.0, r.y + 10.0, vw + 22.0, r.h - 20.0);
                    self.dl.rect(cr, cr.h * 0.5, self.pal.card);
                    let vy = self.fonts.center_y_in(cr.y, cr.h, 15.5, FontWeight::SemiBold);
                    self.dl.text_weighted(&vstr, cr.x + 6.0, vy, 15.5, 0.0, FontWeight::SemiBold, vfg, cr.w - 12.0, 1, TextAlign::Center);
                } else {
                    let vy = self.fonts.center_y_in(r.y, r.h, 16.0, FontWeight::Medium);
                    self.dl.text_weighted(value, r.x + r.w * 0.56, vy, 16.0, 0.0, FontWeight::Medium, vfg, r.w * 0.44 - 20.0, 1, TextAlign::Right);
                }
            }
        }
        if idx >= 0 {
            self.push_hit_row(r, idx, list_cursor);
        }
    }

    fn draw_top_tabs(&mut self, cats: &[Nx2Cat], x: f32, y: f32, max_w: f32) {
        let mut tx = x;
        let h = TOP_H;
        let (lkw, _) = self.draw_shoulder_cap(tx, y, h, "L");
        tx += lkw + 10.0;

        let r_cap_w = self.measure_shoulder_cap("R") + 10.0;
        let avail = (x + max_w - r_cap_w - tx).max(120.0);

        if !cats.is_empty() {
            let active_ci = cats.iter().position(|c| c.active != 0).unwrap_or(0);
            let mut labels: Vec<(&str, f32)> = Vec::with_capacity(cats.len());
            for c in cats {
                let name = unsafe { cstr(c.name) };
                let wt = if c.active != 0 { FontWeight::ExtraBold } else { FontWeight::SemiBold };
                let pw = self.fonts.measure_line(name, 15.0, 0.0, wt) + 30.0;
                labels.push((name, pw));
            }
            let mut lo = active_ci;
            let mut hi = active_ci;
            let mut used = labels[active_ci].1;
            loop {
                let mut grew = false;
                if hi + 1 < cats.len() && used + 8.0 + labels[hi + 1].1 <= avail {
                    hi += 1;
                    used += 8.0 + labels[hi].1;
                    grew = true;
                }
                if lo > 0 && used + 8.0 + labels[lo - 1].1 <= avail {
                    lo -= 1;
                    used += 8.0 + labels[lo].1;
                    grew = true;
                }
                if !grew {
                    break;
                }
            }
            for i in lo..=hi {
                let (name, pw) = labels[i];
                let is_active = cats[i].active != 0;
                let r = Rect::new(tx, y, pw, h);
                if is_active {
                    self.dl.rect(r, h * 0.5, self.pal.accent);
                } else {
                    self.dl.stroked_rect(r, h * 0.5, self.pal.card_soft, self.pal.border, 1.0);
                }
                let fg = if is_active { self.pal.accent_on } else { self.pal.text_dim };
                let wt = if is_active { FontWeight::ExtraBold } else { FontWeight::SemiBold };
                let ty = self.fonts.center_y_in(y, h, 15.0, wt);
                self.dl.text_weighted(name, r.x, ty, 15.0, 0.0, wt, fg, r.w, 1, TextAlign::Center);
                tx += pw + 8.0;
            }
        }
        let _ = self.draw_shoulder_cap(tx + 2.0, y, h, "R");
    }

    pub fn draw_two_col(&mut self, frame: &Nx2TwoColFrame) {
        if frame.is_game_sheet != 0 {
            let has_backdrop = self.tex_id(frame.hero_tex_key).is_some() || self.tex_id(frame.header_icon_key).is_some();
            self.pal = self.pal.with_accent(frame.accent_rgb, self.theme.light != 0, has_backdrop);
            self.draw_bg_with_backdrop(frame.hero_tex_key, frame.header_icon_key);
        } else {
            self.draw_bg();
        }

        let cats = if frame.cat_count > 0 && !frame.cats.is_null() {
            unsafe { core::slice::from_raw_parts(frame.cats, frame.cat_count as usize) }
        } else {
            &[]
        };
        let rows = if frame.row_count > 0 && !frame.rows.is_null() {
            unsafe { core::slice::from_raw_parts(frame.rows, frame.row_count as usize) }
        } else {
            &[]
        };
        let hints = if frame.hint_count > 0 && !frame.hints.is_null() {
            unsafe { core::slice::from_raw_parts(frame.hints, frame.hint_count as usize) }
        } else {
            &[]
        };

        // Top Bar with Back pill + Instant Horizontal Pill Tabs (`L`/`R`)
        let (bw, _) = self.draw_key_pill(MARGIN_X, TOP_Y, TOP_H, "B", "Back", false);
        let tab_x = MARGIN_X + bw + 18.0;
        let chip_val = unsafe { cstr(frame.header_chip_value) };
        let chip_reserve = if !chip_val.is_empty() { 260.0 } else { MARGIN_X };
        self.draw_top_tabs(cats, tab_x, TOP_Y, CANVAS_W - tab_x - chip_reserve);

        if !chip_val.is_empty() {
            let cw = self.fonts.measure_line(chip_val, 15.0, 0.0, FontWeight::SemiBold) + 34.0;
            let cr = Rect::new(CANVAS_W - MARGIN_X - cw, TOP_Y, cw, TOP_H);
            self.dl.stroked_rect(cr, TOP_H * 0.5, self.pal.card_soft, self.pal.border, 1.0);
            let cy = self.fonts.center_y_in(cr.y, cr.h, 15.0, FontWeight::SemiBold);
            self.dl.text_weighted(chip_val, cr.x, cy, 15.0, 0.0, FontWeight::SemiBold, self.pal.accent, cr.w, 1, TextAlign::Center);
        }

        if frame.is_game_sheet != 0 {
            // Cocoon Game Detail + Tabbed Config layout
            let left_r = Rect::new(MARGIN_X, CONTENT_Y, 456.0, CONTENT_H);
            self.draw_card(left_r, CARD_RAD);

            let icon_sz = 196.0;
            let icon_r = Rect::new(left_r.x + (left_r.w - icon_sz) * 0.5, left_r.y + 34.0, icon_sz, icon_sz);
            if let Some(icon) = self.tex_id(frame.header_icon_key) {
                self.dl.image_flat(icon, icon_r, 26.0, 1.0, 1.04, 0.0);
                self.dl.stroked_rect(icon_r, 26.0, Color::rgba_u8(0, 0, 0, 0), self.pal.border, 1.5);
            } else {
                self.dl.rect(icon_r, 26.0, self.pal.raised);
            }

            let htitle = unsafe { cstr(frame.header_title) };
            let hsub = unsafe { cstr(frame.header_sub) };
            let tw = left_r.w - 56.0;
            let mut cy = icon_r.bottom() + 24.0;
            self.dl.text_weighted(htitle, left_r.x + 28.0, cy, 26.0, -0.4, FontWeight::ExtraBold, self.pal.text, tw, 2, TextAlign::Center);
            let tlines = self.fonts.layout_lines(htitle, 26.0, -0.4, FontWeight::ExtraBold, tw, 2).len().max(1);
            cy += tlines as f32 * 32.0 + 8.0;
            if !hsub.is_empty() {
                self.dl.text_weighted(hsub, left_r.x + 28.0, cy, 15.5, 0.0, FontWeight::Medium, self.pal.text_dim, tw, 2, TextAlign::Center);
                let slines = self.fonts.layout_lines(hsub, 15.5, 0.0, FontWeight::Medium, tw, 2).len().max(1);
                cy += slines as f32 * 21.0 + 16.0;
            } else {
                cy += 8.0;
            }

            // Centered colorful pill row
            let hb = unsafe { cstr(frame.header_badge) };
            let hplat = Self::platform_label(hb, false);
            let hm1 = unsafe { cstr(frame.header_meta1) };
            let hm2 = unsafe { cstr(frame.header_meta2) };
            let mut pills_w = 0.0f32;
            let mut pcount = 0usize;
            for p in [hplat.as_str(), hm1, hm2] {
                if !p.is_empty() {
                    pills_w += self.fonts.measure_line(p, 14.5, 0.2, FontWeight::ExtraBold) + 24.0;
                    pcount += 1;
                }
            }
            if pcount > 1 {
                pills_w += (pcount - 1) as f32 * 8.0;
            }
            let mut px = left_r.x + ((left_r.w - pills_w) * 0.5).max(24.0);
            if !hplat.is_empty() {
                let tc = self.pal.tone_color(frame.header_platform_tone);
                px += self.draw_tag_pill(px, cy, 30.0, &hplat, tc.with_alpha(0.24), tc) + 8.0;
            }
            if !hm1.is_empty() {
                px += self.draw_tag_pill(px, cy, 30.0, hm1, self.pal.raised, self.pal.text_dim) + 8.0;
            }
            if !hm2.is_empty() {
                let _ = self.draw_tag_pill(px, cy, 30.0, hm2, self.pal.raised, self.pal.text_dim);
            }

            // Warnings inside left card
            let mut by = cy + 48.0;
            by += self.draw_banner(left_r.x + 24.0, by, left_r.w - 48.0, &frame.banner);
            let _ = self.draw_banner(left_r.x + 24.0, by, left_r.w - 48.0, &frame.banner2);

            // Prominent Start Game CTA at bottom of left card
            let cta_r = Rect::new(left_r.x + 24.0, left_r.bottom() - 80.0, left_r.w - 48.0, 56.0);
            if frame.has_pinned_cta != 0 {
                self.draw_row_item(cta_r, &frame.pinned_cta, frame.pinned_focused != 0, rows.len() as c_int, frame.cursor);
            } else {
                self.dl.rect(cta_r, 16.0, self.pal.accent);
                let kw = self.fonts.measure_line("+", 14.0, 0.0, FontWeight::ExtraBold) + 18.0;
                let lw = self.fonts.measure_line("Start Game", 18.0, 0.0, FontWeight::ExtraBold);
                let sx = cta_r.x + (cta_r.w - (kw + 10.0 + lw)) * 0.5;
                let kr = Rect::new(sx, cta_r.y + (cta_r.h - 26.0) * 0.5, kw, 26.0);
                self.dl.rect(kr, 13.0, self.pal.accent_on.with_alpha(0.18));
                let ky = self.fonts.center_y_in(kr.y, kr.h, 14.0, FontWeight::ExtraBold);
                self.dl.text_weighted("+", kr.x, ky, 14.0, 0.0, FontWeight::ExtraBold, self.pal.accent_on, kr.w, 1, TextAlign::Center);
                let ty = self.fonts.center_y_in(cta_r.y, cta_r.h, 18.0, FontWeight::ExtraBold);
                self.dl.text_weighted("Start Game", kr.right() + 10.0, ty, 18.0, 0.0, FontWeight::ExtraBold, self.pal.accent_on, 0.0, 1, TextAlign::Left);
                self.push_hit_action(cta_r, "play");
            }

            // Right Panel: crisp spacious rows + help card + footer facts
            let right_r = Rect::new(512.0, CONTENT_Y, CANVAS_W - MARGIN_X - 512.0, CONTENT_H);
            self.draw_card(right_r, CARD_RAD);
            self.draw_panel_rows(right_r, rows, frame.cursor, unsafe { cstr(frame.help_text) }, frame);
        } else {
            // Cocoon Full-Width Top-Tabbed Settings Card (zero wasted sidebar!)
            let card_r = Rect::new(MARGIN_X, CONTENT_Y, CANVAS_W - MARGIN_X * 2.0, CONTENT_H);
            self.draw_card(card_r, CARD_RAD);
            self.draw_panel_rows(card_r, rows, frame.cursor, unsafe { cstr(frame.help_text) }, frame);
        }

        self.draw_hint_bar(hints);
    }

    fn draw_panel_rows(&mut self, card: Rect, rows: &[Nx2Row], cursor: c_int, help_text: &str, frame: &Nx2TwoColFrame) {
        let rx = card.x + 26.0;
        let rw = card.w - 52.0;
        let top = card.y + 24.0;
        let footer_count = frame.footer_count.max(0) as usize;
        let footer_h = if footer_count > 0 { 26.0 + footer_count as f32 * 24.0 } else { 0.0 };
        let help_h = if !help_text.is_empty() { 88.0 } else { 14.0 };
        let bottom = card.bottom() - 20.0 - footer_h - help_h;

        let row_h = 56.0;
        let row_gap = 8.0;
        let visible = (((bottom - top) / (row_h + row_gap)) as usize).max(2);
        let anchor = if cursor >= 0 { cursor as usize } else { 0 };
        let first = if rows.len() <= visible {
            0
        } else {
            anchor.saturating_sub(visible / 2).min(rows.len() - visible)
        };
        for (i, row) in rows.iter().enumerate().skip(first).take(visible) {
            let ry = top + (i - first) as f32 * (row_h + row_gap);
            let focused = frame.pinned_focused == 0 && i as c_int == cursor;
            self.draw_row_item(Rect::new(rx, ry, rw, row_h), row, focused, i as c_int, cursor);
        }

        if rows.len() > visible {
            let track_h = (visible as f32) * (row_h + row_gap) - row_gap;
            let thumb_h = (track_h * (visible as f32 / rows.len() as f32)).max(32.0);
            let max_first = (rows.len() - visible).max(1) as f32;
            let thumb_y = top + (track_h - thumb_h) * (first as f32 / max_first);
            self.dl.rect(Rect::new(rx + rw + 8.0, top, 5.0, track_h), 2.5, self.pal.text.with_alpha(0.08));
            self.dl.rect(Rect::new(rx + rw + 8.0, thumb_y, 5.0, thumb_h), 2.5, self.pal.accent.with_alpha(0.75));
        }

        if !help_text.is_empty() {
            let hy = bottom + 8.0;
            self.dl.rect(Rect::new(rx, hy, rw, 74.0), 14.0, self.pal.raised.with_alpha(0.65));
            self.dl.text_weighted(help_text, rx + 18.0, hy + 13.0, 15.0, 0.0, FontWeight::Medium, self.pal.text_dim, rw - 36.0, 3, TextAlign::Left);
        }

        if footer_count > 0 && !frame.footer_lines.is_null() && !frame.footer_values.is_null() {
            let mut fy = card.bottom() - 14.0 - footer_h + 12.0;
            self.dl.rect(Rect::new(rx, fy - 10.0, rw, 1.0), 0.0, self.pal.sep);
            for i in 0..footer_count {
                let k = unsafe { cstr(*frame.footer_lines.add(i)) };
                let v = unsafe { cstr(*frame.footer_values.add(i)) };
                let warn = !frame.footer_warn.is_null() && unsafe { *frame.footer_warn.add(i) } != 0;
                self.dl.text_weighted(k, rx + 6.0, fy, 13.5, 0.0, FontWeight::SemiBold, self.pal.text_faint, 130.0, 1, TextAlign::Left);
                self.dl.text_weighted(v, rx + 144.0, fy, 13.5, 0.0, FontWeight::Medium, if warn { self.pal.warn } else { self.pal.text_dim }, rw - 150.0, 1, TextAlign::Left);
                fy += 23.0;
            }
        }
    }

    pub fn draw_list(&mut self, frame: &Nx2ListFrame) {
        self.draw_bg();

        let (bw, _) = self.draw_key_pill(MARGIN_X, TOP_Y, TOP_H, "B", "Back", false);
        let mut hx = MARGIN_X + bw + 18.0;
        if let Some(icon) = self.tex_id(frame.header_icon_key) {
            let ir = Rect::new(hx, TOP_Y + 1.0, 38.0, 38.0);
            self.dl.image_flat(icon, ir, 10.0, 1.0, 1.02, 0.0);
            self.dl.stroked_rect(ir, 10.0, Color::rgba_u8(0, 0, 0, 0), self.pal.border, 1.0);
            hx += 50.0;
        }
        let title = unsafe { cstr(frame.title) };
        let subtitle = unsafe { cstr(frame.subtitle) };
        let right_meta = unsafe { cstr(frame.right_meta) };
        let ty = self.fonts.center_y_in(TOP_Y, TOP_H, 26.0, FontWeight::ExtraBold);
        self.dl.text_weighted(title, hx, ty, 26.0, -0.4, FontWeight::ExtraBold, self.pal.text, 680.0, 1, TextAlign::Left);
        if !subtitle.is_empty() {
            let sw = self.fonts.measure_line(title, 26.0, -0.4, FontWeight::ExtraBold).min(680.0);
            let sy = self.fonts.center_y_in(TOP_Y, TOP_H, 16.0, FontWeight::SemiBold);
            self.dl.text_weighted(subtitle, hx + sw + 16.0, sy, 16.0, 0.0, FontWeight::SemiBold, self.pal.accent, 380.0, 1, TextAlign::Left);
        }
        if !right_meta.is_empty() {
            let rw = self.fonts.measure_line(right_meta, 15.0, 0.0, FontWeight::SemiBold) + 30.0;
            let rr = Rect::new(CANVAS_W - MARGIN_X - rw, TOP_Y, rw, TOP_H);
            self.dl.stroked_rect(rr, TOP_H * 0.5, self.pal.card_soft, self.pal.border, 1.0);
            let ry = self.fonts.center_y_in(rr.y, rr.h, 15.0, FontWeight::SemiBold);
            self.dl.text_weighted(right_meta, rr.x, ry, 15.0, 0.0, FontWeight::SemiBold, self.pal.text_dim, rr.w, 1, TextAlign::Center);
        } else {
            self.draw_top_status_pill(CANVAS_W - MARGIN_X, TOP_Y, TOP_H);
        }

        let card_r = Rect::new(MARGIN_X, CONTENT_Y, CANVAS_W - MARGIN_X * 2.0, CONTENT_H);
        self.draw_card(card_r, CARD_RAD);
        let rx = card_r.x + 26.0;
        let rw = card_r.w - 52.0;
        let mut top = card_r.y + 24.0;
        top += self.draw_banner(rx, top, rw, &frame.banner);

        let help_text = unsafe { cstr(frame.help_text) };
        let help_h = if !help_text.is_empty() { 88.0 } else { 14.0 };
        let bottom = card_r.bottom() - 20.0 - help_h;

        let rows = if frame.row_count > 0 && !frame.rows.is_null() {
            unsafe { core::slice::from_raw_parts(frame.rows, frame.row_count as usize) }
        } else {
            &[]
        };
        if rows.is_empty() {
            let empty = unsafe { cstr(frame.empty_text) };
            let ey = self.fonts.center_y_in(top, bottom - top, 20.0, FontWeight::Medium);
            self.dl.text_weighted(if empty.is_empty() { "Nothing to show." } else { empty }, rx, ey, 20.0, 0.0, FontWeight::Medium, self.pal.text_dim, rw, 2, TextAlign::Center);
        } else {
            let row_h = 56.0;
            let row_gap = 8.0;
            let visible = (((bottom - top) / (row_h + row_gap)) as usize).max(2);
            let anchor = if frame.cursor >= 0 { frame.cursor as usize } else { 0 };
            let first = if rows.len() <= visible { 0 } else { anchor.saturating_sub(visible / 2).min(rows.len() - visible) };
            for (i, row) in rows.iter().enumerate().skip(first).take(visible) {
                let ry = top + (i - first) as f32 * (row_h + row_gap);
                self.draw_row_item(Rect::new(rx, ry, rw, row_h), row, i as c_int == frame.cursor, i as c_int, frame.cursor);
            }
            if rows.len() > visible {
                let track_h = (visible as f32) * (row_h + row_gap) - row_gap;
                let thumb_h = (track_h * (visible as f32 / rows.len() as f32)).max(32.0);
                let max_first = (rows.len() - visible).max(1) as f32;
                let thumb_y = top + (track_h - thumb_h) * (first as f32 / max_first);
                self.dl.rect(Rect::new(rx + rw + 8.0, top, 5.0, track_h), 2.5, self.pal.text.with_alpha(0.08));
                self.dl.rect(Rect::new(rx + rw + 8.0, thumb_y, 5.0, thumb_h), 2.5, self.pal.accent.with_alpha(0.75));
            }
        }
        if !help_text.is_empty() {
            let hy = bottom + 8.0;
            self.dl.rect(Rect::new(rx, hy, rw, 74.0), 14.0, self.pal.raised.with_alpha(0.65));
            self.dl.text_weighted(help_text, rx + 18.0, hy + 13.0, 15.0, 0.0, FontWeight::Medium, self.pal.text_dim, rw - 36.0, 3, TextAlign::Left);
        }

        let hints = if frame.hint_count > 0 && !frame.hints.is_null() {
            unsafe { core::slice::from_raw_parts(frame.hints, frame.hint_count as usize) }
        } else {
            &[]
        };
        self.draw_hint_bar(hints);
    }

    pub fn draw_transfer(&mut self, frame: &Nx2TransferFrame) {
        self.draw_bg();
        let (bw, _) = self.draw_key_pill(MARGIN_X, TOP_Y, TOP_H, "B", "Back", false);
        let ty = self.fonts.center_y_in(TOP_Y, TOP_H, 28.0, FontWeight::ExtraBold);
        self.dl.text_weighted("Transfer Hub", MARGIN_X + bw + 18.0, ty, 28.0, -0.4, FontWeight::ExtraBold, self.pal.text, 600.0, 1, TextAlign::Left);
        self.draw_top_status_pill(CANVAS_W - MARGIN_X, TOP_Y, TOP_H);

        let gap = 24.0;
        let card_w = (CANVAS_W - MARGIN_X * 2.0 - gap) * 0.5;
        let card_y = CONTENT_Y;
        let card_h = CONTENT_H;

        // Left: USB MTP Card
        let lr = Rect::new(MARGIN_X, card_y, card_w, card_h);
        self.draw_card(lr, CARD_RAD);

        let (badge_text, badge_col, mtp_desc) = match self.mtp.state {
            0 if self.mtp.active != 0 => ("STARTING", self.pal.accent, "Initializing Switch 2 USB device service..."),
            0 => ("OFF", self.pal.text_faint, "Press Y to expose the SD card over USB-C."),
            1 => ("WAITING FOR CABLE", self.pal.amber, "Plug USB-C into your Mac/PC or open nx2-flow Companion."),
            2 => ("CONNECTED", self.pal.ready, "USB link ready. Waiting for host session."),
            3 => ("SESSION OPEN", self.pal.ready, "Host connected! Browse or copy files freely."),
            4 => ("TRANSFERRING", self.pal.ready, "Streaming files over USB-C."),
            5 => ("ERROR", self.pal.error, "USB MTP encountered an error. Press Y to retry."),
            _ => ("IDLE", self.pal.text_dim, "USB MTP idle."),
        };

        self.dl.text_weighted("USB MTP", lr.x + 30.0, lr.y + 28.0, 26.0, -0.3, FontWeight::ExtraBold, self.pal.text, 300.0, 1, TextAlign::Left);
        let b_w = self.fonts.measure_line(badge_text, 13.5, 0.4, FontWeight::ExtraBold) + 26.0;
        let _ = self.draw_tag_pill(lr.right() - 30.0 - b_w, lr.y + 28.0, 32.0, badge_text, badge_col.with_alpha(0.20), badge_col);
        self.dl.text_weighted(mtp_desc, lr.x + 30.0, lr.y + 78.0, 16.5, 0.0, FontWeight::Medium, self.pal.text_dim, lr.w - 60.0, 2, TextAlign::Left);

        let bar_w = lr.w - 60.0;
        let bar_y = lr.y + 216.0;
        let mtp_file = cstr_bytes(&self.mtp.current_file);
        let mtp_err = cstr_bytes(&self.mtp.error_msg);
        if !mtp_err.is_empty() && self.mtp.state == 5 {
            self.dl.stroked_rect(Rect::new(lr.x + 30.0, lr.y + 132.0, bar_w, 56.0), 12.0, self.pal.error_bg, self.pal.error.with_alpha(0.45), 1.0);
            self.dl.text_weighted(mtp_err, lr.x + 46.0, lr.y + 150.0, 15.0, 0.0, FontWeight::SemiBold, self.pal.error, bar_w - 32.0, 2, TextAlign::Left);
        }
        let active_name = if self.mtp.state == 4 && !mtp_file.is_empty() {
            format!("{}{}", if self.mtp.dir == 1 { "Sending: " } else { "Receiving: " }, mtp_file)
        } else {
            String::from("SD Card Storage (sdmc:/)")
        };
        self.dl.text_weighted(&active_name, lr.x + 30.0, bar_y - 32.0, 17.0, 0.0, FontWeight::SemiBold, self.pal.text, bar_w, 1, TextAlign::Left);
        self.dl.rect(Rect::new(lr.x + 30.0, bar_y, bar_w, 16.0), 8.0, self.pal.raised);
        let is_xfer = self.mtp.state == 4;
        let has_known_total = self.mtp.current_total > 0 && self.mtp.current_total != u64::MAX;
        if is_xfer {
            let amt = if has_known_total {
                let frac = (self.mtp.current_done as f64 / self.mtp.current_total as f64).clamp(0.0, 1.0) as f32;
                self.dl.rect(Rect::new(lr.x + 30.0, bar_y, (bar_w * frac).max(16.0), 16.0), 8.0, self.pal.ready);
                format!("{} / {}  ({}%)", human_size(self.mtp.current_done), human_size(self.mtp.current_total), (frac * 100.0) as i32)
            } else {
                let raw = self.theme.time_sec.max(0.0) * 0.65;
                let t = raw - (raw as u32 as f32);
                let pos = if t < 0.5 { t * 2.0 } else { (1.0 - t) * 2.0 };
                let seg_w = bar_w * 0.28;
                let seg_x = lr.x + 30.0 + (bar_w - seg_w) * pos;
                self.dl.rect(Rect::new(seg_x, bar_y, seg_w, 16.0), 8.0, self.pal.ready);
                if self.mtp.dir == 1 {
                    format!("{} sent", human_size(self.mtp.current_done))
                } else {
                    format!("{} received", human_size(self.mtp.current_done))
                }
            };
            self.dl.text_weighted(&amt, lr.x + 30.0, bar_y + 26.0, 15.5, 0.0, FontWeight::Medium, self.pal.text, bar_w * 0.65, 1, TextAlign::Left);
            if self.mtp.speed_bps > 0 {
                let spd = format_speed(self.mtp.speed_bps);
                self.dl.text_weighted(&spd, lr.x + 30.0 + bar_w * 0.65, bar_y + 26.0, 15.5, 0.0, FontWeight::SemiBold, self.pal.ready, bar_w * 0.35, 1, TextAlign::Right);
            }
        }

        // 3-Tile Live Transfer Stats Strip (SPEED / REMAINING / ELAPSED)
        let tile_y = lr.y + 284.0;
        let tile_h = 84.0;
        let tile_gap = 12.0;
        let tile_w = (bar_w - tile_gap * 2.0) / 3.0;
        let (speed_val, speed_col) = if is_xfer && self.mtp.speed_bps > 0 {
            (format_speed(self.mtp.speed_bps), self.pal.ready)
        } else {
            (String::from("—"), self.pal.text_dim)
        };
        let (rem_val, rem_col) = if is_xfer && has_known_total && self.mtp.speed_bps > 0 {
            let rem = self.mtp.current_total.saturating_sub(self.mtp.current_done);
            (format_duration(rem / self.mtp.speed_bps), self.pal.text)
        } else if is_xfer && !has_known_total {
            (String::from("Unknown"), self.pal.text_dim)
        } else {
            (String::from("—"), self.pal.text_dim)
        };
        let (elap_val, elap_col) = if is_xfer {
            (format_duration(self.mtp.elapsed_ms / 1000), self.pal.text)
        } else {
            (String::from("—"), self.pal.text_dim)
        };
        let tiles: [(&str, &str, Color); 3] = [
            ("SPEED", &speed_val, speed_col),
            ("REMAINING", &rem_val, rem_col),
            ("ELAPSED", &elap_val, elap_col),
        ];
        for (i, (lbl, val, vcol)) in tiles.iter().enumerate() {
            let tr = Rect::new(lr.x + 30.0 + i as f32 * (tile_w + tile_gap), tile_y, tile_w, tile_h);
            self.dl.rect(tr, 14.0, self.pal.raised.with_alpha(0.75));
            self.dl.text_weighted(*lbl, tr.x + 16.0, tr.y + 14.0, 11.5, 0.6, FontWeight::ExtraBold, self.pal.text_faint, tr.w - 32.0, 1, TextAlign::Left);
            self.dl.text_weighted(*val, tr.x + 16.0, tr.y + 38.0, 22.0, -0.3, FontWeight::ExtraBold, *vcol, tr.w - 32.0, 1, TextAlign::Left);
        }

        let stats_r = Rect::new(lr.x + 30.0, lr.y + 384.0, bar_w, 118.0);
        self.dl.rect(stats_r, 16.0, self.pal.raised.with_alpha(0.75));
        self.dl.text_weighted("SESSION TOTALS", stats_r.x + 22.0, stats_r.y + 18.0, 13.0, 0.6, FontWeight::ExtraBold, self.pal.text_faint, bar_w - 44.0, 1, TextAlign::Left);
        let mtp_totals = format!("{} files  ·  {}", self.mtp.total_files, human_size(self.mtp.total_bytes));
        self.dl.text_weighted(&mtp_totals, stats_r.x + 22.0, stats_r.y + 42.0, 26.0, -0.3, FontWeight::ExtraBold, self.pal.text, bar_w - 44.0, 1, TextAlign::Left);
        let speed_note = if self.mtp.usb_mps >= 1024 {
            "USB 3.0 SuperSpeed  ·  VID 057E · PID 201D"
        } else if self.mtp.usb_mps >= 512 {
            "USB 2.0 High-Speed  ·  VID 057E · PID 201D"
        } else if self.mtp.usb_mps > 0 {
            "USB Full-Speed  ·  VID 057E · PID 201D"
        } else {
            "VID 057E · PID 201D · Direct usb:ds"
        };
        self.dl.text_weighted(speed_note, stats_r.x + 22.0, stats_r.y + 82.0, 14.5, 0.0, FontWeight::Medium, self.pal.text_dim, bar_w - 44.0, 1, TextAlign::Left);

        // Right: Wi-Fi Receiver Card
        let wr = Rect::new(lr.right() + gap, card_y, card_w, card_h);
        self.draw_card(wr, 22.0);
        self.dl.text_weighted("Wi-Fi Receiver", wr.x + 30.0, wr.y + 28.0, 26.0, -0.3, FontWeight::ExtraBold, self.pal.text, 300.0, 1, TextAlign::Left);

        let address = unsafe { cstr(frame.address) };
        if address.is_empty() {
            self.dl.text_weighted("Not connected to Wi-Fi", wr.x + 30.0, wr.y + 82.0, 24.0, 0.0, FontWeight::ExtraBold, self.pal.error, bar_w, 1, TextAlign::Left);
        } else {
            self.dl.text_weighted("SEND TO ADDRESS", wr.x + 30.0, wr.y + 78.0, 12.5, 0.6, FontWeight::ExtraBold, self.pal.text_faint, bar_w, 1, TextAlign::Left);
            self.dl.text_weighted(address, wr.x + 30.0, wr.y + 98.0, 38.0, -0.5, FontWeight::ExtraBold, self.pal.accent, bar_w, 1, TextAlign::Left);
            let port_txt = format!("Port {}", frame.port);
            self.dl.text_weighted(&port_txt, wr.x + 30.0, wr.y + 148.0, 17.0, 0.0, FontWeight::SemiBold, self.pal.text_dim, bar_w, 1, TextAlign::Left);
        }

        let net_status = unsafe { cstr(frame.net_status) };
        self.dl.text_weighted(net_status, wr.x + 30.0, bar_y - 32.0, 17.0, 0.0, FontWeight::SemiBold, self.pal.text, bar_w, 1, TextAlign::Left);
        self.dl.rect(Rect::new(wr.x + 30.0, bar_y, bar_w, 16.0), 8.0, self.pal.raised);
        if frame.net_busy != 0 && frame.net_total > 0 {
            let frac = (frame.net_done as f64 / frame.net_total as f64).clamp(0.0, 1.0) as f32;
            self.dl.rect(Rect::new(wr.x + 30.0, bar_y, (bar_w * frac).max(16.0), 16.0), 8.0, self.pal.accent);
            let amt = format!("{} / {}  ({}%)", human_size(frame.net_done), human_size(frame.net_total), (frac * 100.0) as i32);
            self.dl.text_weighted(&amt, wr.x + 30.0, bar_y + 26.0, 15.5, 0.0, FontWeight::Medium, self.pal.text, bar_w * 0.52, 1, TextAlign::Left);
            let pace = if frame.net_speed_bps > 1024.0 && frame.net_total > frame.net_done {
                let eta = ((frame.net_total - frame.net_done) as f64 / frame.net_speed_bps as f64) as u64;
                format!("{}  ·  {} left", format_speed(frame.net_speed_bps as u64), format_duration(eta))
            } else {
                format_speed(frame.net_speed_bps.max(0.0) as u64)
            };
            self.dl.text_weighted(&pace, wr.x + 30.0 + bar_w * 0.52, bar_y + 26.0, 15.5, 0.0, FontWeight::SemiBold, self.pal.accent, bar_w * 0.48, 1, TextAlign::Right);
        }

        let log_r = Rect::new(wr.x + 30.0, wr.y + 318.0, bar_w, wr.h - 348.0);
        self.dl.rect(log_r, 16.0, self.pal.raised.with_alpha(0.75));
        let log_count = frame.log_count.max(0) as usize;
        if log_count > 0 && !frame.log_lines.is_null() {
            let mut ly = log_r.y + 18.0;
            for i in 0..log_count {
                if ly > log_r.bottom() - 24.0 {
                    break;
                }
                self.dl.text_weighted(unsafe { cstr(*frame.log_lines.add(i)) }, log_r.x + 18.0, ly, 14.0, 0.0, FontWeight::Medium, self.pal.text_dim, bar_w - 36.0, 1, TextAlign::Left);
                ly += 24.0;
            }
        } else {
            self.dl.text_weighted("Recent Wi-Fi transfers appear here.", log_r.x + 18.0, log_r.y + 20.0, 15.0, 0.0, FontWeight::Medium, self.pal.text_faint, bar_w - 36.0, 1, TextAlign::Left);
        }

        let hints = if frame.hint_count > 0 && !frame.hints.is_null() {
            unsafe { core::slice::from_raw_parts(frame.hints, frame.hint_count as usize) }
        } else {
            &[]
        };
        self.draw_hint_bar(hints);
    }

    pub fn draw_log(&mut self, frame: &Nx2LogFrame) {
        self.draw_bg();
        let (bw, _) = self.draw_key_pill(MARGIN_X, TOP_Y, TOP_H, "B", "Back", false);
        let title = unsafe { cstr(frame.title) };
        let meta = unsafe { cstr(frame.meta) };
        let ty = self.fonts.center_y_in(TOP_Y, TOP_H, 26.0, FontWeight::ExtraBold);
        self.dl.text_weighted(title, MARGIN_X + bw + 18.0, ty, 26.0, -0.3, FontWeight::ExtraBold, if frame.is_warning != 0 { self.pal.warn } else { self.pal.text }, 600.0, 1, TextAlign::Left);
        if !meta.is_empty() {
            self.dl.text_weighted(meta, CANVAS_W - MARGIN_X - 600.0, ty + 4.0, 15.5, 0.0, FontWeight::Medium, self.pal.text_dim, 600.0, 1, TextAlign::Right);
        }

        let card_r = Rect::new(MARGIN_X, CONTENT_Y, CANVAS_W - MARGIN_X * 2.0, CONTENT_H);
        self.draw_card(card_r, CARD_RAD);
        let pane = Rect::new(card_r.x + 22.0, card_r.y + 22.0, card_r.w - 44.0, card_r.h - 74.0);
        self.dl.rect(pane, 14.0, self.pal.bg.with_alpha(0.75));

        let count = frame.line_count.max(0) as usize;
        if count > 0 && !frame.lines.is_null() {
            let mut ly = pane.y + 16.0;
            for i in 0..count {
                if ly > pane.bottom() - 22.0 {
                    break;
                }
                let tone = if !frame.line_tones.is_null() { unsafe { *frame.line_tones.add(i) } } else { 0 };
                let col = match tone {
                    1 => self.pal.accent,
                    2 => self.pal.warn,
                    3 => self.pal.error,
                    4 => self.pal.text_faint,
                    _ => self.pal.text,
                };
                self.dl.text_weighted(unsafe { cstr(*frame.lines.add(i)) }, pane.x + 18.0, ly, 15.5, 0.0, FontWeight::Medium, col, pane.w - 46.0, 1, TextAlign::Left);
                ly += 25.0;
            }
        }
        if frame.total_lines > frame.visible_lines && frame.visible_lines > 0 {
            let track_h = pane.h - 28.0;
            let thumb_h = (track_h * (frame.visible_lines as f32 / frame.total_lines as f32)).max(32.0);
            let max_s = (frame.total_lines - frame.visible_lines).max(1) as f32;
            let thumb_y = pane.y + 14.0 + (track_h - thumb_h) * (frame.scroll.max(0) as f32 / max_s).clamp(0.0, 1.0);
            self.dl.rect(Rect::new(pane.right() - 12.0, pane.y + 14.0, 5.0, track_h), 2.5, self.pal.text.with_alpha(0.08));
            self.dl.rect(Rect::new(pane.right() - 12.0, thumb_y, 5.0, thumb_h), 2.5, self.pal.accent.with_alpha(0.75));
        }

        let fl = unsafe { cstr(frame.footer_left) };
        let fr = unsafe { cstr(frame.footer_right) };
        self.dl.text_weighted(fl, card_r.x + 26.0, card_r.bottom() - 36.0, 14.0, 0.0, FontWeight::Medium, self.pal.text_faint, card_r.w * 0.65, 1, TextAlign::Left);
        self.dl.text_weighted(fr, card_r.x + card_r.w * 0.65, card_r.bottom() - 36.0, 14.0, 0.0, FontWeight::Medium, self.pal.text_dim, card_r.w * 0.35 - 26.0, 1, TextAlign::Right);

        let hints = if frame.hint_count > 0 && !frame.hints.is_null() {
            unsafe { core::slice::from_raw_parts(frame.hints, frame.hint_count as usize) }
        } else {
            &[]
        };
        self.draw_hint_bar(hints);
    }

    pub fn draw_progress(&mut self, frame: &Nx2ProgressFrame) {
        self.draw_bg();
        let w = 980.0;
        let h = 360.0;
        let r = Rect::new((CANVAS_W - w) * 0.5, (CANVAS_H - h) * 0.5 - 16.0, w, h);
        self.draw_card(r, 24.0);

        let mut tx = r.x + 38.0;
        if let Some(icon) = self.tex_id(frame.header_icon_key) {
            self.dl.image_flat(icon, Rect::new(tx, r.y + 34.0, 72.0, 72.0), 16.0, 1.0, 1.0, 0.0);
            tx += 92.0;
        } else if frame.fraction < 0.0 {
            self.draw_spinner(tx + 24.0, r.y + 70.0, 18.0, frame.seconds);
            tx += 68.0;
        }

        self.dl.text_weighted(unsafe { cstr(frame.title) }, tx, r.y + 34.0, 28.0, -0.3, FontWeight::ExtraBold, self.pal.text, r.right() - 38.0 - tx, 1, TextAlign::Left);
        self.dl.text_weighted(unsafe { cstr(frame.subtitle) }, tx, r.y + 74.0, 17.0, 0.0, FontWeight::SemiBold, self.pal.accent, r.right() - 38.0 - tx, 1, TextAlign::Left);
        self.dl.rect(Rect::new(r.x + 38.0, r.y + 126.0, w - 76.0, 1.25), 0.0, self.pal.sep);
        self.dl.text_weighted(unsafe { cstr(frame.stage) }, r.x + 38.0, r.y + 156.0, 21.0, 0.0, FontWeight::SemiBold, self.pal.text, w - 76.0, 1, TextAlign::Left);

        if frame.fraction >= 0.0 {
            let bx = r.x + 38.0;
            let by = r.y + 202.0;
            let bw = w - 76.0;
            let frac = frame.fraction.clamp(0.0, 1.0);
            self.dl.rect(Rect::new(bx, by, bw, 16.0), 8.0, self.pal.raised);
            if frac > 0.0 {
                self.dl.rect(Rect::new(bx, by, (bw * frac).max(16.0), 16.0), 8.0, self.pal.accent);
            }
            self.dl.text_weighted(unsafe { cstr(frame.detail) }, bx, by + 34.0, 17.5, 0.0, FontWeight::Medium, self.pal.text_dim, bw, 1, TextAlign::Left);
        } else {
            self.dl.text_weighted(unsafe { cstr(frame.detail) }, r.x + 38.0, r.y + 202.0, 17.5, 0.0, FontWeight::Medium, self.pal.text_dim, w - 76.0, 3, TextAlign::Left);
        }
        self.dl.text_weighted(unsafe { cstr(frame.path_text) }, r.x + 38.0, r.bottom() - 48.0, 14.5, 0.0, FontWeight::Medium, self.pal.text_faint, w - 76.0, 1, TextAlign::Left);

        let hints = if frame.hint_count > 0 && !frame.hints.is_null() {
            unsafe { core::slice::from_raw_parts(frame.hints, frame.hint_count as usize) }
        } else {
            &[]
        };
        self.draw_hint_bar(hints);
    }

    pub fn draw_fallback_rgba(&mut self) {
        self.dl.image_flat(TextureId(FALLBACK_SLOT as u32), Rect::new(0.0, 0.0, CANVAS_W, CANVAS_H), 0.0, 1.0, 1.0, 0.0);
    }

    pub fn draw_overlays(&mut self, ask: &Nx2Ask) {
        let mut right_overlay_x = CANVAS_W - MARGIN_X;
        if self.theme.show_fps != 0 {
            let txt = format!("{} fps · 1080p Rust", (self.theme.fps + 0.5) as i32);
            let fw = self.fonts.measure_line(&txt, 13.5, 0.0, FontWeight::SemiBold) + 22.0;
            let fr = Rect::new(right_overlay_x - fw, 66.0, fw, 26.0);
            self.dl.stroked_rect(fr, 13.0, self.pal.card.with_alpha(0.88), self.pal.border, 1.0);
            let ty = self.fonts.center_y_in(fr.y, fr.h, 13.5, FontWeight::SemiBold);
            self.dl.text_weighted(&txt, fr.x, ty, 13.5, 0.0, FontWeight::SemiBold, self.pal.accent, fr.w, 1, TextAlign::Center);
            right_overlay_x = fr.x - 10.0;
        }

        let loading = unsafe { cstr(self.theme.loading_line) };
        if !loading.is_empty() {
            let lw = self.fonts.measure_line(loading, 14.0, 0.0, FontWeight::SemiBold) + 52.0;
            let lr = Rect::new(right_overlay_x - lw, 64.0, lw, 30.0);
            self.dl.stroked_rect(lr, 15.0, self.pal.card_soft, self.pal.border, 1.0);
            self.draw_spinner(lr.x + 19.0, lr.y + 15.0, 7.0, self.theme.time_sec);
            let ty = self.fonts.center_y_in(lr.y, lr.h, 14.0, FontWeight::SemiBold);
            self.dl.text_weighted(loading, lr.x + 34.0, ty, 14.0, 0.0, FontWeight::SemiBold, self.pal.text_dim, 0.0, 1, TextAlign::Left);
        }

        if ask.active != 0 {
            self.dl.rect(Rect::new(0.0, 0.0, CANVAS_W, CANVAS_H), 0.0, Color::rgba_u8(0, 0, 0, 170));
            let mw = 860.0;
            let mh = 350.0;
            let mx = (CANVAS_W - mw) * 0.5;
            let my = (CANVAS_H - mh) * 0.5;
            let border = if ask.warning != 0 { self.pal.error.with_alpha(0.75) } else { self.pal.border };
            self.dl.stroked_rect(Rect::new(mx, my, mw, mh), 22.0, self.pal.card, border, 2.0);
            self.dl.text_weighted(unsafe { cstr(ask.title) }, mx + 36.0, my + 32.0, 26.0, -0.3, FontWeight::ExtraBold, if ask.warning != 0 { self.pal.error } else { self.pal.text }, mw - 72.0, 1, TextAlign::Left);
            self.dl.rect(Rect::new(mx + 36.0, my + 80.0, mw - 72.0, 1.25), 0.0, self.pal.sep);
            self.dl.text_weighted(unsafe { cstr(ask.text) }, mx + 36.0, my + 104.0, 18.0, 0.0, FontWeight::Medium, self.pal.text_dim, mw - 72.0, 5, TextAlign::Left);

            let yes = unsafe { cstr(ask.yes) };
            let extra = unsafe { cstr(ask.extra) };
            let no = unsafe { cstr(ask.no) };
            let mut bx = mx + mw - 36.0;
            let by = my + mh - 70.0;
            let bh = 44.0;
            if !no.is_empty() {
                bx -= self.measure_key_pill("B", no);
                let (_, r) = self.draw_key_pill(bx, by, bh, "B", no, false);
                self.push_hit_ask(r, 'b');
                bx -= 12.0;
            }
            if !extra.is_empty() {
                let k_ch = if ask.extra_is_y != 0 { 'y' } else { 'x' };
                let k_str = if ask.extra_is_y != 0 { "Y" } else { "X" };
                bx -= self.measure_key_pill(k_str, extra);
                let (_, r) = self.draw_key_pill(bx, by, bh, k_str, extra, yes.is_empty());
                self.push_hit_ask(r, k_ch);
                bx -= 12.0;
            }
            if !yes.is_empty() {
                bx -= self.measure_key_pill("A", yes);
                let (_, r) = self.draw_key_pill(bx, by, bh, "A", yes, true);
                self.push_hit_ask(r, 'a');
            }
        }

        let busy = unsafe { cstr(self.theme.busy) };
        if !busy.is_empty() {
            self.dl.rect(Rect::new(0.0, 0.0, CANVAS_W, CANVAS_H), 0.0, Color::rgba_u8(0, 0, 0, 165));
            let bw = (self.fonts.measure_line(busy, 21.0, 0.0, FontWeight::SemiBold) + 140.0).clamp(360.0, 1180.0);
            let bh = 90.0;
            let br = Rect::new((CANVAS_W - bw) * 0.5, (CANVAS_H - bh) * 0.5, bw, bh);
            self.draw_card(br, 20.0);
            self.draw_spinner(br.x + 46.0, br.y + bh * 0.5, 13.0, self.theme.time_sec);
            let ty = self.fonts.center_y_in(br.y, br.h, 21.0, FontWeight::SemiBold);
            self.dl.text_weighted(busy, br.x + 82.0, ty, 21.0, 0.0, FontWeight::SemiBold, self.pal.text, br.w - 110.0, 1, TextAlign::Left);
        }

        let notice = unsafe { cstr(self.theme.notice) };
        if !notice.is_empty() {
            let nw = (self.fonts.measure_line(notice, 16.0, 0.0, FontWeight::SemiBold) + 48.0).min(1260.0);
            let nr = Rect::new((CANVAS_W - nw) * 0.5, CONTENT_Y, nw, 40.0);
            let (bg, fg) = if self.theme.notice_error != 0 {
                (self.pal.warn_bg, self.pal.warn)
            } else {
                (self.pal.card, self.pal.accent)
            };
            self.dl.rect(Rect::new(nr.x, nr.y + 4.0, nr.w, nr.h), 20.0, self.pal.shadow);
            self.dl.stroked_rect(nr, 20.0, bg, fg.with_alpha(0.45), 1.5);
            let ty = self.fonts.center_y_in(nr.y, nr.h, 16.0, FontWeight::SemiBold);
            self.dl.text_weighted(notice, nr.x + 22.0, ty, 16.0, 0.0, FontWeight::SemiBold, fg, nr.w - 44.0, 1, TextAlign::Center);
        }

        if self.theme.pointer_on != 0 {
            let px = self.theme.pointer_x as f32 * PTR_SCALE;
            let py = self.theme.pointer_y as f32 * PTR_SCALE;
            self.dl.rect(Rect::new(px - 10.0, py - 10.0, 20.0, 20.0), 10.0, Color::rgba_u8(0, 0, 0, 140));
            self.dl.rect(Rect::new(px - 7.0, py - 7.0, 14.0, 14.0), 7.0, self.pal.accent);
        }
    }

    fn draw_spinner(&mut self, cx: f32, cy: f32, radius: f32, t: f32) {
        for k in 0..8 {
            let angle = t * 5.2 + k as f32 * (core::f32::consts::TAU / 8.0);
            let (s, c) = sin_cos_approx(angle);
            let alpha = 0.2 + 0.8 * (k as f32 / 7.0);
            let r = 3.0;
            self.dl.rect(Rect::new(cx + c * radius - r, cy + s * radius - r, r * 2.0, r * 2.0), r, self.pal.accent.with_alpha(alpha));
        }
    }
}

fn sin_cos_approx(rad: f32) -> (f32, f32) {
    let pi = core::f32::consts::PI;
    let tau = core::f32::consts::TAU;
    let wrap = |mut x: f32| {
        x %= tau;
        if x > pi { x -= tau; } else if x < -pi { x += tau; }
        x
    };
    let fast_sin = |x: f32| {
        let b = 4.0 / pi;
        let c = -4.0 / (pi * pi);
        let y = b * x + c * x * x.abs();
        0.225 * (y * y.abs() - y) + y
    };
    (fast_sin(wrap(rad)), fast_sin(wrap(rad + pi * 0.5)))
}

fn cstr_bytes(buf: &[u8]) -> &str {
    let len = buf.iter().position(|&b| b == 0).unwrap_or(buf.len());
    core::str::from_utf8(&buf[..len]).unwrap_or("")
}

fn human_size(bytes: u64) -> String {
    const KB: f64 = 1024.0;
    const MB: f64 = KB * 1024.0;
    const GB: f64 = MB * 1024.0;
    let b = bytes as f64;
    if b >= GB { format!("{:.2} GB", b / GB) }
    else if b >= MB { format!("{:.1} MB", b / MB) }
    else if b >= KB { format!("{:.0} KB", b / KB) }
    else { format!("{} B", bytes) }
}

fn format_speed(bps: u64) -> String {
    if bps >= 1_048_576 {
        format!("{:.1} MB/s", bps as f64 / 1_048_576.0)
    } else if bps >= 1024 {
        format!("{:.0} KB/s", bps as f64 / 1024.0)
    } else {
        format!("{bps} B/s")
    }
}

fn format_duration(secs: u64) -> String {
    if secs == 0 {
        String::from("< 1s")
    } else if secs < 60 {
        format!("{secs}s")
    } else if secs < 3600 {
        format!("{}m {:02}s", secs / 60, secs % 60)
    } else {
        format!("{}h {:02}m", secs / 3600, (secs % 3600) / 60)
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use alloc::ffi::CString;

    #[test]
    fn shelf_all_five_layouts_emit_1280x720_hits() {
        let mut dl = DrawList::default();
        let mut fonts = FontAtlas::new();
        let cache = TextureCache::new();
        let mut hits = Vec::new();
        let theme = Nx2Theme::default();
        let mtp = Nx2MtpStatus::default();
        let v_games = CString::new("Games").unwrap();
        let v_sw2 = CString::new("Switch 2").unwrap();
        let v_hb = CString::new("Homebrew").unwrap();
        let views = [v_games.as_ptr(), v_sw2.as_ptr(), v_hb.as_ptr()];
        let titles = [
            CString::new("Mario Kart 8 Deluxe").unwrap(),
            CString::new("Super Smash Bros. Ultimate").unwrap(),
            CString::new("Zelda Tears of the Kingdom").unwrap(),
        ];
        let badge = CString::new("NS1").unwrap();
        let lmode = CString::new("Game Loader").unwrap();
        let size = CString::new("14.2 GB").unwrap();
        let items: Vec<Nx2ShelfItem> = titles
            .iter()
            .enumerate()
            .map(|(i, t)| Nx2ShelfItem {
                title: t.as_ptr(),
                publisher: core::ptr::null(),
                version: core::ptr::null(),
                size_text: size.as_ptr(),
                badge: badge.as_ptr(),
                slot_text: core::ptr::null(),
                note: core::ptr::null(),
                error: core::ptr::null(),
                launch_mode: lmode.as_ptr(),
                platform_tone: if i == 2 { 1 } else { 2 },
                tex_key: 0,
                tex_w: 256,
                tex_h: 256,
                is_full_wrap: 0,
                is_folder: 0,
                folder_rgb: 0,
                place: i as c_int,
                slot: -1,
            })
            .collect();

        let tid_s = CString::new("0100152000022000").unwrap();
        let fmt_s = CString::new("NUP Container").unwrap();
        let loc_s = CString::new("SD Card").unwrap();
        let path_s = CString::new("/nx2-flow/games/MarioKart8.nup").unwrap();
        let content_s = CString::new("1 update, 1 DLC").unwrap();
        let save_s = CString::new("Default  ·  64.0 MB").unwrap();
        let mod_s = CString::new("Dec 29, 2026").unwrap();

        for mode in 0..=4 {
            let frame = Nx2ShelfFrame {
                view_names: views.as_ptr(),
                view_count: views.len() as c_int,
                active_view: 0,
                open_group: core::ptr::null(),
                items: items.as_ptr(),
                item_count: items.len() as c_int,
                selected_index: 0,
                position: 0.0,
                total_count: items.len() as c_int,
                hero_tex_key: 0,
                accent_rgb: 0,
                grid_cols: 6,
                grid_rows: if mode == 1 { 4 } else { 3 },
                dock_focus: -1,
                layout_mode: mode,
                zoom_mode: 0,
                zoom_focus: 0,
                zoom_t: 0.0,
                empty_title: core::ptr::null(),
                empty_body: core::ptr::null(),
                hints: core::ptr::null(),
                hint_count: 0,
                sel_title_id: tid_s.as_ptr(),
                sel_format: fmt_s.as_ptr(),
                sel_location: loc_s.as_ptr(),
                sel_path: path_s.as_ptr(),
                sel_content: content_s.as_ptr(),
                sel_save_info: save_s.as_ptr(),
                sel_modified: mod_s.as_ptr(),
            };
            let mut ctx = UiCtx::new(&mut dl, &mut fonts, &cache, &mut hits, &theme, SysStatus::default(), mtp);
            ctx.draw_shelf(&frame);
            assert!(!dl.cmds.is_empty(), "mode {mode} drew nothing");
            if mode == 2 {
                assert!(dl.cmds.iter().any(|c| matches!(c, DrawCmd::Text { text, .. } if text == "0100152000022000")));
                assert!(dl.cmds.iter().any(|c| matches!(c, DrawCmd::Text { text, .. } if text == "NUP Container")));
            }
            assert!(
                hits.iter().all(|h| h.x0 >= 0.0 && h.x1 <= 1280.1 && h.y0 >= 0.0 && h.y1 <= 720.1),
                "mode {mode} had out-of-bounds hit rect"
            );
            assert!(hits.iter().any(|h| h.kind == 0 && h.index == 0), "mode {mode} missing selected item hit");
            assert!(hits.iter().any(|h| h.kind == 1 && cstr_bytes(&h.action) == "modern_view_prev"), "mode {mode} missing L pill");
            assert!(hits.iter().any(|h| h.kind == 1 && cstr_bytes(&h.action) == "modern_view_next"), "mode {mode} missing R pill");
            assert!(hits.iter().any(|h| h.kind == 1 && cstr_bytes(&h.action) == "view:Switch 2"), "mode {mode} missing Switch 2 tab");
            assert!(hits.iter().any(|h| h.kind == 1 && cstr_bytes(&h.action) == "play"), "mode {mode} missing play control");
            assert!(hits.iter().any(|h| h.kind == 1 && cstr_bytes(&h.action) == "modern_options"), "mode {mode} missing options control");
            assert!(hits.iter().any(|h| h.kind == 1 && cstr_bytes(&h.action) == "modern_info"), "mode {mode} missing info control");
            assert!(hits.iter().any(|h| h.kind == 1 && cstr_bytes(&h.action) == "modern_layout_next"), "mode {mode} missing layout control");
            assert!(hits.iter().any(|h| h.kind == 1 && cstr_bytes(&h.action) == "transfer"), "mode {mode} missing transfer control");
            assert!(hits.iter().any(|h| h.kind == 1 && cstr_bytes(&h.action) == "settings"), "mode {mode} missing settings control");

            // Docket & Cover Flow must never wrap item 2 to the left of index 0!
            if mode == 2 || mode == 3 {
                let item0 = hits.iter().find(|h| h.kind == 0 && h.index == 0).unwrap();
                let item2 = hits.iter().find(|h| h.kind == 0 && h.index == 2).unwrap();
                let c0 = (item0.x0 + item0.x1) * 0.5;
                let c2 = (item2.x0 + item2.x1) * 0.5;
                assert!(c2 > c0, "mode {mode} wrapped item 2 ({c2}) to the left of item 0 ({c0})");
            }
        }
    }

    #[test]
    fn two_col_settings_and_game_sheet_emit_hits_and_toggles() {
        let mut dl = DrawList::default();
        let mut fonts = FontAtlas::new();
        let cache = TextureCache::new();
        let mut hits = Vec::new();
        let theme = Nx2Theme::default();
        let mtp = Nx2MtpStatus::default();
        let cat_name = CString::new("Look").unwrap();
        let cat = Nx2Cat { name: cat_name.as_ptr(), tag: core::ptr::null(), separator_before: 0, active: 1 };
        let lbl = CString::new("Show FPS").unwrap();
        let val = CString::new("On").unwrap();
        let row = Nx2Row { label: lbl.as_ptr(), value: val.as_ptr(), help: core::ptr::null(), arrows: 1, check: 0, primary: 0, id: 0 };
        let frame = Nx2TwoColFrame {
            is_game_sheet: 0,
            header_title: cat_name.as_ptr(),
            header_sub: core::ptr::null(),
            header_badge: core::ptr::null(),
            header_platform_tone: 0,
            header_meta1: core::ptr::null(),
            header_meta2: core::ptr::null(),
            header_icon_key: 0,
            hero_tex_key: 0,
            accent_rgb: 0,
            header_chip_label: core::ptr::null(),
            header_chip_value: core::ptr::null(),
            cats: &cat,
            cat_count: 1,
            on_cats: 0,
            banner: Nx2Banner::default(),
            banner2: Nx2Banner::default(),
            rows: &row,
            row_count: 1,
            cursor: 0,
            pinned_cta: Nx2Row::default(),
            has_pinned_cta: 0,
            pinned_focused: 0,
            help_text: core::ptr::null(),
            footer_lines: core::ptr::null(),
            footer_values: core::ptr::null(),
            footer_warn: core::ptr::null(),
            footer_count: 0,
            hints: core::ptr::null(),
            hint_count: 0,
        };
        let yes = CString::new("OK").unwrap();
        let no = CString::new("Cancel").unwrap();
        let ask = Nx2Ask { active: 1, warning: 1, title: lbl.as_ptr(), text: val.as_ptr(), yes: yes.as_ptr(), no: no.as_ptr(), extra: core::ptr::null(), extra_is_y: 0 };
        let mut ctx = UiCtx::new(&mut dl, &mut fonts, &cache, &mut hits, &theme, SysStatus::default(), mtp);
        ctx.draw_two_col(&frame);
        ctx.draw_overlays(&ask);
        assert!(hits.iter().any(|h| h.kind == 2 && h.index == 0));
        assert!(hits.iter().any(|h| h.kind == 3 && h.key == b'a' as c_char));
        assert!(hits.iter().any(|h| h.kind == 3 && h.key == b'b' as c_char));
    }

    #[test]
    fn dynamic_accent_contrast_and_blurred_backdrop() {
        let dark_base = Palette::for_theme(false);
        let default_pal = dark_base.with_accent(0, false, false);
        assert_eq!(default_pal.accent, dark_base.accent);

        // Bright yellow accent -> dark ink foreground
        let yellow = dark_base.with_accent(0xFFE033, false, false);
        assert_eq!(yellow.accent_on, Color::rgb(0x0C, 0x12, 0x16));

        // Deep indigo accent on light theme -> white foreground
        let light_base = Palette::for_theme(true);
        let indigo = light_base.with_accent(0x1E289A, true, true);
        assert_eq!(indigo.accent_on, Color::rgb(0xFF, 0xFF, 0xFF));

        // When a hero texture is cached, draw_shelf must emit DrawCmd::BlurredBackdrop
        let mut dl = DrawList::default();
        let mut fonts = FontAtlas::new();
        let mut cache = TextureCache::new();
        let hero_key = 0xCAFE_BABE_1234_5678u64;
        let _ = cache.allocate_slot(hero_key);
        let mut hits = Vec::new();
        let theme = Nx2Theme::default();
        let mtp = Nx2MtpStatus::default();
        let frame = Nx2ShelfFrame {
            view_names: core::ptr::null(),
            view_count: 0,
            active_view: 0,
            open_group: core::ptr::null(),
            items: core::ptr::null(),
            item_count: 0,
            selected_index: 0,
            position: 0.0,
            total_count: 0,
            hero_tex_key: hero_key,
            accent_rgb: 0xFF5533,
            grid_cols: 6,
            grid_rows: 3,
            dock_focus: -1,
            layout_mode: 0,
            zoom_mode: 0,
            zoom_focus: 0,
            zoom_t: 0.0,
            empty_title: core::ptr::null(),
            empty_body: core::ptr::null(),
            hints: core::ptr::null(),
            hint_count: 0,
            sel_title_id: core::ptr::null(),
            sel_format: core::ptr::null(),
            sel_location: core::ptr::null(),
            sel_path: core::ptr::null(),
            sel_content: core::ptr::null(),
            sel_save_info: core::ptr::null(),
            sel_modified: core::ptr::null(),
        };
        let mut ctx = UiCtx::new(&mut dl, &mut fonts, &cache, &mut hits, &theme, SysStatus::default(), mtp);
        ctx.draw_shelf(&frame);
        assert!(dl.cmds.iter().any(|c| matches!(c, DrawCmd::BlurredBackdrop { .. })));
    }

    #[test]
    fn platform_logos_and_minimal_launch_badges() {
        assert!(UiCtx::platform_label("NS2", false).contains(SWITCH2));
        assert!(UiCtx::platform_label("NS1", false).contains(SWITCH1));
        assert_eq!(UiCtx::platform_label("NS2", true), "Switch 2");
        assert_eq!(UiCtx::platform_label("NS2 ENH", true), "Switch 2 Enhanced");
        assert_eq!(UiCtx::platform_label("NS1", true), "Switch");
        assert_eq!(UiCtx::platform_label("NS1 32B", true), "Switch 32-bit");
        assert!(!UiCtx::platform_label("NS2", true).contains(SWITCH2));
        assert!(!UiCtx::platform_label("NS1", true).contains(SWITCH1));
        assert_eq!(UiCtx::platform_label("NRO", false), "Homebrew");

        let mut dl = DrawList::default();
        let mut fonts = FontAtlas::new();
        let cache = TextureCache::new();
        let mut hits = Vec::new();
        let theme = Nx2Theme::default();
        let mtp = Nx2MtpStatus::default();
        let title = CString::new("Mario Kart 8 Deluxe").unwrap();
        let badge = CString::new("NS1").unwrap();
        let sz = CString::new("14.2 GB").unwrap();
        for mode_str in ["Game Loader", "LayeredFS"] {
            let lmode = CString::new(mode_str).unwrap();
            let item = Nx2ShelfItem {
                title: title.as_ptr(),
                publisher: core::ptr::null(),
                version: core::ptr::null(),
                size_text: sz.as_ptr(),
                badge: badge.as_ptr(),
                slot_text: core::ptr::null(),
                note: core::ptr::null(),
                error: core::ptr::null(),
                launch_mode: lmode.as_ptr(),
                platform_tone: 2,
                tex_key: 0,
                tex_w: 256,
                tex_h: 256,
                is_full_wrap: 0,
                is_folder: 0,
                folder_rgb: 0,
                place: 0,
                slot: -1,
            };
            let mut ctx = UiCtx::new(&mut dl, &mut fonts, &cache, &mut hits, &theme, SysStatus::default(), mtp);
            ctx.draw_tile(&item, Rect::new(100.0, 100.0, 200.0, 200.0), 24.0, true, false);
            assert!(!dl.cmds.is_empty());
            assert!(!dl.cmds.iter().any(|c| match c {
                DrawCmd::Text { text, .. } => text.contains("LDR") || text.contains("LFS") || text.contains("NS1") || text.contains("14.2 GB"),
                _ => false,
            }));
        }
    }

    #[test]
    fn transfer_stats_formatting_and_usb3_label() {
        assert_eq!(format_speed(512), "512 B/s");
        assert_eq!(format_speed(4096), "4 KB/s");
        assert_eq!(format_speed(104_857_600), "100.0 MB/s");
        assert_eq!(format_duration(0), "< 1s");
        assert_eq!(format_duration(45), "45s");
        assert_eq!(format_duration(125), "2m 05s");
        assert_eq!(format_duration(3720), "1h 02m");

        let mut dl = DrawList::default();
        let mut fonts = FontAtlas::new();
        let cache = TextureCache::new();
        let mut hits = Vec::new();
        let theme = Nx2Theme::default();
        let mut mtp = Nx2MtpStatus::default();
        mtp.state = 4;
        mtp.active = 1;
        mtp.dir = 2;
        mtp.current_done = 5 * 1024 * 1024 * 1024;
        mtp.current_total = 25 * 1024 * 1024 * 1024;
        mtp.speed_bps = 100 * 1024 * 1024;
        mtp.elapsed_ms = 51_000;
        mtp.usb_mps = 1024;
        let fname = b"MarioKart8.nup\0";
        mtp.current_file[..fname.len()].copy_from_slice(fname);

        let tf = Nx2TransferFrame {
            address: core::ptr::null(),
            port: 0,
            net_status: core::ptr::null(),
            net_busy: 0,
            net_done: 0,
            net_total: 0,
            net_speed_bps: 0.0,
            net_files: 0,
            net_bytes: 0,
            net_note: core::ptr::null(),
            log_lines: core::ptr::null(),
            log_count: 0,
            hints: core::ptr::null(),
            hint_count: 0,
        };
        let mut ctx = UiCtx::new(&mut dl, &mut fonts, &cache, &mut hits, &theme, SysStatus::default(), mtp);
        ctx.draw_transfer(&tf);
        let texts: Vec<&str> = dl.cmds.iter().filter_map(|c| match c {
            DrawCmd::Text { text, .. } => Some(text.as_str()),
            _ => None,
        }).collect();
        assert!(texts.contains(&"SPEED"));
        assert!(texts.contains(&"REMAINING"));
        assert!(texts.contains(&"ELAPSED"));
        assert!(texts.contains(&"100.0 MB/s"));
        assert!(texts.iter().any(|t| t.contains("USB 3.0 SuperSpeed")));
        assert!(!texts.iter().any(|t| t.contains("1024 MB/s peak")));
    }
}
