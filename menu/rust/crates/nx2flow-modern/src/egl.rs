//! Switch 2 EGL/GLES2 surface lifecycle, [`GlApi`] dispatch table, and lightweight
//! battery/clock status reader (ported from `kanso-switch/src/gl.rs`).

#[cfg(target_os = "none")]
mod imp {
    use core::ffi::{c_char, c_void};
    use core::ptr::{null, null_mut};

    use nx2flow_gl::gl_api::{
        GLbitfield, GLboolean, GLenum, GLfloat, GLint, GLsizei, GLsizeiptr, GLuint, GlApi,
    };

    type ResultCode = u32;
    type PsmChargerType = u32;
    type AppletOperationMode = u32;
    type EGLDisplay = *mut c_void;
    type EGLConfig = *mut c_void;
    type EGLSurface = *mut c_void;
    type EGLContext = *mut c_void;
    type EGLNativeWindowType = *mut c_void;
    type EGLint = i32;
    type EGLBoolean = u32;
    type NWindow = c_void;

    const PSM_CHARGER_TYPE_UNCONNECTED: PsmChargerType = 0;

    const EGL_FALSE: EGLBoolean = 0;
    const EGL_NO_DISPLAY: EGLDisplay = null_mut();
    const EGL_DEFAULT_DISPLAY: EGLDisplay = null_mut();
    const EGL_NO_SURFACE: EGLSurface = null_mut();
    const EGL_NO_CONTEXT: EGLContext = null_mut();
    const EGL_OPENGL_ES_API: u32 = 0x30A0;
    const EGL_RENDERABLE_TYPE: EGLint = 0x3040;
    const EGL_OPENGL_ES2_BIT: EGLint = 4;
    const EGL_SURFACE_TYPE: EGLint = 0x3033;
    const EGL_WINDOW_BIT: EGLint = 4;
    const EGL_RED_SIZE: EGLint = 0x3024;
    const EGL_GREEN_SIZE: EGLint = 0x3023;
    const EGL_BLUE_SIZE: EGLint = 0x3022;
    const EGL_ALPHA_SIZE: EGLint = 0x3021;
    const EGL_NONE: EGLint = 0x3038;
    const EGL_WIDTH: EGLint = 0x3057;
    const EGL_HEIGHT: EGLint = 0x3056;
    const EGL_CONTEXT_CLIENT_VERSION: EGLint = 0x3098;

    #[repr(C)]
    #[derive(Copy, Clone, Default)]
    struct CTm {
        tm_sec: i32,
        tm_min: i32,
        tm_hour: i32,
        tm_mday: i32,
        tm_mon: i32,
        tm_year: i32,
        tm_wday: i32,
        tm_yday: i32,
        tm_isdst: i32,
    }

    extern "C" {
        fn nwindowGetDefault() -> *mut NWindow;
        fn nwindowSetModeDimensions(
            nw: *mut NWindow,
            handheld_width: u32,
            handheld_height: u32,
            docked_width: u32,
            docked_height: u32,
        ) -> ResultCode;
        fn nwindowGetDimensions(nw: *mut NWindow, out_w: *mut u32, out_h: *mut u32) -> ResultCode;
        fn nwindowSetCrop(
            nw: *mut NWindow,
            left: i32,
            top: i32,
            right: i32,
            bottom: i32,
        ) -> ResultCode;
        fn appletGetOperationMode() -> AppletOperationMode;
        fn psmInitialize() -> ResultCode;
        fn psmExit();
        fn psmGetBatteryChargePercentage(out: *mut u32) -> ResultCode;
        fn psmGetChargerType(out: *mut PsmChargerType) -> ResultCode;
        fn time(tloc: *mut i64) -> i64;
        fn localtime(timep: *const i64) -> *mut CTm;

        // EGL
        fn eglGetDisplay(display_id: EGLDisplay) -> EGLDisplay;
        fn eglInitialize(dpy: EGLDisplay, major: *mut EGLint, minor: *mut EGLint) -> EGLBoolean;
        fn eglBindAPI(api: u32) -> EGLBoolean;
        fn eglChooseConfig(
            dpy: EGLDisplay,
            attrib_list: *const EGLint,
            configs: *mut EGLConfig,
            config_size: EGLint,
            num_config: *mut EGLint,
        ) -> EGLBoolean;
        fn eglCreateWindowSurface(
            dpy: EGLDisplay,
            config: EGLConfig,
            win: EGLNativeWindowType,
            attrib_list: *const EGLint,
        ) -> EGLSurface;
        fn eglQuerySurface(
            dpy: EGLDisplay,
            surface: EGLSurface,
            attribute: EGLint,
            value: *mut EGLint,
        ) -> EGLBoolean;
        fn eglCreateContext(
            dpy: EGLDisplay,
            config: EGLConfig,
            share_context: EGLContext,
            attrib_list: *const EGLint,
        ) -> EGLContext;
        fn eglMakeCurrent(
            dpy: EGLDisplay,
            draw: EGLSurface,
            read: EGLSurface,
            ctx: EGLContext,
        ) -> EGLBoolean;
        fn eglSwapInterval(dpy: EGLDisplay, interval: EGLint) -> EGLBoolean;
        fn eglSwapBuffers(dpy: EGLDisplay, surface: EGLSurface) -> EGLBoolean;
        fn eglDestroyContext(dpy: EGLDisplay, ctx: EGLContext) -> EGLBoolean;
        fn eglDestroySurface(dpy: EGLDisplay, surface: EGLSurface) -> EGLBoolean;
        fn eglTerminate(dpy: EGLDisplay) -> EGLBoolean;

        // GLESv2
        fn glFinish();
        fn glViewport(x: GLint, y: GLint, width: GLsizei, height: GLsizei);
        fn glScissor(x: GLint, y: GLint, width: GLsizei, height: GLsizei);
        fn glEnable(cap: GLenum);
        fn glDisable(cap: GLenum);
        fn glBlendFunc(sfactor: GLenum, dfactor: GLenum);
        fn glClearColor(red: GLfloat, green: GLfloat, blue: GLfloat, alpha: GLfloat);
        fn glClear(mask: GLbitfield);
        fn glPixelStorei(pname: GLenum, param: GLint);
        fn glCreateShader(shader_type: GLenum) -> GLuint;
        fn glShaderSource(
            shader: GLuint,
            count: GLsizei,
            string: *const *const c_char,
            length: *const GLint,
        );
        fn glCompileShader(shader: GLuint);
        fn glGetShaderiv(shader: GLuint, pname: GLenum, params: *mut GLint);
        fn glDeleteShader(shader: GLuint);
        fn glCreateProgram() -> GLuint;
        fn glAttachShader(program: GLuint, shader: GLuint);
        fn glBindAttribLocation(program: GLuint, index: GLuint, name: *const c_char);
        fn glLinkProgram(program: GLuint);
        fn glGetProgramiv(program: GLuint, pname: GLenum, params: *mut GLint);
        fn glUseProgram(program: GLuint);
        fn glDeleteProgram(program: GLuint);
        fn glGetUniformLocation(program: GLuint, name: *const c_char) -> GLint;
        fn glUniform1i(location: GLint, v0: GLint);
        fn glUniform1f(location: GLint, v0: GLfloat);
        fn glUniform2f(location: GLint, v0: GLfloat, v1: GLfloat);
        fn glUniform4f(location: GLint, v0: GLfloat, v1: GLfloat, v2: GLfloat, v3: GLfloat);
        fn glGenBuffers(n: GLsizei, buffers: *mut GLuint);
        fn glBindBuffer(target: GLenum, buffer: GLuint);
        fn glBufferData(target: GLenum, size: GLsizeiptr, data: *const c_void, usage: GLenum);
        fn glDeleteBuffers(n: GLsizei, buffers: *const GLuint);
        fn glEnableVertexAttribArray(index: GLuint);
        fn glVertexAttribPointer(
            index: GLuint,
            size: GLint,
            type_: GLenum,
            normalized: GLboolean,
            stride: GLsizei,
            pointer: *const c_void,
        );
        fn glDrawArrays(mode: GLenum, first: GLint, count: GLsizei);
        fn glGenTextures(n: GLsizei, textures: *mut GLuint);
        fn glBindTexture(target: GLenum, texture: GLuint);
        fn glTexParameteri(target: GLenum, pname: GLenum, param: GLint);
        fn glTexImage2D(
            target: GLenum,
            level: GLint,
            internalformat: GLint,
            width: GLsizei,
            height: GLsizei,
            border: GLint,
            format: GLenum,
            type_: GLenum,
            pixels: *const c_void,
        );
        fn glTexSubImage2D(
            target: GLenum,
            level: GLint,
            xoffset: GLint,
            yoffset: GLint,
            width: GLsizei,
            height: GLsizei,
            format: GLenum,
            type_: GLenum,
            pixels: *const c_void,
        );
        fn glDeleteTextures(n: GLsizei, textures: *const GLuint);
        fn glGenFramebuffers(n: GLsizei, framebuffers: *mut GLuint);
        fn glBindFramebuffer(target: GLenum, framebuffer: GLuint);
        fn glFramebufferTexture2D(
            target: GLenum,
            attachment: GLenum,
            textarget: GLenum,
            texture: GLuint,
            level: GLint,
        );
        fn glDeleteFramebuffers(n: GLsizei, framebuffers: *const GLuint);
        fn glGetError() -> GLenum;
        fn glGenerateMipmap(target: GLenum);
    }

    #[inline]
    fn r_succeeded(rc: ResultCode) -> bool {
        rc == 0
    }

    pub struct EglState {
        display: EGLDisplay,
        cfg: EGLConfig,
        win: *mut NWindow,
        surface: EGLSurface,
        ctx: EGLContext,
        win_w: u32,
        win_h: u32,
        op_mode: AppletOperationMode,
        pub cur_w: u32,
        pub cur_h: u32,
        psm_ready: bool,
    }

    impl EglState {
        pub fn init() -> Option<Self> {
            unsafe {
                let display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
                if display == EGL_NO_DISPLAY {
                    return None;
                }
                if eglInitialize(display, null_mut(), null_mut()) == EGL_FALSE {
                    return None;
                }
                let _ = eglBindAPI(EGL_OPENGL_ES_API);

                let cfg_attrs = [
                    EGL_RENDERABLE_TYPE,
                    EGL_OPENGL_ES2_BIT,
                    EGL_SURFACE_TYPE,
                    EGL_WINDOW_BIT,
                    EGL_RED_SIZE,
                    8,
                    EGL_GREEN_SIZE,
                    8,
                    EGL_BLUE_SIZE,
                    8,
                    EGL_ALPHA_SIZE,
                    8,
                    EGL_NONE,
                ];
                let mut cfg: EGLConfig = null_mut();
                let mut ncfg: EGLint = 0;
                if eglChooseConfig(display, cfg_attrs.as_ptr(), &mut cfg, 1, &mut ncfg) == EGL_FALSE
                    || ncfg < 1
                {
                    let _ = eglTerminate(display);
                    return None;
                }

                let win = nwindowGetDefault();
                if win.is_null() {
                    let _ = eglTerminate(display);
                    return None;
                }
                let op_mode = appletGetOperationMode();
                // 0x0 docked asks libounce for the TV output setting (720p/1080p/1440p/2160p)
                // and updates automatically on hot-dock/undock and TV resolution changes.
                let _ = nwindowSetModeDimensions(win, 1920, 1080, 0, 0);
                let _ = nwindowSetCrop(win, 0, 0, 0, 0);
                let mut win_w = 1920u32;
                let mut win_h = 1080u32;
                let _ = nwindowGetDimensions(win, &mut win_w, &mut win_h);
                if win_w < 640 || win_h < 360 {
                    let _ = nwindowSetModeDimensions(win, 1920, 1080, 1920, 1080);
                    let _ = nwindowGetDimensions(win, &mut win_w, &mut win_h);
                }

                let surface = eglCreateWindowSurface(display, cfg, win, null());
                if surface == EGL_NO_SURFACE {
                    let _ = eglTerminate(display);
                    return None;
                }

                let mut cur_w = win_w.max(1);
                let mut cur_h = win_h.max(1);
                let mut sw: EGLint = 0;
                let mut sh: EGLint = 0;
                if eglQuerySurface(display, surface, EGL_WIDTH, &mut sw) != EGL_FALSE
                    && eglQuerySurface(display, surface, EGL_HEIGHT, &mut sh) != EGL_FALSE
                    && sw > 0
                    && sh > 0
                {
                    cur_w = sw as u32;
                    cur_h = sh as u32;
                }

                let ctx_attrs = [EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE];
                let ctx = eglCreateContext(display, cfg, EGL_NO_CONTEXT, ctx_attrs.as_ptr());
                if ctx == EGL_NO_CONTEXT {
                    let _ = eglDestroySurface(display, surface);
                    let _ = eglTerminate(display);
                    return None;
                }
                if eglMakeCurrent(display, surface, surface, ctx) == EGL_FALSE {
                    let _ = eglDestroyContext(display, ctx);
                    let _ = eglDestroySurface(display, surface);
                    let _ = eglTerminate(display);
                    return None;
                }
                let _ = eglSwapInterval(display, 1);

                let psm_ready = r_succeeded(psmInitialize());

                Some(Self {
                    display,
                    cfg,
                    win,
                    surface,
                    ctx,
                    win_w,
                    win_h,
                    op_mode,
                    cur_w,
                    cur_h,
                    psm_ready,
                })
            }
        }

        pub fn maybe_resize(&mut self) -> bool {
            unsafe {
                let mut nw_w = self.win_w;
                let mut nw_h = self.win_h;
                let _ = nwindowGetDimensions(self.win, &mut nw_w, &mut nw_h);
                let op_mode = appletGetOperationMode();
                let mut sw: EGLint = self.cur_w as EGLint;
                let mut sh: EGLint = self.cur_h as EGLint;
                let _ = eglQuerySurface(self.display, self.surface, EGL_WIDTH, &mut sw);
                let _ = eglQuerySurface(self.display, self.surface, EGL_HEIGHT, &mut sh);

                let win_changed = nw_w > 0 && nw_h > 0 && (nw_w != self.win_w || nw_h != self.win_h);
                let surf_mismatch = sw > 0 && sh > 0 && (sw as u32 != self.cur_w || sh as u32 != self.cur_h);
                let mode_changed = op_mode != self.op_mode && nw_w > 0 && nw_h > 0 && (nw_w != self.cur_w || nw_h != self.cur_h);

                if win_changed || surf_mismatch || mode_changed {
                    if nw_w < 640 || nw_h < 360 {
                        let _ = nwindowSetModeDimensions(self.win, 1920, 1080, 1920, 1080);
                        let _ = nwindowGetDimensions(self.win, &mut nw_w, &mut nw_h);
                        if nw_w < 640 || nw_h < 360 {
                            nw_w = 1920;
                            nw_h = 1080;
                        }
                    }
                    glFinish();
                    let _ = nwindowSetCrop(self.win, 0, 0, 0, 0);
                    let _ = eglMakeCurrent(
                        self.display,
                        EGL_NO_SURFACE,
                        EGL_NO_SURFACE,
                        EGL_NO_CONTEXT,
                    );
                    let _ = eglDestroySurface(self.display, self.surface);
                    self.surface = eglCreateWindowSurface(self.display, self.cfg, self.win, null());
                    if self.surface == EGL_NO_SURFACE {
                        return false;
                    }
                    let _ = eglMakeCurrent(self.display, self.surface, self.surface, self.ctx);
                    let _ = eglSwapInterval(self.display, 1);
                    self.win_w = nw_w;
                    self.win_h = nw_h;
                    self.op_mode = op_mode;
                    self.cur_w = nw_w;
                    self.cur_h = nw_h;
                    let mut rsw: EGLint = 0;
                    let mut rsh: EGLint = 0;
                    if eglQuerySurface(self.display, self.surface, EGL_WIDTH, &mut rsw) != EGL_FALSE
                        && eglQuerySurface(self.display, self.surface, EGL_HEIGHT, &mut rsh)
                            != EGL_FALSE
                        && rsw > 0
                        && rsh > 0
                    {
                        self.cur_w = rsw as u32;
                        self.cur_h = rsh as u32;
                    }
                } else if op_mode != self.op_mode {
                    self.op_mode = op_mode;
                }
                true
            }
        }

        pub fn swap_buffers(&self) {
            unsafe {
                let _ = eglSwapBuffers(self.display, self.surface);
            }
        }

        /// Reads battery percent (-1 if unavailable), charging state, and local clock "HH:MM".
        pub fn read_system_status(&self) -> (i32, bool, [u8; 8]) {
            let mut pct: i32 = -1;
            let mut charging = false;
            let mut clock = [0u8; 8];
            unsafe {
                if self.psm_ready {
                    let mut bp: u32 = 0;
                    if r_succeeded(psmGetBatteryChargePercentage(&mut bp)) && bp <= 100 {
                        pct = bp as i32;
                    }
                    let mut ct: PsmChargerType = PSM_CHARGER_TYPE_UNCONNECTED;
                    if r_succeeded(psmGetChargerType(&mut ct)) {
                        charging = ct != PSM_CHARGER_TYPE_UNCONNECTED;
                    }
                }
                let now = time(null_mut());
                let tm = localtime(&now);
                if !tm.is_null() {
                    let h = ((*tm).tm_hour.clamp(0, 23)) as u8;
                    let m = ((*tm).tm_min.clamp(0, 59)) as u8;
                    clock[0] = b'0' + (h / 10);
                    clock[1] = b'0' + (h % 10);
                    clock[2] = b':';
                    clock[3] = b'0' + (m / 10);
                    clock[4] = b'0' + (m % 10);
                    clock[5] = 0;
                }
            }
            (pct, charging, clock)
        }

        pub fn shutdown(&mut self) {
            unsafe {
                glFinish();
                let _ = eglMakeCurrent(
                    self.display,
                    EGL_NO_SURFACE,
                    EGL_NO_SURFACE,
                    EGL_NO_CONTEXT,
                );
                if self.ctx != EGL_NO_CONTEXT {
                    let _ = eglDestroyContext(self.display, self.ctx);
                    self.ctx = EGL_NO_CONTEXT;
                }
                if self.surface != EGL_NO_SURFACE {
                    let _ = eglDestroySurface(self.display, self.surface);
                    self.surface = EGL_NO_SURFACE;
                }
                if self.display != EGL_NO_DISPLAY {
                    let _ = eglTerminate(self.display);
                    self.display = EGL_NO_DISPLAY;
                }
                if self.psm_ready {
                    psmExit();
                    self.psm_ready = false;
                }
            }
        }
    }

    pub fn build_gles_api() -> GlApi {
        GlApi {
            is_gles: true,
            viewport: glViewport,
            scissor: glScissor,
            enable: glEnable,
            disable: glDisable,
            blend_func: glBlendFunc,
            clear_color: glClearColor,
            clear: glClear,
            pixel_storei: glPixelStorei,
            create_shader: glCreateShader,
            shader_source: glShaderSource,
            compile_shader: glCompileShader,
            get_shaderiv: glGetShaderiv,
            delete_shader: glDeleteShader,
            create_program: glCreateProgram,
            attach_shader: glAttachShader,
            bind_attrib_location: glBindAttribLocation,
            link_program: glLinkProgram,
            get_programiv: glGetProgramiv,
            use_program: glUseProgram,
            delete_program: glDeleteProgram,
            get_uniform_location: glGetUniformLocation,
            uniform1i: glUniform1i,
            uniform1f: glUniform1f,
            uniform2f: glUniform2f,
            uniform4f: glUniform4f,
            gen_buffers: glGenBuffers,
            bind_buffer: glBindBuffer,
            buffer_data: glBufferData,
            delete_buffers: glDeleteBuffers,
            enable_vertex_attrib_array: glEnableVertexAttribArray,
            vertex_attrib_pointer: glVertexAttribPointer,
            draw_arrays: glDrawArrays,
            gen_textures: glGenTextures,
            bind_texture: glBindTexture,
            tex_parameteri: glTexParameteri,
            tex_image_2d: glTexImage2D,
            tex_sub_image_2d: glTexSubImage2D,
            delete_textures: glDeleteTextures,
            gen_framebuffers: glGenFramebuffers,
            bind_framebuffer: glBindFramebuffer,
            framebuffer_texture_2d: glFramebufferTexture2D,
            delete_framebuffers: glDeleteFramebuffers,
            gen_vertex_arrays: None,
            bind_vertex_array: None,
            get_error: glGetError,
            generate_mipmap: Some(glGenerateMipmap),
        }
    }
}

#[cfg(target_os = "none")]
pub use imp::*;
