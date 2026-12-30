//! Manrope static-weight (Medium 500, SemiBold 600, ExtraBold 800) font rasterizer & glyph atlas.

use alloc::collections::BTreeMap;
use alloc::string::String;
use alloc::vec;
use alloc::vec::Vec;
use fontdue::{Font, FontSettings};

pub const ATLAS_SIZE: usize = 2048;
static MANROPE_MEDIUM: &[u8] = include_bytes!("../../../../assets/fonts/Manrope-Medium.ttf");
static MANROPE_SEMIBOLD: &[u8] = include_bytes!("../../../../assets/fonts/Manrope-SemiBold.ttf");
static MANROPE_EXTRABOLD: &[u8] = include_bytes!("../../../../assets/fonts/Manrope-ExtraBold.ttf");

#[derive(Copy, Clone, Debug, PartialEq, Eq, PartialOrd, Ord)]
pub enum FontWeight {
    Medium,
    SemiBold,
    ExtraBold,
}

#[derive(Copy, Clone, Debug, PartialEq, Eq, PartialOrd, Ord)]
struct GlyphKey {
    weight: FontWeight,
    ch: char,
    px_tenths: u16,
}

#[derive(Copy, Clone, Debug)]
pub struct GlyphInfo {
    pub u0: f32,
    pub v0: f32,
    pub u1: f32,
    pub v1: f32,
    pub width: f32,
    pub height: f32,
    pub xmin: f32,
    pub ymin: f32,
    pub advance: f32,
}

pub struct FontAtlas {
    medium: Font,
    semibold: Font,
    extrabold: Font,
    glyphs: BTreeMap<GlyphKey, GlyphInfo>,
    pub pixels: Vec<u8>,
    pub dirty: bool,
    cursor_x: usize,
    cursor_y: usize,
    row_height: usize,
}

impl FontAtlas {
    pub fn new() -> Self {
        let settings = FontSettings { collection_index: 0, scale: 192.0, load_substitutions: true };
        Self {
            medium: Font::from_bytes(MANROPE_MEDIUM, settings).expect("Manrope-Medium.ttf"),
            semibold: Font::from_bytes(MANROPE_SEMIBOLD, settings).expect("Manrope-SemiBold.ttf"),
            extrabold: Font::from_bytes(MANROPE_EXTRABOLD, settings).expect("Manrope-ExtraBold.ttf"),
            glyphs: BTreeMap::new(),
            pixels: vec![0u8; ATLAS_SIZE * ATLAS_SIZE],
            dirty: true,
            cursor_x: 2,
            cursor_y: 2,
            row_height: 0,
        }
    }

    pub fn used_height(&self) -> usize {
        (self.cursor_y + self.row_height + 2).min(ATLAS_SIZE)
    }

    pub fn clear(&mut self) {
        self.glyphs.clear();
        self.pixels.fill(0);
        self.cursor_x = 2;
        self.cursor_y = 2;
        self.row_height = 0;
        self.dirty = true;
    }

    fn font_for(&self, weight: FontWeight) -> &Font {
        match weight {
            FontWeight::Medium => &self.medium,
            FontWeight::SemiBold => &self.semibold,
            FontWeight::ExtraBold => &self.extrabold,
        }
    }

    fn quantize_px(size: f32) -> (u16, f32) {
        let px_tenths = ((size.clamp(6.0, 192.0) * 10.0) + 0.5) as u16;
        (px_tenths, px_tenths as f32 / 10.0)
    }

    fn glyph_advance(&self, ch: char, size: f32, weight: FontWeight) -> f32 {
        let (_, actual_px) = Self::quantize_px(size);
        if let Some((w, _)) = crate::core::logo_glyphs::dimensions(ch, actual_px) {
            w as f32
        } else {
            self.font_for(weight).metrics(ch, actual_px).advance_width
        }
    }

    fn glyph_height(&self, ch: char, size: f32, weight: FontWeight) -> f32 {
        let (_, actual_px) = Self::quantize_px(size);
        if let Some((_, h)) = crate::core::logo_glyphs::dimensions(ch, actual_px) {
            h as f32
        } else {
            self.font_for(weight).metrics(ch, actual_px).height as f32
        }
    }

    pub fn line_metrics(&self, size: f32, weight: FontWeight) -> (f32, f32, f32) {
        if let Some(m) = self.font_for(weight).horizontal_line_metrics(size) {
            (m.ascent, m.descent, m.new_line_size)
        } else {
            (size * 0.82, -size * 0.22, size * 1.24)
        }
    }

    pub fn center_y_in(&self, rect_y: f32, rect_h: f32, size: f32, weight: FontWeight) -> f32 {
        let (ascent, _, _) = self.line_metrics(size, weight);
        let cap_h = self.glyph_height('H', size, weight);
        let cap = if cap_h > 1.0 { cap_h } else { size * 0.72 };
        rect_y + (rect_h + cap) * 0.5 - ascent
    }

    /// As [`Self::center_y_in`], but the middle of the small letters is at the middle of the rect. A line in
    /// mixed case looks centred this way next to a symbol; with its capital letters centred it looks too low.
    pub fn center_x_height_y_in(&self, rect_y: f32, rect_h: f32, size: f32, weight: FontWeight) -> f32 {
        let (ascent, _, _) = self.line_metrics(size, weight);
        let x_h = self.glyph_height('x', size, weight);
        let x_h = if x_h > 1.0 { x_h } else { size * 0.52 };
        rect_y + (rect_h + x_h) * 0.5 - ascent
    }

    #[allow(clippy::too_many_arguments)]
    pub fn pair_y_in(
        &self,
        rect_y: f32,
        rect_h: f32,
        size1: f32,
        w1: FontWeight,
        size2: f32,
        w2: FontWeight,
        gap: f32,
    ) -> (f32, f32) {
        let (asc1, _, _) = self.line_metrics(size1, w1);
        let (asc2, _, _) = self.line_metrics(size2, w2);
        let h1 = self.glyph_height('H', size1, w1);
        let h2 = self.glyph_height('H', size2, w2);
        let cap1 = if h1 > 1.0 { h1 } else { size1 * 0.72 };
        let cap2 = if h2 > 1.0 { h2 } else { size2 * 0.72 };
        let block_h = cap1 + gap + cap2;
        let top = rect_y + (rect_h - block_h) * 0.5;
        let y1 = top + cap1 - asc1;
        let y2 = top + cap1 + gap + cap2 - asc2;
        (y1, y2)
    }

    pub fn glyph(&mut self, ch: char, size: f32, weight: FontWeight) -> GlyphInfo {
        let (px_tenths, actual_px) = Self::quantize_px(size);
        let key = GlyphKey { weight, ch, px_tenths };
        if let Some(&info) = self.glyphs.get(&key) {
            return info;
        }

        let (w, h, xmin, ymin, advance, bitmap) = match self.logo_glyph(ch, actual_px, weight) {
            Some(logo) => logo,
            None => {
                let (m, bitmap) = self.font_for(weight).rasterize(ch, actual_px);
                (m.width, m.height, m.xmin as f32, m.ymin as f32, m.advance_width, bitmap)
            }
        };

        let mut u0 = 0.0;
        let mut v0 = 0.0;
        let mut u1 = 0.0;
        let mut v1 = 0.0;

        if w > 0 && h > 0 && w + 4 < ATLAS_SIZE {
            if self.cursor_x + w + 2 >= ATLAS_SIZE {
                self.cursor_x = 2;
                self.cursor_y += self.row_height + 2;
                self.row_height = 0;
            }
            if self.cursor_y + h + 2 >= ATLAS_SIZE {
                self.pixels.fill(0);
                self.glyphs.clear();
                self.cursor_x = 2;
                self.cursor_y = 2;
                self.row_height = 0;
            }
            let x0 = self.cursor_x;
            let y0 = self.cursor_y;
            for row in 0..h {
                let dst_start = (y0 + row) * ATLAS_SIZE + x0;
                let src_start = row * w;
                self.pixels[dst_start..dst_start + w].copy_from_slice(&bitmap[src_start..src_start + w]);
            }
            self.cursor_x += w + 2;
            self.row_height = self.row_height.max(h);
            self.dirty = true;

            u0 = x0 as f32 / ATLAS_SIZE as f32;
            v0 = y0 as f32 / ATLAS_SIZE as f32;
            u1 = (x0 + w) as f32 / ATLAS_SIZE as f32;
            v1 = (y0 + h) as f32 / ATLAS_SIZE as f32;
        }

        let info = GlyphInfo { u0, v0, u1, v1, width: w as f32, height: h as f32, xmin, ymin, advance };
        self.glyphs.insert(key, info);
        info
    }

    /// The glyph of a console logo (see [`crate::logo_glyphs`]): width, height, left edge, bottom edge above the
    /// baseline, advance, coverage. The logo's middle is at the middle of a capital letter.
    fn logo_glyph(&self, ch: char, px: f32, weight: FontWeight) -> Option<(usize, usize, f32, f32, f32, Vec<u8>)> {
        if !crate::core::logo_glyphs::is_logo(ch) {
            return None;
        }
        let logo = crate::core::logo_glyphs::rasterize(ch, px)?;
        let cap_h = self.glyph_height('H', px, weight);
        let cap = if cap_h > 1.0 { cap_h } else { px * 0.72 };
        let ymin = libm::floorf((cap - logo.height as f32) * 0.5 + 0.5);
        Some((logo.width, logo.height, 0.0, ymin, logo.width as f32, logo.coverage))
    }

    pub fn measure_line(&self, text: &str, size: f32, tracking: f32, weight: FontWeight) -> f32 {
        self.measure_line_at_dpi(text, size, tracking, weight, 1.0)
    }

    pub fn measure_line_at_dpi(&self, text: &str, size: f32, tracking: f32, weight: FontWeight, dpi: f32) -> f32 {
        let dpi = if dpi > 0.0 { dpi } else { 1.0 };
        let rsize = size * dpi;
        let mut w = 0.0;
        let mut count = 0usize;
        for ch in text.chars() {
            w += self.glyph_advance(ch, rsize, weight) / dpi;
            count += 1;
        }
        if count > 1 {
            w += tracking * (count - 1) as f32;
        }
        w
    }

    pub fn layout_lines(
        &self,
        text: &str,
        size: f32,
        tracking: f32,
        weight: FontWeight,
        max_width: f32,
        max_lines: u16,
    ) -> Vec<String> {
        self.layout_lines_at_dpi(text, size, tracking, weight, max_width, max_lines, 1.0)
    }

    #[allow(clippy::too_many_arguments)]
    pub fn layout_lines_at_dpi(
        &self,
        text: &str,
        size: f32,
        tracking: f32,
        weight: FontWeight,
        max_width: f32,
        max_lines: u16,
        dpi: f32,
    ) -> Vec<String> {
        if max_width <= 1.0 {
            return vec![String::from(text)];
        }
        let max_lines = max_lines.max(1) as usize;
        let mut lines: Vec<String> = Vec::new();
        let mut current = String::new();

        let words: Vec<&str> = text.split_whitespace().collect();
        if words.is_empty() {
            return vec![String::new()];
        }

        for word in words {
            let candidate = if current.is_empty() {
                String::from(word)
            } else {
                let mut s = current.clone();
                s.push(' ');
                s.push_str(word);
                s
            };

            if self.measure_line_at_dpi(&candidate, size, tracking, weight, dpi) <= max_width {
                current = candidate;
            } else if lines.len() + 1 < max_lines {
                if !current.is_empty() {
                    lines.push(current);
                    current = String::from(word);
                } else {
                    lines.push(self.truncate_line_at_dpi(word, size, tracking, weight, max_width, dpi));
                }
            } else {
                current = self.truncate_line_at_dpi(&candidate, size, tracking, weight, max_width, dpi);
                break;
            }
        }
        if !current.is_empty() && lines.len() < max_lines {
            if self.measure_line_at_dpi(&current, size, tracking, weight, dpi) > max_width {
                current = self.truncate_line_at_dpi(&current, size, tracking, weight, max_width, dpi);
            }
            lines.push(current);
        }
        lines
    }

    fn truncate_line_at_dpi(
        &self,
        text: &str,
        size: f32,
        tracking: f32,
        weight: FontWeight,
        max_width: f32,
        dpi: f32,
    ) -> String {
        if self.measure_line_at_dpi(text, size, tracking, weight, dpi) <= max_width {
            return String::from(text);
        }
        let mut out = String::new();
        for ch in text.chars() {
            let mut test = out.clone();
            test.push(ch);
            test.push('…');
            if self.measure_line_at_dpi(&test, size, tracking, weight, dpi) > max_width {
                break;
            }
            out.push(ch);
        }
        out.push('…');
        out
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn clear_resets_cursor_and_marks_dirty() {
        let mut atlas = FontAtlas::new();
        let _ = atlas.glyph('A', 24.0, FontWeight::Medium);
        assert!(atlas.used_height() > 4);
        atlas.dirty = false;
        atlas.clear();
        assert!(atlas.dirty);
        assert_eq!(atlas.used_height(), 4);
        assert!(atlas.glyphs.is_empty());
        assert!(atlas.pixels.iter().all(|&p| p == 0));
    }

    #[test]
    fn measure_and_layout_do_not_rasterize_into_atlas() {
        let atlas = FontAtlas::new();
        let mut sample = String::from("Mario Kart 8 Deluxe ");
        sample.push(crate::core::logo_glyphs::SWITCH2);

        let _ = atlas.measure_line(&sample, 24.0, 0.2, FontWeight::Medium);
        let _ = atlas.measure_line_at_dpi(&sample, 24.0, 0.2, FontWeight::SemiBold, 2.4);
        let _ = atlas.layout_lines(&sample, 24.0, 0.2, FontWeight::ExtraBold, 140.0, 2);
        let _ = atlas.layout_lines_at_dpi(&sample, 24.0, 0.2, FontWeight::SemiBold, 140.0, 2, 1.6);
        let _ = atlas.center_y_in(0.0, 40.0, 18.0, FontWeight::Medium);
        let _ = atlas.center_x_height_y_in(0.0, 40.0, 18.0, FontWeight::SemiBold);
        let _ = atlas.pair_y_in(0.0, 60.0, 20.0, FontWeight::ExtraBold, 14.0, FontWeight::Medium, 4.0);

        assert!(atlas.glyphs.is_empty());
        assert_eq!(atlas.used_height(), 4);
        assert!(atlas.pixels.iter().all(|&p| p == 0));
    }

    #[test]
    fn measure_line_at_dpi_matches_rendered_glyph_advances() {
        let mut atlas = FontAtlas::new();
        let mut sample = String::from("Super Smash Bros. ");
        sample.push(crate::core::logo_glyphs::SWITCH2);
        let size = 24.0;
        let tracking = 0.3;
        let weight = FontWeight::SemiBold;

        for dpi in [0.8f32, 1.2, 1.6, 2.4] {
            let measured = atlas.measure_line_at_dpi(&sample, size, tracking, weight, dpi);
            let rsize = size * dpi;
            let mut summed = 0.0f32;
            let mut count = 0usize;
            for ch in sample.chars() {
                summed += atlas.glyph(ch, rsize, weight).advance / dpi;
                count += 1;
            }
            if count > 1 {
                summed += tracking * (count - 1) as f32;
            }
            assert!(
                (measured - summed).abs() < 1e-4,
                "dpi={dpi}: measured={measured} vs summed={summed}"
            );
        }
    }
}
