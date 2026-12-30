//! Host-only screenshot generator that renders real `nx2flow_modern::ui::UiCtx`
//! `DrawList` frames to 1600×900 PPM files using original, fictional demo artwork.
//!
//! Run:
//!   cargo run --release --manifest-path menu/rust/Cargo.toml -p nx2flow-modern --example render_screens

use std::ffi::{c_char, c_int, CString};
use std::fs;
use std::io::Write;
use std::path::Path;

use nx2flow_gl::core::draw::{DrawCmd, DrawList, GradientDir, Rect, TextAlign};
use nx2flow_gl::core::font::{FontAtlas, FontWeight, ATLAS_SIZE};
use nx2flow_modern::ffi_types::*;
use nx2flow_modern::tex_cache::TextureCache;
use nx2flow_modern::ui::{SysStatus, UiCtx, CANVAS_H, CANVAS_W};
use nx2flow_modern::Nx2MtpStatus;

const W: usize = CANVAS_W as usize; // 1600
const H: usize = CANVAS_H as usize; // 900

struct RgbaTex {
    w: usize,
    h: usize,
    px: Vec<u8>, // RGBA8
}

impl RgbaTex {
    fn new(w: usize, h: usize) -> Self {
        Self { w, h, px: vec![0u8; w * h * 4] }
    }

    fn set(&mut self, x: usize, y: usize, r: u8, g: u8, b: u8, a: u8) {
        if x >= self.w || y >= self.h {
            return;
        }
        let i = (y * self.w + x) * 4;
        self.px[i] = r;
        self.px[i + 1] = g;
        self.px[i + 2] = b;
        self.px[i + 3] = a;
    }

    fn blend(&mut self, x: usize, y: usize, r: f32, g: f32, b: f32, a: f32) {
        if x >= self.w || y >= self.h || a <= 0.001 {
            return;
        }
        let i = (y * self.w + x) * 4;
        let sa = a.clamp(0.0, 1.0);
        let da = self.px[i + 3] as f32 / 255.0;
        let oa = sa + da * (1.0 - sa);
        if oa <= 0.0001 {
            return;
        }
        let dr = self.px[i] as f32 / 255.0;
        let dg = self.px[i + 1] as f32 / 255.0;
        let db = self.px[i + 2] as f32 / 255.0;
        self.px[i] = (((r * sa + dr * da * (1.0 - sa)) / oa).clamp(0.0, 1.0) * 255.0 + 0.5) as u8;
        self.px[i + 1] = (((g * sa + dg * da * (1.0 - sa)) / oa).clamp(0.0, 1.0) * 255.0 + 0.5) as u8;
        self.px[i + 2] = (((b * sa + db * da * (1.0 - sa)) / oa).clamp(0.0, 1.0) * 255.0 + 0.5) as u8;
        self.px[i + 3] = (oa.clamp(0.0, 1.0) * 255.0 + 0.5) as u8;
    }

    fn sample_bilinear(&self, u: f32, v: f32) -> (f32, f32, f32, f32) {
        let fx = (u.clamp(0.0, 1.0) * (self.w.saturating_sub(1) as f32)).max(0.0);
        let fy = (v.clamp(0.0, 1.0) * (self.h.saturating_sub(1) as f32)).max(0.0);
        let x0 = fx as usize;
        let y0 = fy as usize;
        let x1 = (x0 + 1).min(self.w - 1);
        let y1 = (y0 + 1).min(self.h - 1);
        let tx = fx - x0 as f32;
        let ty = fy - y0 as f32;
        let get = |x: usize, y: usize| -> (f32, f32, f32, f32) {
            let i = (y * self.w + x) * 4;
            (
                self.px[i] as f32 / 255.0,
                self.px[i + 1] as f32 / 255.0,
                self.px[i + 2] as f32 / 255.0,
                self.px[i + 3] as f32 / 255.0,
            )
        };
        let c00 = get(x0, y0);
        let c10 = get(x1, y0);
        let c01 = get(x0, y1);
        let c11 = get(x1, y1);
        let lerp = |a: f32, b: f32, t: f32| a + (b - a) * t;
        let r = lerp(lerp(c00.0, c10.0, tx), lerp(c01.0, c11.0, tx), ty);
        let g = lerp(lerp(c00.1, c10.1, tx), lerp(c01.1, c11.1, tx), ty);
        let b = lerp(lerp(c00.2, c10.2, tx), lerp(c01.2, c11.2, tx), ty);
        let a = lerp(lerp(c00.3, c10.3, tx), lerp(c01.3, c11.3, tx), ty);
        (r, g, b, a)
    }
}

fn hash_u32(mut x: u32) -> u32 {
    x ^= x >> 16;
    x = x.wrapping_mul(0x7FEB_352D);
    x ^= x >> 15;
    x = x.wrapping_mul(0x846C_A68B);
    x ^= x >> 16;
    x
}

fn rgb_f(hex: u32) -> (f32, f32, f32) {
    (
        ((hex >> 16) & 0xFF) as f32 / 255.0,
        ((hex >> 8) & 0xFF) as f32 / 255.0,
        (hex & 0xFF) as f32 / 255.0,
    )
}

fn lerp3(a: (f32, f32, f32), b: (f32, f32, f32), t: f32) -> (f32, f32, f32) {
    let t = t.clamp(0.0, 1.0);
    (a.0 + (b.0 - a.0) * t, a.1 + (b.1 - a.1) * t, a.2 + (b.2 - a.2) * t)
}

fn draw_artwork_title(tex: &mut RgbaTex, fonts: &mut FontAtlas, title: &str, subtitle: &str, y_frac: f32, size: f32) {
    let max_w = tex.w as f32 - 36.0;
    let lines = fonts.layout_lines(title, size, -0.5, FontWeight::ExtraBold, max_w, 2);
    let (asc, _, gap) = fonts.line_metrics(size, FontWeight::ExtraBold);
    let block_h = lines.len() as f32 * gap;
    let mut cy = tex.h as f32 * y_frac - block_h * 0.5;
    for line in &lines {
        let lw = fonts.measure_line(line, size, -0.5, FontWeight::ExtraBold);
        let mut cx = (tex.w as f32 - lw) * 0.5;
        for ch in line.chars() {
            let g = fonts.glyph(ch, size, FontWeight::ExtraBold);
            if g.width > 0.0 && g.height > 0.0 {
                let gx0 = (cx + g.xmin) as isize;
                let gy0 = (cy + asc - (g.ymin + g.height)) as isize;
                let ax0 = (g.u0 * ATLAS_SIZE as f32 + 0.5) as usize;
                let ay0 = (g.v0 * ATLAS_SIZE as f32 + 0.5) as usize;
                let gw = g.width as usize;
                let gh = g.height as usize;
                for row in 0..gh {
                    for col in 0..gw {
                        let cov = fonts.pixels[(ay0 + row) * ATLAS_SIZE + (ax0 + col)] as f32 / 255.0;
                        if cov > 0.01 {
                            let sx = gx0 + col as isize;
                            let sy = gy0 + row as isize;
                            if sx >= 0 && sy >= 0 {
                                // Subtle shadow for legibility over vibrant art
                                tex.blend((sx + 1) as usize, (sy + 2) as usize, 0.0, 0.0, 0.0, cov * 0.55);
                            }
                        }
                    }
                }
                for row in 0..gh {
                    for col in 0..gw {
                        let cov = fonts.pixels[(ay0 + row) * ATLAS_SIZE + (ax0 + col)] as f32 / 255.0;
                        if cov > 0.01 {
                            let sx = gx0 + col as isize;
                            let sy = gy0 + row as isize;
                            if sx >= 0 && sy >= 0 {
                                tex.blend(sx as usize, sy as usize, 1.0, 1.0, 1.0, cov * 0.96);
                            }
                        }
                    }
                }
            }
            cx += g.advance - 0.5;
        }
        cy += gap;
    }

    if !subtitle.is_empty() {
        let ssz = (size * 0.42).max(11.0);
        let (sasc, _, _) = fonts.line_metrics(ssz, FontWeight::SemiBold);
        let sw = fonts.measure_line(subtitle, ssz, 1.6, FontWeight::SemiBold);
        let mut cx = (tex.w as f32 - sw) * 0.5;
        let sy_base = cy + 4.0 + sasc;
        for ch in subtitle.chars() {
            let g = fonts.glyph(ch, ssz, FontWeight::SemiBold);
            if g.width > 0.0 && g.height > 0.0 {
                let gx0 = (cx + g.xmin) as isize;
                let gy0 = (sy_base - (g.ymin + g.height)) as isize;
                let ax0 = (g.u0 * ATLAS_SIZE as f32 + 0.5) as usize;
                let ay0 = (g.v0 * ATLAS_SIZE as f32 + 0.5) as usize;
                for row in 0..(g.height as usize) {
                    for col in 0..(g.width as usize) {
                        let cov = fonts.pixels[(ay0 + row) * ATLAS_SIZE + (ax0 + col)] as f32 / 255.0;
                        if cov > 0.01 {
                            let sx = gx0 + col as isize;
                            let sy = gy0 + row as isize;
                            if sx >= 0 && sy >= 0 {
                                tex.blend(sx as usize, sy as usize, 1.0, 1.0, 1.0, cov * 0.78);
                            }
                        }
                    }
                }
            }
            cx += g.advance + 1.6;
        }
    }
}

/// Synthesizes cohesive, vibrant procedural game art (emblem, horizon, mountains/waves, stars, glow).
fn make_art(
    w: usize,
    h: usize,
    top_hex: u32,
    bot_hex: u32,
    glow_hex: u32,
    motif: usize,
    seed: u32,
    fonts: &mut FontAtlas,
    title: &str,
    sub: &str,
    title_y: f32,
    title_sz: f32,
) -> RgbaTex {
    let mut tex = RgbaTex::new(w, h);
    let c_top = rgb_f(top_hex);
    let c_bot = rgb_f(bot_hex);
    let c_glow = rgb_f(glow_hex);
    let wf = w as f32;
    let hf = h as f32;
    let sun_x = 0.5 + (((hash_u32(seed) % 100) as f32 / 100.0) - 0.5) * 0.28;
    let sun_y = match motif % 4 {
        0 => 0.36,
        1 => 0.44,
        2 => 0.30,
        _ => 0.40,
    };
    let sun_r = (w.min(h) as f32) * (0.20 + (seed % 5) as f32 * 0.025);

    for y in 0..h {
        let ny = y as f32 / hf;
        for x in 0..w {
            let nx = x as f32 / wf;
            let base = lerp3(c_top, c_bot, ny * 0.85 + nx * 0.15);

            // Soft radial atmospheric glow
            let dx = nx - sun_x;
            let dy = (ny - sun_y) * (hf / wf);
            let dist = (dx * dx + dy * dy).sqrt();
            let halo = (1.0 - (dist / 0.65)).max(0.0);
            let halo2 = halo * halo;
            let mut col = lerp3(base, c_glow, halo2 * 0.62);

            // Diagonal light beam
            let beam = 1.0 - ((nx * 0.85 - ny * 0.55 - 0.08).abs() / 0.24).min(1.0);
            col = lerp3(col, (1.0, 1.0, 1.0), beam * beam * 0.09);

            // Sun / portal disc or geometric emblem
            let px_dist = ((x as f32 - sun_x * wf).powi(2) + (y as f32 - sun_y * hf).powi(2)).sqrt();
            match motif % 5 {
                0 => {
                    // Glowing planet + orbital ring
                    if px_dist < sun_r {
                        let t = 1.0 - px_dist / sun_r;
                        col = lerp3(col, lerp3(c_glow, (1.0, 0.98, 0.92), t * 0.8), 0.92);
                    }
                    let rx = (x as f32 - sun_x * wf) * 0.92 + (y as f32 - sun_y * hf) * 0.38;
                    let ry = -(x as f32 - sun_x * wf) * 0.38 + (y as f32 - sun_y * hf) * 0.92;
                    let ring_d = ((rx / (sun_r * 1.9)).powi(2) + (ry / (sun_r * 0.42)).powi(2)).sqrt();
                    if (ring_d - 1.0).abs() < 0.09 && ry > -sun_r * 0.12 {
                        col = lerp3(col, (1.0, 1.0, 1.0), 0.55);
                    }
                }
                1 => {
                    // Retrowave sliced sun
                    if px_dist < sun_r {
                        let stripe = ((y as f32 - sun_y * hf) / (sun_r * 0.16)).sin();
                        if ny < sun_y + 0.04 || stripe > -0.15 {
                            let gt = ((sun_y + 0.2 - ny) * 2.5).clamp(0.0, 1.0);
                            col = lerp3(col, lerp3(c_glow, (1.0, 0.95, 0.80), gt), 0.92);
                        }
                    }
                }
                2 => {
                    // Sharp diamond crystal emblem
                    let manh = (x as f32 - sun_x * wf).abs() * 0.95 + (y as f32 - sun_y * hf).abs() * 0.72;
                    if manh < sun_r * 1.05 {
                        let edge = 1.0 - (manh / (sun_r * 1.05));
                        let facet = if x as f32 > sun_x * wf { 0.82 } else { 1.0 };
                        col = lerp3(col, (c_glow.0 * facet + 0.25, c_glow.1 * facet + 0.25, c_glow.2 * facet + 0.25), 0.45 + edge * 0.45);
                    }
                }
                3 => {
                    // Twin concentric rings
                    let ring = (px_dist / sun_r - 1.0).abs();
                    let ring2 = (px_dist / (sun_r * 0.62) - 1.0).abs();
                    if ring < 0.09 || ring2 < 0.08 {
                        col = lerp3(col, lerp3(c_glow, (1.0, 1.0, 1.0), 0.6), 0.78);
                    }
                }
                _ => {
                    // Bold diagonal speed chevrons
                    let u = (nx - 0.5).abs();
                    let v = ny - (sun_y - 0.06);
                    if (v - u * 0.8).abs() < 0.055 && u < 0.34 {
                        col = lerp3(col, (1.0, 1.0, 1.0), 0.62);
                    } else if (v - 0.14 - u * 0.8).abs() < 0.045 && u < 0.28 {
                        col = lerp3(col, c_glow, 0.75);
                    }
                }
            }

            // Layered mountain / dune silhouette across lower third
            let wave1 = 0.66 + 0.07 * (nx * 5.2 + seed as f32).sin() + 0.04 * (nx * 11.7 + seed as f32 * 0.5).cos();
            let wave2 = 0.77 + 0.05 * (nx * 7.5 - seed as f32 * 0.8).sin() + 0.03 * (nx * 16.0).cos();
            if ny > wave1 {
                let dark = lerp3(c_bot, (0.04, 0.05, 0.08), 0.42);
                col = lerp3(col, dark, 0.72);
            }
            if ny > wave2 {
                let darker = lerp3(c_bot, (0.02, 0.025, 0.04), 0.68);
                col = lerp3(col, darker, 0.90);
            }

            // Subtle vignette
            let vx = (nx - 0.5) * 2.0;
            let vy = (ny - 0.5) * 2.0;
            let vig = (1.0 - (vx * vx + vy * vy) * 0.22).clamp(0.45, 1.0);

            tex.set(
                x,
                y,
                (col.0 * vig * 255.0).clamp(0.0, 255.0) as u8,
                (col.1 * vig * 255.0).clamp(0.0, 255.0) as u8,
                (col.2 * vig * 255.0).clamp(0.0, 255.0) as u8,
                255,
            );
        }
    }

    // Crisp star / bokeh sparkles in upper half
    for s in 0..24u32 {
        let sx = (hash_u32(seed.wrapping_mul(31).wrapping_add(s * 7)) % (w as u32)) as usize;
        let sy = (hash_u32(seed.wrapping_mul(17).wrapping_add(s * 13)) % ((h * 55 / 100) as u32)) as usize;
        let r = if s % 7 == 0 { 2usize } else { 1usize };
        let alpha = if s % 5 == 0 { 0.85 } else { 0.45 };
        for oy in 0..=r {
            for ox in 0..=r {
                tex.blend(sx + ox, sy + oy, 1.0, 1.0, 1.0, alpha);
            }
        }
    }

    if !title.is_empty() {
        draw_artwork_title(&mut tex, fonts, title, sub, title_y, title_sz);
    }
    tex
}

// -------------------------------------------------------------------------------------------------
// Faithful 1600×900 CPU rasterizer over `nx2flow_gl::core::draw::DrawList`

struct Surface {
    w: usize,
    h: usize,
    px: Vec<u8>, // RGB or RGBA (4 bytes per pixel)
}

impl Surface {
    fn new(w: usize, h: usize) -> Self {
        Self { w, h, px: vec![0u8; w * h * 4] }
    }

    #[inline]
    fn blend_px(&mut self, x: usize, y: usize, sr: f32, sg: f32, sb: f32, sa: f32) {
        if sa <= 0.0005 {
            return;
        }
        let i = (y * self.w + x) * 4;
        let inv = 1.0 - sa.clamp(0.0, 1.0);
        let sa = sa.clamp(0.0, 1.0);
        let dr = self.px[i] as f32 / 255.0;
        let dg = self.px[i + 1] as f32 / 255.0;
        let db = self.px[i + 2] as f32 / 255.0;
        self.px[i] = ((sr * sa + dr * inv).clamp(0.0, 1.0) * 255.0 + 0.5) as u8;
        self.px[i + 1] = ((sg * sa + dg * inv).clamp(0.0, 1.0) * 255.0 + 0.5) as u8;
        self.px[i + 2] = ((sb * sa + db * inv).clamp(0.0, 1.0) * 255.0 + 0.5) as u8;
        self.px[i + 3] = 255;
    }

    fn write_ppm(&self, path: &Path) {
        let mut f = fs::File::create(path).expect("create ppm");
        write!(f, "P6\n{} {}\n255\n", self.w, self.h).unwrap();
        let mut rgb = Vec::with_capacity(self.w * self.h * 3);
        for chunk in self.px.chunks_exact(4) {
            rgb.push(chunk[0]);
            rgb.push(chunk[1]);
            rgb.push(chunk[2]);
        }
        f.write_all(&rgb).unwrap();
    }
}

#[inline]
fn rounded_box_sdf(px: f32, py: f32, half_w: f32, half_h: f32, radius: f32) -> f32 {
    let r = radius.min(half_w).min(half_h).max(0.0);
    let qx = px.abs() - (half_w - r);
    let qy = py.abs() - (half_h - r);
    let out = (qx.max(0.0).powi(2) + qy.max(0.0).powi(2)).sqrt();
    let inside = qx.max(qy).min(0.0);
    out + inside - r
}

fn box_blur_rgba(src: &RgbaTex, tw: usize, th: usize, radius: usize, passes: usize) -> RgbaTex {
    let mut cur = RgbaTex::new(tw, th);
    for y in 0..th {
        let v = (y as f32 + 0.5) / th as f32;
        for x in 0..tw {
            let u = (x as f32 + 0.5) / tw as f32;
            let (r, g, b, a) = src.sample_bilinear(u, v);
            cur.set(x, y, (r * 255.0) as u8, (g * 255.0) as u8, (b * 255.0) as u8, (a * 255.0) as u8);
        }
    }
    let mut tmp = RgbaTex::new(tw, th);
    let diam = (radius * 2 + 1) as f32;
    for _ in 0..passes {
        // Horizontal pass
        for y in 0..th {
            for x in 0..tw {
                let mut sr = 0.0;
                let mut sg = 0.0;
                let mut sb = 0.0;
                for k in -(radius as isize)..=(radius as isize) {
                    let sx = (x as isize + k).clamp(0, tw as isize - 1) as usize;
                    let i = (y * tw + sx) * 4;
                    sr += cur.px[i] as f32;
                    sg += cur.px[i + 1] as f32;
                    sb += cur.px[i + 2] as f32;
                }
                tmp.set(x, y, (sr / diam) as u8, (sg / diam) as u8, (sb / diam) as u8, 255);
            }
        }
        // Vertical pass
        for y in 0..th {
            for x in 0..tw {
                let mut sr = 0.0;
                let mut sg = 0.0;
                let mut sb = 0.0;
                for k in -(radius as isize)..=(radius as isize) {
                    let sy = (y as isize + k).clamp(0, th as isize - 1) as usize;
                    let i = (sy * tw + x) * 4;
                    sr += tmp.px[i] as f32;
                    sg += tmp.px[i + 1] as f32;
                    sb += tmp.px[i + 2] as f32;
                }
                cur.set(x, y, (sr / diam) as u8, (sg / diam) as u8, (sb / diam) as u8, 255);
            }
        }
    }
    cur
}

fn intersect_rect(a: Rect, b: Rect) -> (i32, i32, i32, i32) {
    let x0 = a.x.max(b.x).floor().max(0.0) as i32;
    let y0 = a.y.max(b.y).floor().max(0.0) as i32;
    let x1 = a.right().min(b.right()).ceil().min(W as f32) as i32;
    let y1 = a.bottom().min(b.bottom()).ceil().min(H as f32) as i32;
    (x0, y0, x1, y1)
}

fn rasterize(dl: &DrawList, fonts: &mut FontAtlas, textures: &[Option<RgbaTex>], out_path: &Path) {
    let mut fb = Surface::new(W, H);
    for chunk in fb.px.chunks_exact_mut(4) {
        chunk[0] = 0x11;
        chunk[1] = 0x13;
        chunk[2] = 0x17;
        chunk[3] = 0xFF;
    }

    let full = Rect::new(0.0, 0.0, W as f32, H as f32);
    let mut clip_stack: Vec<Rect> = vec![full];

    for cmd in &dl.cmds {
        let cur_clip = *clip_stack.last().unwrap_or(&full);
        match cmd {
            DrawCmd::PushClip(r) => {
                let ix0 = cur_clip.x.max(r.x);
                let iy0 = cur_clip.y.max(r.y);
                let ix1 = cur_clip.right().min(r.right());
                let iy1 = cur_clip.bottom().min(r.bottom());
                clip_stack.push(Rect::new(ix0, iy0, (ix1 - ix0).max(0.0), (iy1 - iy0).max(0.0)));
            }
            DrawCmd::PopClip => {
                if clip_stack.len() > 1 {
                    clip_stack.pop();
                }
            }
            DrawCmd::RoundedRect { rect, radius, fill, border_color, border_width } => {
                let (x0, y0, x1, y1) = intersect_rect(*rect, cur_clip);
                let hw = rect.w * 0.5;
                let hh = rect.h * 0.5;
                let cx = rect.x + hw;
                let cy = rect.y + hh;
                let aa = 0.7;
                for y in y0..y1 {
                    let py = y as f32 + 0.5 - cy;
                    for x in x0..x1 {
                        let px = x as f32 + 0.5 - cx;
                        let d = rounded_box_sdf(px, py, hw, hh, *radius);
                        let outer_cov = ((0.5 - d / aa) * 0.5 + 0.5).clamp(0.0, 1.0);
                        if outer_cov <= 0.001 {
                            continue;
                        }
                        if *border_width > 0.01 && border_color.a > 0.001 {
                            let inner_d = d + *border_width;
                            let inner_cov = ((0.5 - inner_d / aa) * 0.5 + 0.5).clamp(0.0, 1.0);
                            if fill.a > 0.001 && inner_cov > 0.001 {
                                fb.blend_px(x as usize, y as usize, fill.r, fill.g, fill.b, fill.a * inner_cov);
                            }
                            let stroke_cov = (outer_cov - inner_cov).clamp(0.0, 1.0);
                            if stroke_cov > 0.001 {
                                fb.blend_px(
                                    x as usize,
                                    y as usize,
                                    border_color.r,
                                    border_color.g,
                                    border_color.b,
                                    border_color.a * stroke_cov,
                                );
                            }
                        } else if fill.a > 0.001 {
                            fb.blend_px(x as usize, y as usize, fill.r, fill.g, fill.b, fill.a * outer_cov);
                        }
                    }
                }
            }
            DrawCmd::LinearGradient { rect, radius, top, bottom, dir } => {
                let (x0, y0, x1, y1) = intersect_rect(*rect, cur_clip);
                let hw = rect.w * 0.5;
                let hh = rect.h * 0.5;
                let cx = rect.x + hw;
                let cy = rect.y + hh;
                let aa = 0.7;
                for y in y0..y1 {
                    let py = y as f32 + 0.5 - cy;
                    let v = ((y as f32 + 0.5 - rect.y) / rect.h.max(1.0)).clamp(0.0, 1.0);
                    for x in x0..x1 {
                        let px = x as f32 + 0.5 - cx;
                        let cov = if *radius > 0.01 {
                            let d = rounded_box_sdf(px, py, hw, hh, *radius);
                            ((0.5 - d / aa) * 0.5 + 0.5).clamp(0.0, 1.0)
                        } else {
                            1.0
                        };
                        if cov <= 0.001 {
                            continue;
                        }
                        let t = match dir {
                            GradientDir::Vertical => v,
                            GradientDir::DiagonalTopLeftToBottomRight => {
                                let u = ((x as f32 + 0.5 - rect.x) / rect.w.max(1.0)).clamp(0.0, 1.0);
                                (u + v) * 0.5
                            }
                        };
                        let r = top.r + (bottom.r - top.r) * t;
                        let g = top.g + (bottom.g - top.g) * t;
                        let b = top.b + (bottom.b - top.b) * t;
                        let a = top.a + (bottom.a - top.a) * t;
                        fb.blend_px(x as usize, y as usize, r, g, b, a * cov);
                    }
                }
            }
            DrawCmd::ImageQuad { texture, corners, size, radius, opacity, saturation, brightness, .. } => {
                let Some(Some(tex)) = textures.get(texture.0 as usize) else {
                    continue;
                };
                let rect = Rect::new(corners[0].0, corners[0].1, size.0, size.1);
                let (x0, y0, x1, y1) = intersect_rect(rect, cur_clip);
                let hw = rect.w * 0.5;
                let hh = rect.h * 0.5;
                let cx = rect.x + hw;
                let cy = rect.y + hh;
                // Center-crop aspect-fill matching GLES2 `draw_image_quad`
                let dst_aspect = rect.w / rect.h.max(1.0);
                let src_aspect = tex.w as f32 / tex.h.max(1) as f32;
                let (su, sv, u_off, v_off) = if src_aspect > dst_aspect {
                    let s = dst_aspect / src_aspect;
                    (s, 1.0, (1.0 - s) * 0.5, 0.0)
                } else {
                    let s = src_aspect / dst_aspect;
                    (1.0, s, 0.0, (1.0 - s) * 0.5)
                };
                let aa = 0.7;
                for y in y0..y1 {
                    let py = y as f32 + 0.5 - cy;
                    let v = v_off + ((y as f32 + 0.5 - rect.y) / rect.h.max(1.0)).clamp(0.0, 1.0) * sv;
                    for x in x0..x1 {
                        let px = x as f32 + 0.5 - cx;
                        let cov = if *radius > 0.01 {
                            let d = rounded_box_sdf(px, py, hw, hh, *radius);
                            ((0.5 - d / aa) * 0.5 + 0.5).clamp(0.0, 1.0)
                        } else {
                            1.0
                        };
                        if cov <= 0.001 {
                            continue;
                        }
                        let u = u_off + ((x as f32 + 0.5 - rect.x) / rect.w.max(1.0)).clamp(0.0, 1.0) * su;
                        let (mut r, mut g, mut b, a) = tex.sample_bilinear(u, v);
                        let lum = 0.2126 * r + 0.7152 * g + 0.0722 * b;
                        r = lum + (r - lum) * *saturation + *brightness;
                        g = lum + (g - lum) * *saturation + *brightness;
                        b = lum + (b - lum) * *saturation + *brightness;
                        fb.blend_px(x as usize, y as usize, r.clamp(0.0, 1.0), g.clamp(0.0, 1.0), b.clamp(0.0, 1.0), a * *opacity * cov);
                    }
                }
            }
            DrawCmd::BlurredBackdrop { texture, rect, darken, opacity, .. } => {
                let Some(Some(tex)) = textures.get(texture.0 as usize) else {
                    continue;
                };
                let blurred = box_blur_rgba(tex, 128, 72, 6, 3);
                let (x0, y0, x1, y1) = intersect_rect(*rect, cur_clip);
                for y in y0..y1 {
                    let v = ((y as f32 + 0.5 - rect.y) / rect.h.max(1.0)).clamp(0.0, 1.0);
                    for x in x0..x1 {
                        let u = ((x as f32 + 0.5 - rect.x) / rect.w.max(1.0)).clamp(0.0, 1.0);
                        let (mut r, mut g, mut b, _) = blurred.sample_bilinear(u, v);
                        let lum = 0.2126 * r + 0.7152 * g + 0.0722 * b;
                        r = (lum + (r - lum) * 1.15 - *darken).clamp(0.0, 1.0);
                        g = (lum + (g - lum) * 1.15 - *darken).clamp(0.0, 1.0);
                        b = (lum + (b - lum) * 1.15 - *darken).clamp(0.0, 1.0);
                        fb.blend_px(x as usize, y as usize, r, g, b, *opacity);
                    }
                }
            }
            DrawCmd::Text { text, x, y, size, tracking, weight, color, max_width, max_lines, align } => {
                if text.is_empty() {
                    continue;
                }
                let lines = if *max_lines > 1 && *max_width > 1.0 {
                    fonts.layout_lines(text, *size, *tracking, *weight, *max_width, *max_lines)
                } else if *max_width > 1.0 && fonts.measure_line(text, *size, *tracking, *weight) > *max_width {
                    fonts.layout_lines(text, *size, *tracking, *weight, *max_width, 1)
                } else {
                    vec![text.clone()]
                };
                let (ascent, _, line_gap) = fonts.line_metrics(*size, *weight);
                let mut cur_y = *y + ascent;
                for line in &lines {
                    let line_w = fonts.measure_line(line, *size, *tracking, *weight);
                    let mut cur_x = match align {
                        TextAlign::Left => *x,
                        TextAlign::Center => {
                            if *max_width > 0.0 {
                                *x + (*max_width - line_w) * 0.5
                            } else {
                                *x - line_w * 0.5
                            }
                        }
                        TextAlign::Right => {
                            if *max_width > 0.0 {
                                *x + *max_width - line_w
                            } else {
                                *x - line_w
                            }
                        }
                    };
                    for ch in line.chars() {
                        let g = fonts.glyph(ch, *size, *weight);
                        if g.width > 0.0 && g.height > 0.0 {
                            let gx0 = (cur_x + g.xmin).round() as i32;
                            let gy0 = (cur_y - (g.ymin + g.height)).round() as i32;
                            let ax0 = (g.u0 * ATLAS_SIZE as f32 + 0.5) as usize;
                            let ay0 = (g.v0 * ATLAS_SIZE as f32 + 0.5) as usize;
                            let gw = g.width as usize;
                            let gh = g.height as usize;
                            let clip_x0 = cur_clip.x.floor() as i32;
                            let clip_y0 = cur_clip.y.floor() as i32;
                            let clip_x1 = cur_clip.right().ceil() as i32;
                            let clip_y1 = cur_clip.bottom().ceil() as i32;
                            for row in 0..gh {
                                let dy = gy0 + row as i32;
                                if dy < clip_y0 || dy >= clip_y1 || dy < 0 || dy >= H as i32 {
                                    continue;
                                }
                                for col in 0..gw {
                                    let dx = gx0 + col as i32;
                                    if dx < clip_x0 || dx >= clip_x1 || dx < 0 || dx >= W as i32 {
                                        continue;
                                    }
                                    let cov = fonts.pixels[(ay0 + row) * ATLAS_SIZE + (ax0 + col)] as f32 / 255.0;
                                    if cov > 0.004 {
                                        fb.blend_px(dx as usize, dy as usize, color.r, color.g, color.b, color.a * cov);
                                    }
                                }
                            }
                        }
                        cur_x += g.advance + *tracking;
                    }
                    cur_y += line_gap;
                }
            }
        }
    }

    fb.write_ppm(out_path);
}

struct DemoGame {
    title: &'static str,
    publisher: &'static str,
    version: &'static str,
    size: &'static str,
    badge: &'static str,
    lmode: &'static str,
    tone: c_int,
    tid: &'static str,
    format: &'static str,
    content: &'static str,
    top: u32,
    bot: u32,
    glow: u32,
    accent: u32,
    motif: usize,
    sub: &'static str,
}

fn cstr_vec(s: &str) -> CString {
    CString::new(s).unwrap()
}

fn main() {
    let out_dir = Path::new("/tmp/nx2-screens");
    fs::create_dir_all(out_dir).expect("create /tmp/nx2-screens");

    let mut fonts = FontAtlas::new();
    let mut cache = TextureCache::new();
    let mut textures: Vec<Option<RgbaTex>> = (0..97).map(|_| None).collect();

    let games = [
        DemoGame {
            title: "Starlight Odyssey",
            publisher: "Vega Works",
            version: "v2.1.0",
            size: "18.4 GB",
            badge: "NS2",
            lmode: "Game Loader",
            tone: 1,
            tid: "0400810000102000",
            format: "NUP Container",
            content: "1 update, 2 DLC",
            top: 0x10183A,
            bot: 0x0A2540,
            glow: 0x2CE5A7,
            accent: 0x2CE5A7,
            motif: 0,
            sub: "EDITION II",
        },
        DemoGame {
            title: "Aether Drift DX",
            publisher: "Kestrel Studio",
            version: "v1.4.2",
            size: "9.8 GB",
            badge: "NS2 ENH",
            lmode: "Game Loader",
            tone: 1,
            tid: "0400334000410000",
            format: "NUP Container",
            content: "1 update",
            top: 0x2E1038,
            bot: 0x120A2A,
            glow: 0xFF4F8B,
            accent: 0xFF5D9E,
            motif: 1,
            sub: "DELUXE",
        },
        DemoGame {
            title: "Crimson Tactics",
            publisher: "Ironpine Games",
            version: "v1.2.0",
            size: "12.1 GB",
            badge: "NS1",
            lmode: "Game Loader",
            tone: 2,
            tid: "0100991000240000",
            format: "NSP Archive",
            content: "1 update, 3 DLC",
            top: 0x4A121C,
            bot: 0x1A0B12,
            glow: 0xFF5B4D,
            accent: 0xFF5E57,
            motif: 2,
            sub: "REMASTERED",
        },
        DemoGame {
            title: "Chrono Kart 2",
            publisher: "Horizon Lab",
            version: "v3.0.1",
            size: "14.2 GB",
            badge: "NS1",
            lmode: "Game Loader",
            tone: 2,
            tid: "0100152000880000",
            format: "NUP Container",
            content: "1 update, 6 DLC",
            top: 0x0B2C5E,
            bot: 0x08152E,
            glow: 0x38BDF8,
            accent: 0x38BDF8,
            motif: 4,
            sub: "TURBO",
        },
        DemoGame {
            title: "Solstice Chronicles",
            publisher: "Amberforge",
            version: "v1.0.8",
            size: "21.6 GB",
            badge: "NS2",
            lmode: "Game Loader",
            tone: 1,
            tid: "0400AA2000910000",
            format: "NUP Container",
            content: "Base game",
            top: 0x3E230B,
            bot: 0x1C100C,
            glow: 0xFFB547,
            accent: 0xFFB547,
            motif: 3,
            sub: "CHRONICLES",
        },
        DemoGame {
            title: "Neon Forge",
            publisher: "Bytewave",
            version: "v1.7.0",
            size: "6.4 GB",
            badge: "NS1",
            lmode: "LayeredFS",
            tone: 2,
            tid: "0100550000390000",
            format: "Game Folder (Loader + LFS)",
            content: "1 update",
            top: 0x122A3A,
            bot: 0x0A1320,
            glow: 0x4DF0D0,
            accent: 0x4DF0D0,
            motif: 2,
            sub: "OVERDRIVE",
        },
        DemoGame {
            title: "Frostbite Rally",
            publisher: "Nordic Pixel",
            version: "v2.0.3",
            size: "8.1 GB",
            badge: "NS1",
            lmode: "Game Loader",
            tone: 2,
            tid: "0100770000440000",
            format: "NSP Archive",
            content: "1 update",
            top: 0x102840,
            bot: 0x0A1828,
            glow: 0x7DD3FC,
            accent: 0x7DD3FC,
            motif: 4,
            sub: "ALPINE",
        },
        DemoGame {
            title: "Pixel Arena",
            publisher: "Arcade Collective",
            version: "v1.1.4",
            size: "3.2 GB",
            badge: "NRO",
            lmode: "Homebrew",
            tone: 3,
            tid: "0000000000000000",
            format: "Homebrew NRO",
            content: "Homebrew",
            top: 0x241B4B,
            bot: 0x110E28,
            glow: 0x818CF8,
            accent: 0x818CF8,
            motif: 3,
            sub: "BREW",
        },
        DemoGame {
            title: "Echoes of Verdant",
            publisher: "Leafline",
            version: "v1.3.0",
            size: "15.7 GB",
            badge: "NS2",
            lmode: "Game Loader",
            tone: 1,
            tid: "0400220000660000",
            format: "NUP Container",
            content: "1 update",
            top: 0x0E3026,
            bot: 0x091A16,
            glow: 0x34D399,
            accent: 0x34D399,
            motif: 0,
            sub: "WILDERNESS",
        },
        DemoGame {
            title: "Solaris Zero",
            publisher: "Cinder Lab",
            version: "v1.9.1",
            size: "11.3 GB",
            badge: "NS1",
            lmode: "Game Loader",
            tone: 2,
            tid: "0100880000510000",
            format: "NUP Container",
            content: "1 update",
            top: 0x3A1628,
            bot: 0x180C18,
            glow: 0xFB7185,
            accent: 0xFB7185,
            motif: 1,
            sub: "ZERO",
        },
        DemoGame {
            title: "Harbor Tales",
            publisher: "Bluecrest",
            version: "v1.0.4",
            size: "4.6 GB",
            badge: "NS1",
            lmode: "Game Loader",
            tone: 2,
            tid: "0100440000190000",
            format: "NSP Archive",
            content: "Base game",
            top: 0x103642,
            bot: 0x0A1F28,
            glow: 0x2DD4BF,
            accent: 0x2DD4BF,
            motif: 0,
            sub: "VOYAGE",
        },
        DemoGame {
            title: "Thunder Mech",
            publisher: "Steelworks",
            version: "v2.4.0",
            size: "19.0 GB",
            badge: "NS2 ENH",
            lmode: "Game Loader",
            tone: 1,
            tid: "0400990000770000",
            format: "NUP Container",
            content: "1 update, 1 DLC",
            top: 0x262630,
            bot: 0x11121A,
            glow: 0xFACC15,
            accent: 0xFACC15,
            motif: 2,
            sub: "UNIT 09",
        },
        DemoGame {
            title: "Cloudline Express",
            publisher: "Railsmith",
            version: "v1.2.1",
            size: "5.2 GB",
            badge: "NS1",
            lmode: "Game Loader",
            tone: 2,
            tid: "0100310000280000",
            format: "NSP Archive",
            content: "Base game",
            top: 0x1A2E50,
            bot: 0x0D182C,
            glow: 0x93C5FD,
            accent: 0x93C5FD,
            motif: 4,
            sub: "EXPRESS",
        },
        DemoGame {
            title: "Magma Run",
            publisher: "Emberline",
            version: "v1.5.0",
            size: "3.9 GB",
            badge: "NS1",
            lmode: "Game Loader",
            tone: 2,
            tid: "0100660000930000",
            format: "NUP Container",
            content: "1 update",
            top: 0x45180E,
            bot: 0x1C0A08,
            glow: 0xFB923C,
            accent: 0xFB923C,
            motif: 1,
            sub: "INFERNO",
        },
        DemoGame {
            title: "Prism Garden",
            publisher: "Pastel Co.",
            version: "v1.1.0",
            size: "2.8 GB",
            badge: "NS1",
            lmode: "Game Loader",
            tone: 2,
            tid: "0100250000330000",
            format: "NSP Archive",
            content: "Base game",
            top: 0x351E46,
            bot: 0x1B1432,
            glow: 0xE879F9,
            accent: 0xE879F9,
            motif: 3,
            sub: "BOTANICA",
        },
        DemoGame {
            title: "Orbital Cargo",
            publisher: "Deepdock",
            version: "v1.0.2",
            size: "7.5 GB",
            badge: "NS1",
            lmode: "LayeredFS",
            tone: 2,
            tid: "0100190000590000",
            format: "LayeredFS Folder",
            content: "1 update",
            top: 0x152536,
            bot: 0x0B131C,
            glow: 0x60A5FA,
            accent: 0x60A5FA,
            motif: 0,
            sub: "SECTOR 4",
        },
        DemoGame {
            title: "Velvet Noir",
            publisher: "Midnight Press",
            version: "v1.0.9",
            size: "8.8 GB",
            badge: "NS1",
            lmode: "Game Loader",
            tone: 2,
            tid: "0100720000610000",
            format: "NUP Container",
            content: "Base game",
            top: 0x1E1B24,
            bot: 0x0E0C12,
            glow: 0xF43F5E,
            accent: 0xF43F5E,
            motif: 2,
            sub: "CASE FILE",
        },
        DemoGame {
            title: "Skyward Trials",
            publisher: "Aerie Works",
            version: "v1.6.0",
            size: "13.4 GB",
            badge: "NS2",
            lmode: "Game Loader",
            tone: 1,
            tid: "0400540000830000",
            format: "NUP Container",
            content: "1 update",
            top: 0x113250,
            bot: 0x0A1C30,
            glow: 0x67E8F9,
            accent: 0x67E8F9,
            motif: 4,
            sub: "ASCENT",
        },
    ];

    // Allocate square icon, vertical cover, and hero backdrop textures
    let mut icon_keys = Vec::with_capacity(games.len());
    let mut cover_keys = Vec::with_capacity(games.len());
    let mut hero_keys = Vec::with_capacity(games.len());

    for (i, g) in games.iter().enumerate() {
        let seed = (i as u32 + 1) * 1337;
        let ik = 1000u64 + i as u64;
        let ck = 2000u64 + i as u64;
        let hk = 3000u64 + i as u64;

        let (islot, _) = cache.allocate_slot(ik);
        textures[islot] = Some(make_art(256, 256, g.top, g.bot, g.glow, g.motif, seed, &mut fonts, g.title, "", 0.72, 24.0));
        icon_keys.push(ik);

        let (cslot, _) = cache.allocate_slot(ck);
        textures[cslot] = Some(make_art(316, 458, g.top, g.bot, g.glow, g.motif, seed + 5, &mut fonts, g.title, g.sub, 0.74, 30.0));
        cover_keys.push(ck);

        if i < 6 {
            let (hslot, _) = cache.allocate_slot(hk);
            textures[hslot] = Some(make_art(640, 360, g.top, g.bot, g.glow, g.motif, seed + 11, &mut fonts, "", "", 0.5, 24.0));
            hero_keys.push(hk);
        } else {
            hero_keys.push(0);
        }
    }

    let c_views: Vec<CString> = ["All games", "Switch 2", "Switch 1", "Homebrew", "Installed", "Everything"]
        .iter()
        .map(|s| cstr_vec(s))
        .collect();
    let view_ptrs: Vec<*const c_char> = c_views.iter().map(|s| s.as_ptr()).collect();

    let titles_c: Vec<CString> = games.iter().map(|g| cstr_vec(g.title)).collect();
    let pubs_c: Vec<CString> = games.iter().map(|g| cstr_vec(g.publisher)).collect();
    let vers_c: Vec<CString> = games.iter().map(|g| cstr_vec(g.version)).collect();
    let sizes_c: Vec<CString> = games.iter().map(|g| cstr_vec(g.size)).collect();
    let badges_c: Vec<CString> = games.iter().map(|g| cstr_vec(g.badge)).collect();
    let lmodes_c: Vec<CString> = games.iter().map(|g| cstr_vec(g.lmode)).collect();
    let empty_c = cstr_vec("");

    let build_items = |use_covers: bool| -> Vec<Nx2ShelfItem> {
        games
            .iter()
            .enumerate()
            .map(|(i, g)| Nx2ShelfItem {
                title: titles_c[i].as_ptr(),
                publisher: pubs_c[i].as_ptr(),
                version: vers_c[i].as_ptr(),
                size_text: sizes_c[i].as_ptr(),
                badge: badges_c[i].as_ptr(),
                slot_text: empty_c.as_ptr(),
                note: empty_c.as_ptr(),
                error: empty_c.as_ptr(),
                launch_mode: lmodes_c[i].as_ptr(),
                platform_tone: g.tone,
                tex_key: if use_covers { cover_keys[i] } else { icon_keys[i] },
                tex_w: if use_covers { 316 } else { 256 },
                tex_h: if use_covers { 458 } else { 256 },
                is_full_wrap: 0,
                is_folder: 0,
                folder_rgb: 0,
                place: i as c_int,
                slot: -1,
            })
            .collect()
    };

    let items_icons = build_items(false);
    let items_covers = build_items(true);

    let src_lbl = cstr_vec("SD Card");
    let mut theme = Nx2Theme::default();
    theme.light = 0;
    theme.show_fps = 1;
    theme.show_labels = 1;
    theme.fps = 60.0;
    theme.source_kind = 0;
    theme.source_label = src_lbl.as_ptr();

    let mut sys = SysStatus::default();
    sys.battery_pct = 86;
    sys.charging = false;
    sys.clock[..5].copy_from_slice(b"09:42");

    let mtp_idle = Nx2MtpStatus::default();
    let mut dl = DrawList::default();
    let mut hits = Vec::new();

    let mut render_shelf = |name: &str, mode: c_int, sel: usize, pos: f32, scroll: f32, items: &[Nx2ShelfItem], fonts: &mut FontAtlas| {
        let g = &games[sel];
        let tid = cstr_vec(g.tid);
        let fmt = cstr_vec(g.format);
        let loc = cstr_vec("SD Card");
        let path = cstr_vec(&format!("/nx2-flow/games/{}.nup", g.title.replace(' ', "")));
        let content = cstr_vec(g.content);
        let save = cstr_vec("Default  ·  64.0 MB");
        let modified = cstr_vec("Dec 30, 2026");

        let frame = Nx2ShelfFrame {
            view_names: view_ptrs.as_ptr(),
            view_count: view_ptrs.len() as c_int,
            active_view: 0,
            open_group: core::ptr::null(),
            items: items.as_ptr(),
            item_count: items.len() as c_int,
            selected_index: sel as c_int,
            position: pos,
            total_count: items.len() as c_int,
            hero_tex_key: hero_keys[sel],
            accent_rgb: g.accent,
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
            sel_title_id: tid.as_ptr(),
            sel_format: fmt.as_ptr(),
            sel_location: loc.as_ptr(),
            sel_path: path.as_ptr(),
            sel_content: content.as_ptr(),
            sel_save_info: save.as_ptr(),
            sel_modified: modified.as_ptr(),
            scroll_pos: scroll,
        };
        let mut ctx = UiCtx::new(&mut dl, fonts, &cache, &mut hits, &theme, sys, mtp_idle);
        ctx.draw_shelf(&frame);
        let p = out_dir.join(format!("{name}.ppm"));
        rasterize(&dl, fonts, &textures, &p);
        println!("rendered {}", p.display());
    };

    // 1. Cover Flow (portrait vertical covers, dynamic accent, blurred hero)
    render_shelf("modern-coverflow", 3, 2, 2.0, 0.0, &items_covers, &mut fonts);
    // 2. Grid 6x3 icon wall
    render_shelf("modern-grid", 0, 1, 1.0, 0.0, &items_icons, &mut fonts);
    // 3. Compact 6x4 + right info sidebar
    render_shelf("modern-compact", 1, 0, 0.0, 0.0, &items_icons, &mut fonts);
    // 4. Docket 8-slot dock + dual-card hero & 9-row inspector
    render_shelf("modern-docket", 2, 3, 3.0, 0.0, &items_icons, &mut fonts);
    // 5. List Detail 10-row list + preview card
    render_shelf("modern-list", 4, 4, 4.0, 0.0, &items_icons, &mut fonts);

    // 6. Appearance & Layout Studio (Themes tab)
    {
        let th_data: [(&str, &str, &str, &str, u32, u32, u32, u32, &str, &str, &str, &str); 6] = [
            ("Default (Cocoon)", "Built-in · Dynamic", "Balanced dark/light glass with per-game icon accent extraction and blurred hero backdrops.", "ACTIVE", 0xFF111317, 0xFF1B1E24, 0xFF2CE5A7, 0xFFFFFFFF, "Dynamic", "22 px", "Full Blur", "Any"),
            ("Midnight Glass", "Built-in · Translucent", "Deep indigo glass surfaces with cool cyan accents and crisp layered backdrop depth.", "", 0xFF0A0E18, 0xFF131A2B, 0xFF38BDF8, 0xFFF0F6FF, "Dynamic", "24 px", "Deep Blur", "Dark"),
            ("Sakura", "Built-in · Warm", "Soft twilight plum surfaces paired with blossom-pink highlights and gentle rounding.", "", 0xFF1A101B, 0xFF281929, 0xFFFF7EB6, 0xFFFFF4FA, "Locked", "26 px", "Soft Blur", "Both"),
            ("Switch Classic", "Built-in · Console", "Crisp high-contrast console aesthetic with neon-red/cyan highlights and subtle motion.", "", 0xFF18181A, 0xFF242428, 0xFFE60012, 0xFFFFFFFF, "Locked", "16 px", "Light Dim", "Both"),
            ("Phosphor", "Built-in · Retro CRT", "Deep charcoal surfaces with crisp phosphor-green accents and tighter geometric radii.", "", 0xFF0C120E, 0xFF141E17, 0xFF4ADE80, 0xFFE6FFED, "Locked", "10 px", "Suppressed", "Dark"),
            ("Minimal Matte", "Built-in · Flat", "Clean matte slate cards with backdrops suppressed for maximum focus and contrast.", "", 0xFF141619, 0xFF1F2227, 0xFF93C5FD, 0xFFF5F7FA, "Dynamic", "18 px", "Off", "Both"),
        ];
        let mut s_name = Vec::new();
        let mut s_sub = Vec::new();
        let mut s_desc = Vec::new();
        let mut s_badge = Vec::new();
        let mut s_sp1 = Vec::new();
        let mut s_sp2 = Vec::new();
        let mut s_sp3 = Vec::new();
        let mut s_sp4 = Vec::new();
        for t in &th_data {
            s_name.push(cstr_vec(t.0));
            s_sub.push(cstr_vec(t.1));
            s_desc.push(cstr_vec(t.2));
            s_badge.push(cstr_vec(t.3));
            s_sp1.push(cstr_vec(t.8));
            s_sp2.push(cstr_vec(t.9));
            s_sp3.push(cstr_vec(t.10));
            s_sp4.push(cstr_vec(t.11));
        }
        let aitems: Vec<Nx2AppearanceItem> = th_data
            .iter()
            .enumerate()
            .map(|(i, t)| Nx2AppearanceItem {
                name: s_name[i].as_ptr(),
                sub: s_sub[i].as_ptr(),
                description: s_desc[i].as_ptr(),
                error: core::ptr::null(),
                badge: s_badge[i].as_ptr(),
                is_active: if i == 0 { 1 } else { 0 },
                layout_id: 2,
                swatch_bg: t.4,
                swatch_card: t.5,
                swatch_accent: t.6,
                swatch_text: t.7,
                spec1: s_sp1[i].as_ptr(),
                spec2: s_sp2[i].as_ptr(),
                spec3: s_sp3[i].as_ptr(),
                spec4: s_sp4[i].as_ptr(),
            })
            .collect();

        let hk = [cstr_vec("A"), cstr_vec("L / R"), cstr_vec("ZL / ZR"), cstr_vec("X"), cstr_vec("Y"), cstr_vec("B")];
        let hl = [cstr_vec("Apply"), cstr_vec("Tab"), cstr_vec("Light"), cstr_vec("Export"), cstr_vec("Reload"), cstr_vec("Back")];
        let hints = [
            Nx2Hint { key: hk[0].as_ptr(), label: hl[0].as_ptr(), primary: 1 },
            Nx2Hint { key: hk[1].as_ptr(), label: hl[1].as_ptr(), primary: 0 },
            Nx2Hint { key: hk[2].as_ptr(), label: hl[2].as_ptr(), primary: 0 },
            Nx2Hint { key: hk[3].as_ptr(), label: hl[3].as_ptr(), primary: 0 },
            Nx2Hint { key: hk[4].as_ptr(), label: hl[4].as_ptr(), primary: 0 },
            Nx2Hint { key: hk[5].as_ptr(), label: hl[5].as_ptr(), primary: 0 },
        ];

        // Live preview Midnight Glass!
        let mut t_theme = theme;
        t_theme.skin = Nx2ThemeSkin {
            active: 1,
            dynamic_accent: 0,
            bg: 0xFF0A0E18,
            bg_bottom: 0xFF070A12,
            card: 0xFF131A2B,
            card_soft: 0xEB151D30,
            raised: 0xFF1C263D,
            pill: 0xEC1B243A,
            border: 0x22FFFFFF,
            text: 0xF5F0F6FF,
            text_dim: 0xFF93A4C3,
            text_faint: 0xFF647594,
            accent: 0xFF38BDF8,
            accent_on: 0xFF08131D,
            sw2: 0xFFFF4D6D,
            sw1: 0xFF60A5FA,
            card_radius: 24.0,
            tile_radius: 0.0,
            card_alpha: 0.0,
            backdrop_blur: 0.9,
            backdrop_dim: 0.3,
            backdrop_opacity: 0.5,
            wallpaper_tex_key: 0,
            wallpaper_over_hero: 0,
        };
        let af = Nx2AppearanceFrame {
            active_tab: 1,
            active_layout: 2,
            preview_layout: 2,
            is_light: 0,
            items: aitems.as_ptr(),
            item_count: aitems.len() as c_int,
            cursor: 1,
            hints: hints.as_ptr(),
            hint_count: hints.len() as c_int,
        };
        let mut ctx = UiCtx::new(&mut dl, &mut fonts, &cache, &mut hits, &t_theme, sys, mtp_idle);
        ctx.draw_appearance(&af);
        let p = out_dir.join("modern-appearance.ppm");
        rasterize(&dl, &mut fonts, &textures, &p);
        println!("rendered {}", p.display());
    }

    // 7. Transfer Hub (Active Switch 2 USB 3.0 SuperSpeed MTP transfer + Wi-Fi standby)
    {
        let mut mtp = Nx2MtpStatus::default();
        mtp.state = 4; // Transfer
        mtp.active = 1;
        mtp.dir = 2; // ToSwitch
        mtp.current_done = 14_820_000_000;
        mtp.current_total = 24_500_000_000;
        mtp.total_files = 3;
        mtp.total_bytes = 28_400_000_000;
        mtp.speed_bps = 112 * 1024 * 1024; // 112.0 MB/s
        mtp.elapsed_ms = 132_000;
        mtp.usb_mps = 1024; // USB 3.0 SuperSpeed
        let fname = b"StarlightOdyssey.nup\0";
        mtp.current_file[..fname.len()].copy_from_slice(fname);

        let addr = cstr_vec("192.168.1.42");
        let status = cstr_vec("Waiting for connection...");
        let logs = [
            cstr_vec("Receiver listening on TCP port 5000"),
            cstr_vec("USB MTP responder active (64-bit SendObjectPropList)"),
            cstr_vec("SD card free space: 318.4 GB (exFAT)"),
        ];
        let log_ptrs: Vec<*const c_char> = logs.iter().map(|s| s.as_ptr()).collect();
        let hk = [cstr_vec("Y"), cstr_vec("B")];
        let hl = [cstr_vec("Stop USB MTP"), cstr_vec("Back")];
        let hints = [
            Nx2Hint { key: hk[0].as_ptr(), label: hl[0].as_ptr(), primary: 0 },
            Nx2Hint { key: hk[1].as_ptr(), label: hl[1].as_ptr(), primary: 0 },
        ];
        let tf = Nx2TransferFrame {
            address: addr.as_ptr(),
            port: 5000,
            net_status: status.as_ptr(),
            net_busy: 0,
            net_done: 0,
            net_total: 0,
            net_speed_bps: 0.0,
            net_files: 0,
            net_bytes: 0,
            net_note: core::ptr::null(),
            log_lines: log_ptrs.as_ptr(),
            log_count: log_ptrs.len() as c_int,
            hints: hints.as_ptr(),
            hint_count: hints.len() as c_int,
        };
        let mut ctx = UiCtx::new(&mut dl, &mut fonts, &cache, &mut hits, &theme, sys, mtp);
        ctx.draw_transfer(&tf);
        let p = out_dir.join("modern-transfer-mtp.ppm");
        rasterize(&dl, &mut fonts, &textures, &p);
        println!("rendered {}", p.display());
    }
}
