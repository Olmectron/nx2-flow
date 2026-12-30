//! C-ABI bridge linking nx2-flow's C++20 menu with the pure-Rust
//! Switch 2 USB MTP server (`nx2flow-usbmtp`) and GPU GLES2 UI renderer (`nx2flow-gl`).

#![cfg_attr(target_os = "none", no_std)]

extern crate alloc;

pub mod egl;
pub mod ffi_types;
pub mod tex_cache;
pub mod ui;

use core::ffi::{c_char, c_int};
use core::sync::atomic::{AtomicU64, Ordering};

pub use ffi_types::*;

/// Status snapshot mirrored into `menu/source/modern_ffi.h`.
#[repr(C)]
#[derive(Copy, Clone, Debug)]
pub struct Nx2MtpStatus {
    /// 0 = Starting, 1 = WaitingCable, 2 = Connected, 3 = Session, 4 = Transfer, 5 = Error
    pub state: c_int,
    pub active: c_int,
    /// 0 = None, 1 = ToPc, 2 = ToSwitch, 3 = Copy
    pub dir: c_int,
    pub current_done: u64,
    pub current_total: u64,
    pub total_files: u64,
    pub total_bytes: u64,
    pub speed_bps: u64,
    pub elapsed_ms: u64,
    pub usb_mps: u32,
    pub current_file: [u8; 96],
    pub error_msg: [u8; 96],
}

impl Default for Nx2MtpStatus {
    fn default() -> Self {
        Self {
            state: 0,
            active: 0,
            dir: 0,
            current_done: 0,
            current_total: 0,
            total_files: 0,
            total_bytes: 0,
            speed_bps: 0,
            elapsed_ms: 0,
            usb_mps: 0,
            current_file: [0; 96],
            error_msg: [0; 96],
        }
    }
}

/// Lock-free EMA throughput tracker sampled on UI frames (`no_std`, zero allocations).
#[allow(dead_code)]
struct MtpRateTracker {
    prev_start_ms: AtomicU64,
    prev_sample_ms: AtomicU64,
    prev_done: AtomicU64,
    ema_bps: AtomicU64,
}

#[allow(dead_code)]
impl MtpRateTracker {
    const fn new() -> Self {
        Self {
            prev_start_ms: AtomicU64::new(0),
            prev_sample_ms: AtomicU64::new(0),
            prev_done: AtomicU64::new(0),
            ema_bps: AtomicU64::new(0),
        }
    }

    fn sample(&self, transferring: bool, start_ms: u64, done: u64, now_ms: u64) -> (u64, u64) {
        if !transferring {
            self.prev_start_ms.store(0, Ordering::Relaxed);
            self.ema_bps.store(0, Ordering::Relaxed);
            return (0, 0);
        }
        let elapsed_ms = now_ms.saturating_sub(start_ms);
        if self.prev_start_ms.load(Ordering::Relaxed) != start_ms {
            self.prev_start_ms.store(start_ms, Ordering::Relaxed);
            self.prev_sample_ms.store(now_ms, Ordering::Relaxed);
            self.prev_done.store(done, Ordering::Relaxed);
            self.ema_bps.store(0, Ordering::Relaxed);
        } else {
            let prev_t = self.prev_sample_ms.load(Ordering::Relaxed);
            let dt = now_ms.saturating_sub(prev_t);
            if dt >= 500 {
                let prev_d = self.prev_done.load(Ordering::Relaxed);
                let delta = done.saturating_sub(prev_d);
                let inst_bps = delta.saturating_mul(1000) / dt;
                let prev_ema = self.ema_bps.load(Ordering::Relaxed);
                let new_ema = if prev_ema == 0 {
                    inst_bps
                } else {
                    (prev_ema.saturating_mul(7).saturating_add(inst_bps.saturating_mul(3))) / 10
                };
                self.ema_bps.store(new_ema, Ordering::Relaxed);
                self.prev_sample_ms.store(now_ms, Ordering::Relaxed);
                self.prev_done.store(done, Ordering::Relaxed);
            }
        }
        let ema = self.ema_bps.load(Ordering::Relaxed);
        let speed_bps = if ema > 0 {
            ema
        } else if elapsed_ms >= 200 {
            done.saturating_mul(1000) / elapsed_ms
        } else {
            0
        };
        (speed_bps, elapsed_ms)
    }
}

#[allow(dead_code)]
static MTP_RATE: MtpRateTracker = MtpRateTracker::new();

fn copy_cstr(dst: &mut [u8], src: &str) {
    if dst.is_empty() {
        return;
    }
    let bytes = src.as_bytes();
    let max = dst.len() - 1;
    let n = core::cmp::min(bytes.len(), max);
    dst[..n].copy_from_slice(&bytes[..n]);
    dst[n] = 0;
}

fn read_mtp_status() -> Nx2MtpStatus {
    #[cfg(target_os = "none")]
    {
        let mut dst = Nx2MtpStatus::default();
        let snap = nx2flow_usbmtp::server::status();
        dst.state = snap.state as c_int;
        dst.active = nx2flow_usbmtp::server::is_active() as c_int;
        dst.dir = snap.dir as c_int;
        dst.current_done = snap.done;
        dst.current_total = snap.total;
        dst.total_files = (snap.files_to_pc as u64) + (snap.files_to_switch as u64);
        dst.total_bytes = snap.bytes_to_pc + snap.bytes_to_switch;
        let (speed_bps, elapsed_ms) = MTP_RATE.sample(
            snap.state == nx2flow_mtp::AppState::Transfer,
            snap.start_ms,
            snap.done,
            nx2flow_usbmtp::server::now_ms(),
        );
        dst.speed_bps = speed_bps;
        dst.elapsed_ms = elapsed_ms;
        dst.usb_mps = snap.usb_speed_mps;
        copy_cstr(&mut dst.current_file, snap.name_str());
        copy_cstr(&mut dst.error_msg, snap.error_str());
        dst
    }
    #[cfg(not(target_os = "none"))]
    {
        Nx2MtpStatus::default()
    }
}

/// Shared newlib heap allocator + panic handler for `aarch64-unknown-none`.
/// C++ owns `main` and the newlib heap, so Rust allocates from the exact same pool.
#[cfg(target_os = "none")]
mod runtime_support {
    use core::alloc::{GlobalAlloc, Layout};
    use core::ffi::c_void;
    use core::panic::PanicInfo;

    extern "C" {
        fn memalign(align: usize, size: usize) -> *mut c_void;
        fn free(ptr: *mut c_void);
        fn abort() -> !;
    }

    struct NewlibAlloc;

    unsafe impl GlobalAlloc for NewlibAlloc {
        unsafe fn alloc(&self, layout: Layout) -> *mut u8 {
            let align = layout.align().max(core::mem::size_of::<usize>());
            let size = layout.size().max(1);
            memalign(align, size) as *mut u8
        }

        unsafe fn dealloc(&self, ptr: *mut u8, _layout: Layout) {
            if !ptr.is_null() {
                free(ptr as *mut c_void);
            }
        }
    }

    #[global_allocator]
    static GLOBAL_ALLOC: NewlibAlloc = NewlibAlloc;

    #[panic_handler]
    fn panic(_info: &PanicInfo) -> ! {
        unsafe { abort() }
    }
}

// ---------------------------------------------------------------------------------------------
// USB MTP C ABI

/// Starts the Switch 2 USB MTP server on a background worker thread.
/// Returns 0 on success, -1 on error (message copied into `err_buf` if non-null).
#[no_mangle]
pub unsafe extern "C" fn nx2_mtp_start(
    prio: c_int,
    core: c_int,
    err_buf: *mut c_char,
    err_len: usize,
) -> c_int {
    #[cfg(target_os = "none")]
    {
        match nx2flow_usbmtp::server::start(prio, core) {
            Ok(()) => 0,
            Err(msg) => {
                if !err_buf.is_null() && err_len > 0 {
                    let out = core::slice::from_raw_parts_mut(err_buf as *mut u8, err_len);
                    copy_cstr(out, &msg);
                }
                -1
            }
        }
    }
    #[cfg(not(target_os = "none"))]
    {
        let _ = (prio, core, err_buf, err_len);
        0
    }
}

#[no_mangle]
pub extern "C" fn nx2_mtp_stop() {
    #[cfg(target_os = "none")]
    nx2flow_usbmtp::server::stop();
}

#[no_mangle]
pub extern "C" fn nx2_mtp_is_active() -> c_int {
    #[cfg(target_os = "none")]
    {
        nx2flow_usbmtp::server::is_active() as c_int
    }
    #[cfg(not(target_os = "none"))]
    {
        0
    }
}

#[no_mangle]
pub unsafe extern "C" fn nx2_mtp_get_status(out: *mut Nx2MtpStatus) {
    if out.is_null() {
        return;
    }
    *out = read_mtp_status();
}

// ---------------------------------------------------------------------------------------------
// Modern GPU Renderer C ABI (Switch 2 EGL/GLES2)

#[cfg(target_os = "none")]
mod modern_rt {
    use alloc::boxed::Box;
    use alloc::vec::Vec;
    use core::ffi::c_int;

    use nx2flow_gl::core::draw::DrawList;
    use nx2flow_gl::core::font::FontAtlas;
    use nx2flow_gl::renderer::GlRenderer;

    use crate::egl::{build_gles_api, EglState};
    use crate::ffi_types::{Nx2Ask, Nx2HitOut, Nx2Theme};
    use crate::read_mtp_status;
    use crate::tex_cache::{TextureCache, FALLBACK_SLOT, TOTAL_TEXTURE_SLOTS};
    use crate::ui::{SysStatus, UiCtx};

    pub struct ModernRuntime {
        pub egl: EglState,
        pub gl: GlRenderer,
        pub fonts: FontAtlas,
        pub dl: DrawList,
        pub cache: TextureCache,
        pub hits: Vec<Nx2HitOut>,
        pub sys: SysStatus,
        pub last_sys_poll: f32,
    }

    static mut RUNTIME: Option<Box<ModernRuntime>> = None;

    pub fn init() -> c_int {
        unsafe {
            let slot = core::ptr::addr_of_mut!(RUNTIME);
            if (*slot).is_some() {
                return 0;
            }
            let egl = match EglState::init() {
                Some(e) => e,
                None => return -1,
            };
            let mut gl = GlRenderer::new(build_gles_api());
            gl.reserve_texture_slots(TOTAL_TEXTURE_SLOTS);
            let fonts = FontAtlas::new();
            let (pct, charging, clock) = egl.read_system_status();
            let fb_w = egl.cur_w;
            let fb_h = egl.cur_h;
            *slot = Some(Box::new(ModernRuntime {
                egl,
                gl,
                fonts,
                dl: DrawList::default(),
                cache: TextureCache::new(),
                hits: Vec::with_capacity(64),
                sys: SysStatus {
                    battery_pct: pct,
                    charging,
                    clock,
                    fb_w,
                    fb_h,
                },
                last_sys_poll: -10.0,
            }));
            0
        }
    }

    pub fn shutdown() {
        unsafe {
            let slot = core::ptr::addr_of_mut!(RUNTIME);
            if let Some(mut rt) = (*slot).take() {
                rt.gl.reset_textures();
                rt.egl.shutdown();
            }
        }
    }

    pub fn with_rt<R>(f: impl FnOnce(&mut ModernRuntime) -> R) -> Option<R> {
        unsafe { (*core::ptr::addr_of_mut!(RUNTIME)).as_deref_mut().map(f) }
    }

    pub unsafe fn finish_frame(
        rt: &mut ModernRuntime,
        hits_out: *mut Nx2HitOut,
        max_hits: c_int,
    ) -> c_int {
        let fb_w = rt.egl.cur_w.max(1) as i32;
        let fb_h = rt.egl.cur_h.max(1) as i32;
        rt.gl.render(&rt.dl, &mut rt.fonts, fb_w, fb_h, 0);
        rt.egl.swap_buffers();

        if hits_out.is_null() || max_hits <= 0 {
            return 0;
        }
        let n = rt.hits.len().min(max_hits as usize);
        if n > 0 {
            core::ptr::copy_nonoverlapping(rt.hits.as_ptr(), hits_out, n);
        }
        n as c_int
    }

    pub unsafe fn render_scene(
        theme: *const Nx2Theme,
        ask: *const Nx2Ask,
        hits_out: *mut Nx2HitOut,
        max_hits: c_int,
        draw: impl FnOnce(&mut UiCtx<'_>),
    ) -> c_int {
        let Some(rt) = with_rt(|r| r as *mut ModernRuntime) else {
            return 0;
        };
        let rt = &mut *rt;
        if !rt.egl.maybe_resize() {
            return 0;
        }
        let default_theme = Nx2Theme::default();
        let theme_ref = if theme.is_null() {
            &default_theme
        } else {
            &*theme
        };
        if (theme_ref.time_sec - rt.last_sys_poll).abs() >= 1.0 {
            let (pct, charging, clock) = rt.egl.read_system_status();
            rt.sys = SysStatus {
                battery_pct: pct,
                charging,
                clock,
                fb_w: rt.egl.cur_w,
                fb_h: rt.egl.cur_h,
            };
            rt.last_sys_poll = theme_ref.time_sec;
        } else {
            rt.sys.fb_w = rt.egl.cur_w;
            rt.sys.fb_h = rt.egl.cur_h;
        }
        let mtp = read_mtp_status();
        let mut ctx = crate::ui::UiCtx::new(
            &mut rt.dl,
            &mut rt.fonts,
            &rt.cache,
            &mut rt.hits,
            theme_ref,
            rt.sys,
            mtp,
        );
        draw(&mut ctx);
        if !ask.is_null() {
            ctx.draw_overlays(&*ask);
        } else {
            let no_ask = Nx2Ask::default();
            ctx.draw_overlays(&no_ask);
        }
        finish_frame(rt, hits_out, max_hits)
    }

    pub unsafe fn upload_fallback(rgba: *const u8, w: c_int, h: c_int) -> bool {
        if rgba.is_null() || w <= 0 || h <= 0 {
            return false;
        }
        let len = (w as usize).saturating_mul(h as usize).saturating_mul(4);
        let bytes = core::slice::from_raw_parts(rgba, len);
        with_rt(|rt| {
            rt.gl.update_rgba_slot(FALLBACK_SLOT, w as u32, h as u32, bytes);
            true
        })
        .unwrap_or(false)
    }
}

#[no_mangle]
pub extern "C" fn nx2_modern_init() -> c_int {
    #[cfg(target_os = "none")]
    {
        modern_rt::init()
    }
    #[cfg(not(target_os = "none"))]
    {
        -1
    }
}

#[no_mangle]
pub extern "C" fn nx2_modern_shutdown() {
    #[cfg(target_os = "none")]
    modern_rt::shutdown();
}

#[no_mangle]
pub extern "C" fn nx2_modern_has_texture(key: u64) -> c_int {
    #[cfg(target_os = "none")]
    {
        modern_rt::with_rt(|rt| if rt.cache.has(key).is_some() { 1 } else { 0 }).unwrap_or(0)
    }
    #[cfg(not(target_os = "none"))]
    {
        let _ = key;
        0
    }
}

#[no_mangle]
pub unsafe extern "C" fn nx2_modern_upload_texture(
    key: u64,
    rgba: *const u8,
    w: c_int,
    h: c_int,
) -> c_int {
    #[cfg(target_os = "none")]
    {
        if key == 0 || rgba.is_null() || w <= 0 || h <= 0 {
            return 0;
        }
        let len = (w as usize).saturating_mul(h as usize).saturating_mul(4);
        let bytes = core::slice::from_raw_parts(rgba, len);
        modern_rt::with_rt(|rt| {
            let (slot, _evicted) = rt.cache.allocate_slot(key);
            rt.gl.upload_rgba_slot(slot, w as u32, h as u32, bytes);
            1
        })
        .unwrap_or(0)
    }
    #[cfg(not(target_os = "none"))]
    {
        let _ = (key, rgba, w, h);
        0
    }
}

#[no_mangle]
pub extern "C" fn nx2_modern_invalidate_texture(key: u64) {
    #[cfg(target_os = "none")]
    {
        modern_rt::with_rt(|rt| {
            if let Some(slot) = rt.cache.invalidate(key) {
                rt.gl.clear_texture_slot(slot);
            }
        });
    }
    #[cfg(not(target_os = "none"))]
    {
        let _ = key;
    }
}

#[no_mangle]
pub extern "C" fn nx2_modern_clear_textures() {
    #[cfg(target_os = "none")]
    {
        modern_rt::with_rt(|rt| {
            rt.cache.clear();
            rt.gl.reserve_texture_slots(tex_cache::TOTAL_TEXTURE_SLOTS);
        });
    }
}

#[no_mangle]
pub unsafe extern "C" fn nx2_modern_render_shelf(
    theme: *const Nx2Theme,
    frame: *const Nx2ShelfFrame,
    ask: *const Nx2Ask,
    hits_out: *mut Nx2HitOut,
    max_hits: c_int,
) -> c_int {
    #[cfg(target_os = "none")]
    {
        if frame.is_null() {
            return 0;
        }
        modern_rt::render_scene(theme, ask, hits_out, max_hits, |ctx| {
            ctx.draw_shelf(&*frame);
        })
    }
    #[cfg(not(target_os = "none"))]
    {
        let _ = (theme, frame, ask, hits_out, max_hits);
        0
    }
}

#[no_mangle]
pub unsafe extern "C" fn nx2_modern_render_two_col(
    theme: *const Nx2Theme,
    frame: *const Nx2TwoColFrame,
    ask: *const Nx2Ask,
    hits_out: *mut Nx2HitOut,
    max_hits: c_int,
) -> c_int {
    #[cfg(target_os = "none")]
    {
        if frame.is_null() {
            return 0;
        }
        modern_rt::render_scene(theme, ask, hits_out, max_hits, |ctx| {
            ctx.draw_two_col(&*frame);
        })
    }
    #[cfg(not(target_os = "none"))]
    {
        let _ = (theme, frame, ask, hits_out, max_hits);
        0
    }
}

#[no_mangle]
pub unsafe extern "C" fn nx2_modern_render_list(
    theme: *const Nx2Theme,
    frame: *const Nx2ListFrame,
    ask: *const Nx2Ask,
    hits_out: *mut Nx2HitOut,
    max_hits: c_int,
) -> c_int {
    #[cfg(target_os = "none")]
    {
        if frame.is_null() {
            return 0;
        }
        modern_rt::render_scene(theme, ask, hits_out, max_hits, |ctx| {
            ctx.draw_list(&*frame);
        })
    }
    #[cfg(not(target_os = "none"))]
    {
        let _ = (theme, frame, ask, hits_out, max_hits);
        0
    }
}

#[no_mangle]
pub unsafe extern "C" fn nx2_modern_render_appearance(
    theme: *const Nx2Theme,
    frame: *const Nx2AppearanceFrame,
    ask: *const Nx2Ask,
    hits_out: *mut Nx2HitOut,
    max_hits: c_int,
) -> c_int {
    #[cfg(target_os = "none")]
    {
        if frame.is_null() {
            return 0;
        }
        modern_rt::render_scene(theme, ask, hits_out, max_hits, |ctx| {
            ctx.draw_appearance(&*frame);
        })
    }
    #[cfg(not(target_os = "none"))]
    {
        let _ = (theme, frame, ask, hits_out, max_hits);
        0
    }
}

#[no_mangle]
pub unsafe extern "C" fn nx2_modern_render_transfer(
    theme: *const Nx2Theme,
    frame: *const Nx2TransferFrame,
    ask: *const Nx2Ask,
    hits_out: *mut Nx2HitOut,
    max_hits: c_int,
) -> c_int {
    #[cfg(target_os = "none")]
    {
        if frame.is_null() {
            return 0;
        }
        modern_rt::render_scene(theme, ask, hits_out, max_hits, |ctx| {
            ctx.draw_transfer(&*frame);
        })
    }
    #[cfg(not(target_os = "none"))]
    {
        let _ = (theme, frame, ask, hits_out, max_hits);
        0
    }
}

#[no_mangle]
pub unsafe extern "C" fn nx2_modern_render_log(
    theme: *const Nx2Theme,
    frame: *const Nx2LogFrame,
    ask: *const Nx2Ask,
    hits_out: *mut Nx2HitOut,
    max_hits: c_int,
) -> c_int {
    #[cfg(target_os = "none")]
    {
        if frame.is_null() {
            return 0;
        }
        modern_rt::render_scene(theme, ask, hits_out, max_hits, |ctx| {
            ctx.draw_log(&*frame);
        })
    }
    #[cfg(not(target_os = "none"))]
    {
        let _ = (theme, frame, ask, hits_out, max_hits);
        0
    }
}

#[no_mangle]
pub unsafe extern "C" fn nx2_modern_render_progress(
    theme: *const Nx2Theme,
    frame: *const Nx2ProgressFrame,
    ask: *const Nx2Ask,
    hits_out: *mut Nx2HitOut,
    max_hits: c_int,
) -> c_int {
    #[cfg(target_os = "none")]
    {
        if frame.is_null() {
            return 0;
        }
        modern_rt::render_scene(theme, ask, hits_out, max_hits, |ctx| {
            ctx.draw_progress(&*frame);
        })
    }
    #[cfg(not(target_os = "none"))]
    {
        let _ = (theme, frame, ask, hits_out, max_hits);
        0
    }
}

#[no_mangle]
pub unsafe extern "C" fn nx2_modern_render_rgba_fallback(
    rgba: *const u8,
    w: c_int,
    h: c_int,
) -> c_int {
    #[cfg(target_os = "none")]
    {
        if !modern_rt::upload_fallback(rgba, w, h) {
            return 0;
        }
        let Some(rt) = modern_rt::with_rt(|r| r as *mut modern_rt::ModernRuntime) else {
            return 0;
        };
        let rt = &mut *rt;
        if !rt.egl.maybe_resize() {
            return 0;
        }
        let theme = Nx2Theme::default();
        let mtp = read_mtp_status();
        let mut ctx = crate::ui::UiCtx::new(
            &mut rt.dl,
            &mut rt.fonts,
            &rt.cache,
            &mut rt.hits,
            &theme,
            rt.sys,
            mtp,
        );
        ctx.draw_fallback_rgba();
        let _ = modern_rt::finish_frame(rt, core::ptr::null_mut(), 0);
        1
    }
    #[cfg(not(target_os = "none"))]
    {
        let _ = (rgba, w, h);
        0
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn copy_cstr_truncates_and_terminates() {
        let mut buf = [0xAAu8; 5];
        copy_cstr(&mut buf, "abcdef");
        assert_eq!(&buf, b"abcd\0");
    }

    #[test]
    fn host_mtp_stubs_are_safe() {
        assert_eq!(nx2_mtp_is_active(), 0);
        let mut st = Nx2MtpStatus::default();
        unsafe { nx2_mtp_get_status(&mut st) };
        assert_eq!(st.active, 0);
    }

    #[test]
    fn mtp_rate_tracker_computes_avg_ema_and_resets() {
        let rt = MtpRateTracker::new();
        // Start of transfer at t=1000 with 0 bytes -> speed 0, elapsed 0
        assert_eq!(rt.sample(true, 1000, 0, 1000), (0, 0));
        // At t=1250 (250ms elapsed, before 500ms EMA sample) -> average = 10 MB / 0.25s = 40 MB/s
        assert_eq!(rt.sample(true, 1000, 2_500_000, 1250), (10_000_000, 250));
        // At t=1500 (500ms since prev_sample) -> EMA seeded with 20 MB/s
        assert_eq!(rt.sample(true, 1000, 10_000_000, 1500), (20_000_000, 500));
        // At t=2000 (another 500ms, +5 MB = 10 MB/s inst) -> 0.7 * 20M + 0.3 * 10M = 17M
        assert_eq!(rt.sample(true, 1000, 15_000_000, 2000), (17_000_000, 1000));
        // Idle resets cleanly
        assert_eq!(rt.sample(false, 1000, 15_000_000, 2200), (0, 0));
    }
}
