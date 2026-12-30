//! Shared OpenGL ES 2.0 / OpenGL 3.2 Core renderer executing `kanso-core` DrawLists.

use alloc::ffi::CString;
use alloc::vec;
use alloc::vec::Vec;
use core::ffi::{c_char, c_void};

use crate::core::draw::{DrawCmd, DrawList, GradientDir, Rect, TextAlign, TextureId};
use crate::core::font::{FontAtlas, FontWeight, ATLAS_SIZE};
use crate::core::image::RgbaImage;
use crate::core::tokens::Color;

use crate::gl_api::*;
use crate::shaders;

const BLUR_W: i32 = 480;
const BLUR_H: i32 = 270;

struct Program {
    id: GLuint,
}

impl Program {
    unsafe fn compile(gl: &GlApi, vs_src: &str, fs_src: &str, attribs: &[(GLuint, &str)]) -> Self {
        let vs = compile_shader(gl, GL_VERTEX_SHADER, vs_src);
        let fs = compile_shader(gl, GL_FRAGMENT_SHADER, fs_src);
        let id = (gl.create_program)();
        (gl.attach_shader)(id, vs);
        (gl.attach_shader)(id, fs);
        for &(slot, name) in attribs {
            let cname = CString::new(name).unwrap();
            (gl.bind_attrib_location)(id, slot, cname.as_ptr());
        }
        (gl.link_program)(id);
        let mut status: GLint = 0;
        (gl.get_programiv)(id, GL_LINK_STATUS, &mut status);
        (gl.delete_shader)(vs);
        (gl.delete_shader)(fs);
        Self { id }
    }

    unsafe fn uniform(&self, gl: &GlApi, name: &str) -> GLint {
        let cname = CString::new(name).unwrap();
        (gl.get_uniform_location)(self.id, cname.as_ptr())
    }
}

unsafe fn compile_shader(gl: &GlApi, kind: GLenum, src: &str) -> GLuint {
    let sh = (gl.create_shader)(kind);
    let ptr = src.as_ptr() as *const c_char;
    let len = src.len() as GLint;
    (gl.shader_source)(sh, 1, &ptr, &len);
    (gl.compile_shader)(sh);
    sh
}

pub struct GlRenderer {
    gl: GlApi,
    vao: GLuint,
    vbo: GLuint,

    prog_rect: Program,
    prog_grad: Program,
    prog_img: Program,
    prog_blur: Program,
    prog_text: Program,

    atlas_tex: GLuint,
    placeholder_tex: GLuint,
    textures: Vec<GLuint>,
    tex_sizes: Vec<(u32, u32)>,

    blur_fbo: [GLuint; 2],
    blur_tex: [GLuint; 2],
    last_blur_src: Option<GLuint>,

    last_dpi: f32,
    atlas_full_upload: bool,
}

impl GlRenderer {
    pub fn new(gl: GlApi) -> Self {
        unsafe {
            let mut vao = 0;
            if let (Some(gen_vao), Some(bind_vao)) = (gl.gen_vertex_arrays, gl.bind_vertex_array) {
                gen_vao(1, &mut vao);
                bind_vao(vao);
            }

            let mut vbo = 0;
            (gl.gen_buffers)(1, &mut vbo);
            (gl.bind_buffer)(GL_ARRAY_BUFFER, vbo);

            let g = gl.is_gles;
            let prog_rect =
                Program::compile(&gl, &shaders::rect_vs(g), &shaders::rect_fs(g), &[(0, "a_pos"), (1, "a_uv")]);
            let prog_grad =
                Program::compile(&gl, &shaders::rect_vs(g), &shaders::grad_fs(g), &[(0, "a_pos"), (1, "a_uv")]);
            let prog_img =
                Program::compile(&gl, &shaders::image_vs(g), &shaders::image_fs(g), &[(0, "a_pos"), (1, "a_uviw")]);
            let prog_blur =
                Program::compile(&gl, &shaders::rect_vs(g), &shaders::blur_fs(g), &[(0, "a_pos"), (1, "a_uv")]);
            let prog_text =
                Program::compile(&gl, &shaders::rect_vs(g), &shaders::text_fs(g), &[(0, "a_pos"), (1, "a_uv")]);

            // Glyph atlas texture
            let mut atlas_tex = 0;
            (gl.gen_textures)(1, &mut atlas_tex);
            (gl.bind_texture)(GL_TEXTURE_2D, atlas_tex);
            (gl.tex_parameteri)(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            (gl.tex_parameteri)(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            (gl.tex_parameteri)(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            (gl.tex_parameteri)(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            (gl.pixel_storei)(GL_UNPACK_ALIGNMENT, 1);
            let fmt = if g { GL_ALPHA } else { GL_RED };
            (gl.tex_image_2d)(
                GL_TEXTURE_2D,
                0,
                fmt as GLint,
                ATLAS_SIZE as GLsizei,
                ATLAS_SIZE as GLsizei,
                0,
                fmt,
                GL_UNSIGNED_BYTE,
                core::ptr::null(),
            );

            // 1x1 surface placeholder texture used before progressive covers stream in
            let mut placeholder_tex = 0;
            (gl.gen_textures)(1, &mut placeholder_tex);
            (gl.bind_texture)(GL_TEXTURE_2D, placeholder_tex);
            (gl.tex_parameteri)(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            (gl.tex_parameteri)(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            (gl.tex_parameteri)(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            (gl.tex_parameteri)(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            (gl.pixel_storei)(GL_UNPACK_ALIGNMENT, 1);
            let placeholder_px: [u8; 4] = [0x1A, 0x1A, 0x1D, 0xFF];
            (gl.tex_image_2d)(
                GL_TEXTURE_2D,
                0,
                GL_RGBA as GLint,
                1,
                1,
                0,
                GL_RGBA,
                GL_UNSIGNED_BYTE,
                placeholder_px.as_ptr() as *const c_void,
            );

            // Ping-pong blur FBOs
            let mut blur_fbo = [0u32; 2];
            let mut blur_tex = [0u32; 2];
            (gl.gen_framebuffers)(2, blur_fbo.as_mut_ptr());
            (gl.gen_textures)(2, blur_tex.as_mut_ptr());
            for i in 0..2 {
                (gl.bind_texture)(GL_TEXTURE_2D, blur_tex[i]);
                (gl.tex_parameteri)(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                (gl.tex_parameteri)(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                (gl.tex_parameteri)(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                (gl.tex_parameteri)(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                (gl.tex_image_2d)(
                    GL_TEXTURE_2D,
                    0,
                    GL_RGBA as GLint,
                    BLUR_W,
                    BLUR_H,
                    0,
                    GL_RGBA,
                    GL_UNSIGNED_BYTE,
                    core::ptr::null(),
                );
                (gl.bind_framebuffer)(GL_FRAMEBUFFER, blur_fbo[i]);
                (gl.framebuffer_texture_2d)(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, blur_tex[i], 0);
            }
            (gl.bind_framebuffer)(GL_FRAMEBUFFER, 0);

            Self {
                gl,
                vao,
                vbo,
                prog_rect,
                prog_grad,
                prog_img,
                prog_blur,
                prog_text,
                atlas_tex,
                placeholder_tex,
                textures: Vec::new(),
                tex_sizes: Vec::new(),
                blur_fbo,
                blur_tex,
                last_blur_src: None,
                last_dpi: 0.0,
                atlas_full_upload: false,
            }
        }
    }

    unsafe fn delete_owned_textures(&mut self) {
        let to_delete: Vec<GLuint> =
            self.textures.iter().copied().filter(|&t| t != 0 && t != self.placeholder_tex).collect();
        if !to_delete.is_empty() {
            (self.gl.delete_textures)(to_delete.len() as GLsizei, to_delete.as_ptr());
        }
        self.textures.clear();
        self.tex_sizes.clear();
        self.last_blur_src = None;
    }

    unsafe fn create_rgba_texture_raw(&self, width: u32, height: u32, pixels: &[u8]) -> GLuint {
        let mut tex = 0;
        (self.gl.gen_textures)(1, &mut tex);
        (self.gl.bind_texture)(GL_TEXTURE_2D, tex);
        (self.gl.tex_parameteri)(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        (self.gl.tex_parameteri)(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        (self.gl.tex_parameteri)(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        (self.gl.tex_parameteri)(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        (self.gl.pixel_storei)(GL_UNPACK_ALIGNMENT, 1);
        (self.gl.tex_image_2d)(
            GL_TEXTURE_2D,
            0,
            GL_RGBA as GLint,
            width as GLsizei,
            height as GLsizei,
            0,
            GL_RGBA,
            GL_UNSIGNED_BYTE,
            pixels.as_ptr() as *const c_void,
        );
        if width >= 64 && height >= 64 {
            if let Some(gen_mip) = self.gl.generate_mipmap {
                while (self.gl.get_error)() != 0 {}
                gen_mip(GL_TEXTURE_2D);
                if (self.gl.get_error)() == 0 {
                    (self.gl.tex_parameteri)(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
                }
            }
        }
        tex
    }

    unsafe fn create_rgba_texture(&self, img: &RgbaImage) -> GLuint {
        self.create_rgba_texture_raw(img.width, img.height, &img.pixels)
    }

    pub fn texture_size(&self, slot: usize) -> Option<(u32, u32)> {
        let tex = *self.textures.get(slot)?;
        if tex == 0 || tex == self.placeholder_tex {
            return None;
        }
        self.tex_sizes.get(slot).copied()
    }

    pub fn clear_texture_slot(&mut self, slot: usize) {
        if slot >= self.textures.len() {
            return;
        }
        unsafe {
            let old = self.textures[slot];
            if old != 0 && old != self.placeholder_tex {
                (self.gl.delete_textures)(1, &old);
                if self.last_blur_src == Some(old) {
                    self.last_blur_src = None;
                }
            }
            self.textures[slot] = self.placeholder_tex;
            self.tex_sizes[slot] = (1, 1);
        }
    }

    /// Zero-copy upload of raw RGBA8 bytes into a texture slot (replaces any prior texture in that slot).
    pub fn upload_rgba_slot(&mut self, slot: usize, width: u32, height: u32, pixels: &[u8]) {
        let needed = (width as usize).saturating_mul(height as usize).saturating_mul(4);
        if width == 0 || height == 0 || pixels.len() < needed {
            return;
        }
        if slot >= self.textures.len() {
            self.textures.resize(slot + 1, self.placeholder_tex);
            self.tex_sizes.resize(slot + 1, (1, 1));
        }
        unsafe {
            let old = self.textures[slot];
            if old != 0 && old != self.placeholder_tex {
                (self.gl.delete_textures)(1, &old);
                if self.last_blur_src == Some(old) {
                    self.last_blur_src = None;
                }
            }
            let tex = self.create_rgba_texture_raw(width, height, &pixels[..needed]);
            self.textures[slot] = tex;
            self.tex_sizes[slot] = (width, height);
            if self.last_blur_src == Some(self.placeholder_tex) {
                self.last_blur_src = None;
            }
        }
    }

    /// Updates a dynamic RGBA8 texture slot in place via `glTexSubImage2D` when dimensions match
    /// (avoids per-frame allocation and mipmap generation for video / software fallback frames).
    pub fn update_rgba_slot(&mut self, slot: usize, width: u32, height: u32, pixels: &[u8]) {
        let needed = (width as usize).saturating_mul(height as usize).saturating_mul(4);
        if width == 0 || height == 0 || pixels.len() < needed {
            return;
        }
        if slot >= self.textures.len() {
            self.textures.resize(slot + 1, self.placeholder_tex);
            self.tex_sizes.resize(slot + 1, (1, 1));
        }
        unsafe {
            let cur = self.textures[slot];
            if cur != 0 && cur != self.placeholder_tex && self.tex_sizes[slot] == (width, height) {
                (self.gl.bind_texture)(GL_TEXTURE_2D, cur);
                (self.gl.pixel_storei)(GL_UNPACK_ALIGNMENT, 1);
                (self.gl.tex_sub_image_2d)(
                    GL_TEXTURE_2D,
                    0,
                    0,
                    0,
                    width as GLsizei,
                    height as GLsizei,
                    GL_RGBA,
                    GL_UNSIGNED_BYTE,
                    pixels.as_ptr() as *const c_void,
                );
                if self.last_blur_src == Some(cur) {
                    self.last_blur_src = None;
                }
                return;
            }
            if cur != 0 && cur != self.placeholder_tex {
                (self.gl.delete_textures)(1, &cur);
                if self.last_blur_src == Some(cur) {
                    self.last_blur_src = None;
                }
            }
            let mut tex = 0;
            (self.gl.gen_textures)(1, &mut tex);
            (self.gl.bind_texture)(GL_TEXTURE_2D, tex);
            (self.gl.tex_parameteri)(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            (self.gl.tex_parameteri)(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            (self.gl.tex_parameteri)(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            (self.gl.tex_parameteri)(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            (self.gl.pixel_storei)(GL_UNPACK_ALIGNMENT, 1);
            (self.gl.tex_image_2d)(
                GL_TEXTURE_2D,
                0,
                GL_RGBA as GLint,
                width as GLsizei,
                height as GLsizei,
                0,
                GL_RGBA,
                GL_UNSIGNED_BYTE,
                pixels.as_ptr() as *const c_void,
            );
            self.textures[slot] = tex;
            self.tex_sizes[slot] = (width, height);
        }
    }

    pub fn reset_textures(&mut self) {
        unsafe {
            self.delete_owned_textures();
        }
    }

    pub fn reserve_texture_slots(&mut self, count: usize) {
        unsafe {
            self.delete_owned_textures();
        }
        self.textures = vec![self.placeholder_tex; count];
        self.tex_sizes = vec![(1, 1); count];
    }

    pub fn upload_texture_slot(&mut self, slot: usize, img: &RgbaImage) {
        if slot >= self.textures.len() {
            self.textures.resize(slot + 1, self.placeholder_tex);
            self.tex_sizes.resize(slot + 1, (1, 1));
        }
        unsafe {
            let old = self.textures[slot];
            if old != 0 && old != self.placeholder_tex {
                (self.gl.delete_textures)(1, &old);
                if self.last_blur_src == Some(old) {
                    self.last_blur_src = None;
                }
            }
            let tex = self.create_rgba_texture(img);
            self.textures[slot] = tex;
            self.tex_sizes[slot] = (img.width, img.height);
            if self.last_blur_src == Some(self.placeholder_tex) {
                self.last_blur_src = None;
            }
        }
    }

    pub fn sync_textures(&mut self, images: &[RgbaImage]) -> Vec<TextureId> {
        if self.textures.len() == images.len() && self.textures.iter().all(|&t| t != 0 && t != self.placeholder_tex) {
            return (0..self.textures.len()).map(|i| TextureId(i as u32)).collect();
        }
        unsafe {
            self.delete_owned_textures();
            for img in images {
                let tex = self.create_rgba_texture(img);
                self.textures.push(tex);
                self.tex_sizes.push((img.width, img.height));
            }
        }
        (0..self.textures.len()).map(|i| TextureId(i as u32)).collect()
    }

    pub fn render(&mut self, dl: &DrawList, fonts: &mut FontAtlas, fb_width: i32, fb_height: i32, default_fbo: GLuint) {
        unsafe {
            let gl = self.gl;
            if let Some(bind_vao) = gl.bind_vertex_array {
                bind_vao(self.vao);
            }
            (gl.bind_buffer)(GL_ARRAY_BUFFER, self.vbo);
            (gl.bind_framebuffer)(GL_FRAMEBUFFER, default_fbo);
            (gl.viewport)(0, 0, fb_width, fb_height);
            (gl.disable)(GL_SCISSOR_TEST);
            (gl.enable)(GL_BLEND);
            (gl.blend_func)(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            (gl.clear_color)(0x0E as f32 / 255.0, 0x0E as f32 / 255.0, 0x0F as f32 / 255.0, 1.0);
            (gl.clear)(GL_COLOR_BUFFER_BIT);

            let vp = compute_viewport(fb_width, fb_height, dl.width, dl.height);
            let (dpi, aa) = compute_dpi_and_aa(vp.3, dl.height);
            if self.last_dpi > 0.0 && (dpi - self.last_dpi).abs() > 0.02 {
                fonts.clear();
                self.atlas_full_upload = true;
                self.last_blur_src = None;
            }
            self.last_dpi = dpi;
            (gl.viewport)(vp.0, vp.1, vp.2, vp.3);

            // Ensure glyphs are rasterized at native DPI before uploading atlas
            for cmd in &dl.cmds {
                if let DrawCmd::Text { text, size, tracking, weight, max_width, max_lines, .. } = cmd {
                    let lines = if *max_lines > 1 && *max_width > 1.0 {
                        fonts.layout_lines_at_dpi(text, *size, *tracking, *weight, *max_width, *max_lines, dpi)
                    } else if *max_width > 1.0
                        && fonts.measure_line_at_dpi(text, *size, *tracking, *weight, dpi) > *max_width
                    {
                        fonts.layout_lines_at_dpi(text, *size, *tracking, *weight, *max_width, 1, dpi)
                    } else {
                        vec![text.clone()]
                    };
                    let rsize = *size * dpi;
                    for line in &lines {
                        for ch in line.chars() {
                            fonts.glyph(ch, rsize, *weight);
                        }
                    }
                }
            }

            if fonts.dirty {
                let upload_h = if self.atlas_full_upload {
                    self.atlas_full_upload = false;
                    ATLAS_SIZE as GLsizei
                } else {
                    fonts.used_height().max(1) as GLsizei
                };
                (gl.bind_texture)(GL_TEXTURE_2D, self.atlas_tex);
                (gl.pixel_storei)(GL_UNPACK_ALIGNMENT, 1);
                let fmt = if gl.is_gles { GL_ALPHA } else { GL_RED };
                (gl.tex_sub_image_2d)(
                    GL_TEXTURE_2D,
                    0,
                    0,
                    0,
                    ATLAS_SIZE as GLsizei,
                    upload_h,
                    fmt,
                    GL_UNSIGNED_BYTE,
                    fonts.pixels.as_ptr() as *const c_void,
                );
                fonts.dirty = false;
            }

            let sx = vp.2 as f32 / dl.width.max(1.0);
            let sy = vp.3 as f32 / dl.height.max(1.0);
            let mut clip_stack: Vec<Rect> = Vec::new();

            for cmd in &dl.cmds {
                match cmd {
                    DrawCmd::PushClip(r) => {
                        clip_stack.push(*r);
                        (gl.enable)(GL_SCISSOR_TEST);
                        apply_scissor(&gl, *r, vp, dl.width, dl.height);
                    }
                    DrawCmd::PopClip => {
                        clip_stack.pop();
                        if let Some(r) = clip_stack.last() {
                            apply_scissor(&gl, *r, vp, dl.width, dl.height);
                        } else {
                            (gl.disable)(GL_SCISSOR_TEST);
                        }
                    }
                    DrawCmd::RoundedRect { rect, radius, fill, border_color, border_width } => {
                        self.draw_rounded_rect(dl, *rect, *radius, aa, *fill, *border_color, *border_width);
                    }
                    DrawCmd::LinearGradient { rect, radius, top, bottom, dir } => {
                        self.draw_gradient(dl, *rect, *radius, aa, *top, *bottom, *dir);
                    }
                    DrawCmd::ImageQuad {
                        texture,
                        corners,
                        inv_w,
                        size,
                        radius,
                        opacity,
                        saturation,
                        brightness,
                        ..
                    } => {
                        if let Some(&gl_tex) = self.textures.get(texture.0 as usize) {
                            let tex_size = self.tex_sizes.get(texture.0 as usize).copied().unwrap_or((1920, 1080));
                            self.draw_image_quad(
                                dl,
                                gl_tex,
                                tex_size,
                                (sx, sy),
                                *corners,
                                *inv_w,
                                *size,
                                *radius,
                                aa,
                                *opacity,
                                *saturation,
                                *brightness,
                            );
                        }
                    }
                    DrawCmd::BlurredBackdrop { texture, rect, darken, opacity, .. } => {
                        if let Some(&gl_tex) = self.textures.get(texture.0 as usize) {
                            self.draw_blurred_backdrop(
                                gl_tex,
                                dl,
                                *rect,
                                *darken,
                                *opacity,
                                vp,
                                default_fbo,
                                !clip_stack.is_empty(),
                            );
                        }
                    }
                    DrawCmd::Text { text, x, y, size, tracking, weight, color, max_width, max_lines, align } => {
                        self.draw_text(
                            dl, fonts, dpi, text, *x, *y, *size, *tracking, *weight, *color, *max_width, *max_lines,
                            *align,
                        );
                    }
                }
            }
            (gl.disable)(GL_SCISSOR_TEST);
        }
    }

    #[allow(clippy::too_many_arguments)]
    unsafe fn draw_rounded_rect(
        &self,
        dl: &DrawList,
        r: Rect,
        radius: f32,
        aa: f32,
        fill: Color,
        stroke: Color,
        border_w: f32,
    ) {
        let gl = &self.gl;
        (gl.use_program)(self.prog_rect.id);
        let u_screen = self.prog_rect.uniform(gl, "u_screen");
        let u_size = self.prog_rect.uniform(gl, "u_size");
        let u_radius = self.prog_rect.uniform(gl, "u_radius");
        let u_border = self.prog_rect.uniform(gl, "u_border");
        let u_aa = self.prog_rect.uniform(gl, "u_aa");
        let u_fill = self.prog_rect.uniform(gl, "u_fill");
        let u_stroke = self.prog_rect.uniform(gl, "u_stroke");

        (gl.uniform2f)(u_screen, dl.width, dl.height);
        (gl.uniform2f)(u_size, r.w, r.h);
        (gl.uniform1f)(u_radius, radius);
        (gl.uniform1f)(u_border, border_w);
        (gl.uniform1f)(u_aa, aa);
        (gl.uniform4f)(u_fill, fill.r, fill.g, fill.b, fill.a);
        (gl.uniform4f)(u_stroke, stroke.r, stroke.g, stroke.b, stroke.a);

        let verts: [f32; 16] =
            [r.x, r.y, 0.0, 0.0, r.x + r.w, r.y, 1.0, 0.0, r.x, r.y + r.h, 0.0, 1.0, r.x + r.w, r.y + r.h, 1.0, 1.0];
        (gl.buffer_data)(
            GL_ARRAY_BUFFER,
            core::mem::size_of_val(&verts) as GLsizeiptr,
            verts.as_ptr() as *const c_void,
            GL_DYNAMIC_DRAW,
        );
        (gl.enable_vertex_attrib_array)(0);
        (gl.enable_vertex_attrib_array)(1);
        (gl.vertex_attrib_pointer)(0, 2, GL_FLOAT, 0, 16, core::ptr::null());
        (gl.vertex_attrib_pointer)(1, 2, GL_FLOAT, 0, 16, 8 as *const c_void);
        (gl.draw_arrays)(GL_TRIANGLE_STRIP, 0, 4);
    }

    #[allow(clippy::too_many_arguments)]
    unsafe fn draw_gradient(
        &self,
        dl: &DrawList,
        r: Rect,
        radius: f32,
        aa: f32,
        top: Color,
        bot: Color,
        dir: GradientDir,
    ) {
        let gl = &self.gl;
        (gl.use_program)(self.prog_grad.id);
        (gl.uniform2f)(self.prog_grad.uniform(gl, "u_screen"), dl.width, dl.height);
        (gl.uniform2f)(self.prog_grad.uniform(gl, "u_size"), r.w, r.h);
        (gl.uniform1f)(self.prog_grad.uniform(gl, "u_radius"), radius);
        (gl.uniform1f)(self.prog_grad.uniform(gl, "u_aa"), aa);
        (gl.uniform1f)(
            self.prog_grad.uniform(gl, "u_diag"),
            match dir {
                GradientDir::Vertical => 0.0,
                GradientDir::DiagonalTopLeftToBottomRight => 1.0,
            },
        );
        (gl.uniform4f)(self.prog_grad.uniform(gl, "u_top"), top.r, top.g, top.b, top.a);
        (gl.uniform4f)(self.prog_grad.uniform(gl, "u_bot"), bot.r, bot.g, bot.b, bot.a);

        let verts: [f32; 16] =
            [r.x, r.y, 0.0, 0.0, r.x + r.w, r.y, 1.0, 0.0, r.x, r.y + r.h, 0.0, 1.0, r.x + r.w, r.y + r.h, 1.0, 1.0];
        (gl.buffer_data)(
            GL_ARRAY_BUFFER,
            core::mem::size_of_val(&verts) as GLsizeiptr,
            verts.as_ptr() as *const c_void,
            GL_DYNAMIC_DRAW,
        );
        (gl.enable_vertex_attrib_array)(0);
        (gl.enable_vertex_attrib_array)(1);
        (gl.vertex_attrib_pointer)(0, 2, GL_FLOAT, 0, 16, core::ptr::null());
        (gl.vertex_attrib_pointer)(1, 2, GL_FLOAT, 0, 16, 8 as *const c_void);
        (gl.draw_arrays)(GL_TRIANGLE_STRIP, 0, 4);
    }

    #[allow(clippy::too_many_arguments)]
    unsafe fn draw_image_quad(
        &self,
        dl: &DrawList,
        gl_tex: GLuint,
        tex_size: (u32, u32),
        fb_scale: (f32, f32),
        corners: [(f32, f32); 4],
        inv_w: [f32; 4],
        size: (f32, f32),
        radius: f32,
        aa: f32,
        opacity: f32,
        saturation: f32,
        brightness: f32,
    ) {
        let gl = &self.gl;
        (gl.use_program)(self.prog_img.id);
        (gl.bind_texture)(GL_TEXTURE_2D, gl_tex);
        (gl.uniform1i)(self.prog_img.uniform(gl, "u_tex"), 0);
        (gl.uniform2f)(self.prog_img.uniform(gl, "u_screen"), dl.width, dl.height);
        (gl.uniform2f)(self.prog_img.uniform(gl, "u_size"), size.0, size.1);
        (gl.uniform2f)(
            self.prog_img.uniform(gl, "u_texel"),
            1.0 / tex_size.0.max(1) as f32,
            1.0 / tex_size.1.max(1) as f32,
        );
        (gl.uniform1f)(self.prog_img.uniform(gl, "u_radius"), radius);
        (gl.uniform1f)(self.prog_img.uniform(gl, "u_aa"), aa);

        let scale_x = (size.0 * fb_scale.0) / tex_size.0.max(1) as f32;
        let scale_y = (size.1 * fb_scale.1) / tex_size.1.max(1) as f32;
        let upscale = ((scale_x.max(scale_y) - 1.02) / 0.35).clamp(0.0, 1.0);
        let sharpen = if fb_scale.0 > 0.0 && size.0 >= 140.0 { 0.22 + 0.28 * upscale } else { 0.0 };
        (gl.uniform1f)(self.prog_img.uniform(gl, "u_upscale"), upscale);
        (gl.uniform4f)(self.prog_img.uniform(gl, "u_params"), opacity, saturation, brightness, sharpen);

        // Strip order: TL (0), TR (1), BL (3), BR (2)
        let verts: [f32; 20] = [
            corners[0].0,
            corners[0].1,
            0.0,
            0.0,
            inv_w[0],
            corners[1].0,
            corners[1].1,
            1.0,
            0.0,
            inv_w[1],
            corners[3].0,
            corners[3].1,
            0.0,
            1.0,
            inv_w[3],
            corners[2].0,
            corners[2].1,
            1.0,
            1.0,
            inv_w[2],
        ];
        (gl.buffer_data)(
            GL_ARRAY_BUFFER,
            core::mem::size_of_val(&verts) as GLsizeiptr,
            verts.as_ptr() as *const c_void,
            GL_DYNAMIC_DRAW,
        );
        (gl.enable_vertex_attrib_array)(0);
        (gl.enable_vertex_attrib_array)(1);
        (gl.vertex_attrib_pointer)(0, 2, GL_FLOAT, 0, 20, core::ptr::null());
        (gl.vertex_attrib_pointer)(1, 3, GL_FLOAT, 0, 20, 8 as *const c_void);
        (gl.draw_arrays)(GL_TRIANGLE_STRIP, 0, 4);
    }

    #[allow(clippy::too_many_arguments)]
    unsafe fn draw_blurred_backdrop(
        &mut self,
        src_tex: GLuint,
        dl: &DrawList,
        rect: Rect,
        darken: f32,
        opacity: f32,
        vp: (i32, i32, i32, i32),
        default_fbo: GLuint,
        restore_scissor: bool,
    ) {
        let gl = &self.gl;
        if self.last_blur_src != Some(src_tex) {
            if restore_scissor {
                (gl.disable)(GL_SCISSOR_TEST);
            }
            (gl.disable)(GL_BLEND);
            (gl.viewport)(0, 0, BLUR_W, BLUR_H);
            (gl.use_program)(self.prog_blur.id);
            (gl.uniform1i)(self.prog_blur.uniform(gl, "u_tex"), 0);
            (gl.uniform2f)(self.prog_blur.uniform(gl, "u_screen"), BLUR_W as f32, BLUR_H as f32);

            let verts: [f32; 16] = [
                0.0,
                0.0,
                0.0,
                0.0,
                BLUR_W as f32,
                0.0,
                1.0,
                0.0,
                0.0,
                BLUR_H as f32,
                0.0,
                1.0,
                BLUR_W as f32,
                BLUR_H as f32,
                1.0,
                1.0,
            ];
            (gl.buffer_data)(
                GL_ARRAY_BUFFER,
                core::mem::size_of_val(&verts) as GLsizeiptr,
                verts.as_ptr() as *const c_void,
                GL_DYNAMIC_DRAW,
            );
            (gl.enable_vertex_attrib_array)(0);
            (gl.enable_vertex_attrib_array)(1);
            (gl.vertex_attrib_pointer)(0, 2, GL_FLOAT, 0, 16, core::ptr::null());
            (gl.vertex_attrib_pointer)(1, 2, GL_FLOAT, 0, 16, 8 as *const c_void);

            let u_dir = self.prog_blur.uniform(gl, "u_dir");
            // 2 horizontal + 2 vertical separable passes for creamy iOS backdrop blur
            let mut input_tex = src_tex;
            for pass in 0..4 {
                let target_idx = pass % 2;
                (gl.bind_framebuffer)(GL_FRAMEBUFFER, self.blur_fbo[target_idx]);
                (gl.bind_texture)(GL_TEXTURE_2D, input_tex);
                if pass % 2 == 0 {
                    (gl.uniform2f)(u_dir, 2.2 / BLUR_W as f32, 0.0);
                } else {
                    (gl.uniform2f)(u_dir, 0.0, 2.2 / BLUR_H as f32);
                }
                (gl.draw_arrays)(GL_TRIANGLE_STRIP, 0, 4);
                input_tex = self.blur_tex[target_idx];
            }

            (gl.bind_framebuffer)(GL_FRAMEBUFFER, default_fbo);
            (gl.viewport)(vp.0, vp.1, vp.2, vp.3);
            (gl.enable)(GL_BLEND);
            if restore_scissor {
                (gl.enable)(GL_SCISSOR_TEST);
            }
            self.last_blur_src = Some(src_tex);
        }

        // Draw blurred FBO texture onto target rect
        let blurred_tex = self.blur_tex[1];
        self.draw_image_quad(
            dl,
            blurred_tex,
            (BLUR_W as u32, BLUR_H as u32),
            (0.0, 0.0),
            [
                (rect.x, rect.y),
                (rect.x + rect.w, rect.y),
                (rect.x + rect.w, rect.y + rect.h),
                (rect.x, rect.y + rect.h),
            ],
            [1.0; 4],
            (rect.w, rect.h),
            0.0,
            0.55,
            opacity,
            1.15,
            -darken,
        );
    }

    #[allow(clippy::too_many_arguments)]
    unsafe fn draw_text(
        &self,
        dl: &DrawList,
        fonts: &mut FontAtlas,
        dpi: f32,
        text: &str,
        x: f32,
        y: f32,
        size: f32,
        tracking: f32,
        weight: FontWeight,
        color: Color,
        max_width: f32,
        max_lines: u16,
        align: TextAlign,
    ) {
        if text.is_empty() {
            return;
        }
        let lines = if max_lines > 1 && max_width > 1.0 {
            fonts.layout_lines_at_dpi(text, size, tracking, weight, max_width, max_lines, dpi)
        } else if max_width > 1.0 && fonts.measure_line_at_dpi(text, size, tracking, weight, dpi) > max_width {
            fonts.layout_lines_at_dpi(text, size, tracking, weight, max_width, 1, dpi)
        } else {
            vec![alloc::string::String::from(text)]
        };

        let (ascent, _descent, line_gap) = fonts.line_metrics(size, weight);
        let mut verts: Vec<f32> = Vec::with_capacity(text.len() * 24);
        let mut cur_y = y + ascent;
        let rsize = size * dpi;

        for line in &lines {
            let line_w = fonts.measure_line_at_dpi(line, size, tracking, weight, dpi);
            let mut cur_x = match align {
                TextAlign::Left => x,
                TextAlign::Center => {
                    if max_width > 0.0 {
                        x + (max_width - line_w) * 0.5
                    } else {
                        x - line_w * 0.5
                    }
                }
                TextAlign::Right => {
                    if max_width > 0.0 {
                        x + max_width - line_w
                    } else {
                        x - line_w
                    }
                }
            };

            for ch in line.chars() {
                let g = fonts.glyph(ch, rsize, weight);
                if g.width > 0.0 && g.height > 0.0 {
                    let gx = cur_x + g.xmin / dpi;
                    let gy = cur_y - (g.ymin + g.height) / dpi;
                    let x0 = snap_px(gx, dpi);
                    let y0 = snap_px(gy, dpi);
                    let x1 = x0 + g.width / dpi;
                    let y1 = y0 + g.height / dpi;
                    verts.extend_from_slice(&[
                        x0, y0, g.u0, g.v0, x1, y0, g.u1, g.v0, x1, y1, g.u1, g.v1, x0, y0, g.u0, g.v0, x1, y1, g.u1,
                        g.v1, x0, y1, g.u0, g.v1,
                    ]);
                }
                cur_x += g.advance / dpi + tracking;
            }
            cur_y += line_gap;
        }

        if verts.is_empty() {
            return;
        }

        let gl = &self.gl;
        (gl.use_program)(self.prog_text.id);
        (gl.bind_texture)(GL_TEXTURE_2D, self.atlas_tex);
        (gl.uniform1i)(self.prog_text.uniform(gl, "u_tex"), 0);
        (gl.uniform2f)(self.prog_text.uniform(gl, "u_screen"), dl.width, dl.height);
        (gl.uniform4f)(self.prog_text.uniform(gl, "u_color"), color.r, color.g, color.b, color.a);

        (gl.buffer_data)(
            GL_ARRAY_BUFFER,
            (verts.len() * 4) as GLsizeiptr,
            verts.as_ptr() as *const c_void,
            GL_DYNAMIC_DRAW,
        );
        (gl.enable_vertex_attrib_array)(0);
        (gl.enable_vertex_attrib_array)(1);
        (gl.vertex_attrib_pointer)(0, 2, GL_FLOAT, 0, 16, core::ptr::null());
        (gl.vertex_attrib_pointer)(1, 2, GL_FLOAT, 0, 16, 8 as *const c_void);
        (gl.draw_arrays)(GL_TRIANGLES, 0, (verts.len() / 4) as GLsizei);
    }
}

fn snap_px(v: f32, dpi: f32) -> f32 {
    let p = v * dpi;
    let r = if p >= 0.0 { (p + 0.5) as i32 as f32 } else { (p - 0.5) as i32 as f32 };
    r / dpi
}

/// Computes a centered aspect-preserving viewport `(vp_x, vp_y, vp_w, vp_h)` in GL bottom-left coords.
/// Standard 16:9 modes (720p/1080p/1440p/2160p) fill the entire framebuffer with zero letterboxing.
pub fn compute_viewport(fb_width: i32, fb_height: i32, dl_width: f32, dl_height: f32) -> (i32, i32, i32, i32) {
    let fw = fb_width.max(1);
    let fh = fb_height.max(1);
    let target_aspect = dl_width.max(1.0) / dl_height.max(1.0);
    let fb_aspect = fw as f32 / fh as f32;
    if ((fb_aspect - target_aspect).abs() / target_aspect) <= 0.005 {
        return (0, 0, fw, fh);
    }
    if fb_aspect > target_aspect {
        // Wider than 16:9 (e.g. 21:9): pillarbox
        let vp_w = ((fh as f32 * target_aspect) + 0.5) as i32;
        let vp_w = vp_w.clamp(1, fw);
        let vp_x = (fw - vp_w) / 2;
        (vp_x, 0, vp_w, fh)
    } else {
        // Taller than 16:9 (e.g. 16:10): letterbox
        let vp_h = ((fw as f32 / target_aspect) + 0.5) as i32;
        let vp_h = vp_h.clamp(1, fh);
        let vp_y = (fh - vp_h) / 2;
        (0, vp_y, fw, vp_h)
    }
}

/// Computes glyph oversampling DPI and SDF anti-aliasing width for the active viewport height.
pub fn compute_dpi_and_aa(vp_height: i32, dl_height: f32) -> (f32, f32) {
    let dpi = (vp_height.max(1) as f32 / dl_height.max(1.0)).clamp(0.75, 2.5);
    let aa = (0.55 / dpi).clamp(0.18, 0.90);
    (dpi, aa)
}

/// Maps a logical clip `Rect` into GL bottom-left scissor coordinates inside `vp = (vp_x, vp_y, vp_w, vp_h)`.
pub fn compute_scissor_rect(r: Rect, vp: (i32, i32, i32, i32), dl_w: f32, dl_h: f32) -> (i32, i32, i32, i32) {
    let (vp_x, vp_y, vp_w, vp_h) = vp;
    let sx = vp_w as f32 / dl_w.max(1.0);
    let sy = vp_h as f32 / dl_h.max(1.0);
    let sc_x = vp_x + (r.x * sx + 0.5) as i32;
    let sc_w = (r.w * sx + 0.5) as i32;
    let sc_h = (r.h * sy + 0.5) as i32;
    let sc_y = vp_y + vp_h - ((r.y + r.h) * sy + 0.5) as i32;
    (sc_x.max(0), sc_y.max(0), sc_w.max(0), sc_h.max(0))
}

unsafe fn apply_scissor(gl: &GlApi, r: Rect, vp: (i32, i32, i32, i32), dl_w: f32, dl_h: f32) {
    let (sc_x, sc_y, sc_w, sc_h) = compute_scissor_rect(r, vp, dl_w, dl_h);
    (gl.scissor)(sc_x, sc_y, sc_w, sc_h);
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn viewport_fills_standard_16_by_9_modes() {
        for (w, h) in [(1280, 720), (1920, 1080), (2560, 1440), (3840, 2160)] {
            assert_eq!(compute_viewport(w, h, 1600.0, 900.0), (0, 0, w, h));
        }
    }

    #[test]
    fn viewport_preserves_aspect_on_16_10_and_21_9() {
        // 16:10 (1920x1200) -> centered 1920x1080 letterbox
        let vp_1610 = compute_viewport(1920, 1200, 1600.0, 900.0);
        assert_eq!(vp_1610, (0, 60, 1920, 1080));

        // 21:9 (3440x1440) -> centered 2560x1440 pillarbox
        let vp_219 = compute_viewport(3440, 1440, 1600.0, 900.0);
        assert_eq!(vp_219, (440, 0, 2560, 1440));
    }

    #[test]
    fn dpi_and_aa_scale_from_720p_to_4k() {
        let (d720, a720) = compute_dpi_and_aa(720, 900.0);
        let (d1080, a1080) = compute_dpi_and_aa(1080, 900.0);
        let (d1440, a1440) = compute_dpi_and_aa(1440, 900.0);
        let (d2160, a2160) = compute_dpi_and_aa(2160, 900.0);

        assert!((d720 - 0.8).abs() < 0.001);
        assert!((d1080 - 1.2).abs() < 0.001);
        assert!((d1440 - 1.6).abs() < 0.001);
        assert!((d2160 - 2.4).abs() < 0.001);
        assert!(a720 > a1080 && a1080 > a1440 && a1440 > a2160);
        assert!(a2160 >= 0.18 && a2160 < 0.25);
    }

    #[test]
    fn scissor_rect_maps_correctly_with_and_without_offsets() {
        // Full 4K (3840x2160)
        let r = Rect::new(0.0, 0.0, 1600.0, 900.0);
        assert_eq!(compute_scissor_rect(r, (0, 0, 3840, 2160), 1600.0, 900.0), (0, 0, 3840, 2160));

        // 16:10 letterbox (0, 60, 1920, 1080)
        assert_eq!(compute_scissor_rect(r, (0, 60, 1920, 1080), 1600.0, 900.0), (0, 60, 1920, 1080));
        let top_band = Rect::new(100.0, 0.0, 400.0, 200.0);
        assert_eq!(
            compute_scissor_rect(top_band, (0, 60, 1920, 1080), 1600.0, 900.0),
            (120, 60 + 1080 - 240, 480, 240)
        );

        // 21:9 pillarbox (440, 0, 2560, 1440)
        assert_eq!(compute_scissor_rect(r, (440, 0, 2560, 1440), 1600.0, 900.0), (440, 0, 2560, 1440));
    }
}
