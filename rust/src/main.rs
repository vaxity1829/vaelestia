//! Rust Edition: the moving parts of the desktop widgets, drawn by a program of
//! their own, so the shell's full-screen widget window stays still while they
//! move.
//!
//! The shell starts it, says what goes where, one line a time on the standard
//! input, and it ends when that closes. Each widget gets a small window that
//! lets the pointer through, kept directly above the shell's widget window and
//! under every app.
//!
//! A visualiser, whose bars it works out from what the speakers play:
//!
//!   w KEY HWND X0 Y0 X1 Y1 X2 Y2 X3 Y3 WIDTH HEIGHT BARS GAP BARWIDTH LEAST
//!     MIRROR COLOUR SHADOW OPACITY LIVE BANDS
//!
//! Anything else, as shapes and pictures of text (see scene.rs), drawn again
//! when the shell says something different:
//!
//!   s KEY HWND X0 Y0 X1 Y1 X2 Y2 X3 Y3 WIDTH HEIGHT OPACITY SHADOW LIVE|SHAPE|…
//!   p KEY ID WIDTH HEIGHT PIXELS      a picture: how much each pixel is covered,
//!                                     rows from the top, base 64
//!   f KEY ID                          forget that picture
//!   x KEY                             the widget has gone
//!
//! HWND is the shell's widget window. The corners are pixels of the screen, the
//! sizes are the widget's own flat units, COLOUR is #rrggbb or #aarrggbb. LIVE
//! is 0 while the desktop is covered; BANDS is how many the sound is split into.

#![windows_subsystem = "windows"]
// Calls into Windows, on the one thread that owns the windows.
#![allow(unsafe_op_in_unsafe_fn)]

mod audio;
mod draw;
mod scene;

use std::collections::HashMap;
use std::io::BufRead;
use std::sync::mpsc;
use std::time::{Duration, Instant};

use windows::core::{w, Result, PCWSTR};
use windows::Win32::Foundation::{COLORREF, HANDLE, HWND, LPARAM, LRESULT, POINT, SIZE, WPARAM};
use windows::Win32::Graphics::Gdi::{
    CreateCompatibleDC, CreateDIBSection, DeleteDC, DeleteObject, SelectObject, AC_SRC_ALPHA,
    AC_SRC_OVER, BITMAPINFO, BITMAPINFOHEADER, BI_RGB, BLENDFUNCTION, DIB_RGB_COLORS, HBITMAP, HDC,
    HGDIOBJ,
};
use windows::Win32::System::Com::{CoInitializeEx, COINIT_MULTITHREADED};
use windows::Win32::System::LibraryLoader::GetModuleHandleW;
use windows::Win32::System::Threading::{
    CreateWaitableTimerExW, GetCurrentThreadId, SetWaitableTimer,
    CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS,
};
use windows::Win32::UI::HiDpi::{
    SetProcessDpiAwarenessContext, DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2,
};
use windows::Win32::UI::WindowsAndMessaging::{
    CreateWindowExW, DefWindowProcW, DestroyWindow, DispatchMessageW, GetWindow, GetWindowLongPtrW,
    IsWindow, IsWindowVisible, MsgWaitForMultipleObjectsEx, PeekMessageW, PostThreadMessageW,
    RegisterClassW, SetWindowPos, ShowWindow, UpdateLayeredWindow, GWL_EXSTYLE, GW_HWNDPREV,
    HTTRANSPARENT, HWND_NOTOPMOST, HWND_TOP, HWND_TOPMOST, MSG, MWMO_INPUTAVAILABLE, PM_NOREMOVE,
    PM_REMOVE, QS_ALLINPUT, SET_WINDOW_POS_FLAGS, SWP_NOACTIVATE, SWP_NOMOVE, SWP_NOOWNERZORDER,
    SWP_NOSIZE, SWP_NOZORDER, SWP_SHOWWINDOW,
    SW_HIDE, ULW_ALPHA, WM_APP, WM_NCHITTEST, WNDCLASSW, WS_EX_LAYERED, WS_EX_NOACTIVATE,
    WS_EX_TOOLWINDOW, WS_EX_TOPMOST, WS_EX_TRANSPARENT, WS_POPUP,
};

use crate::draw::{Canvas, Look, Plane};
use crate::scene::{colour, Picture, Shade, Shape};

const CLASS: PCWSTR = w!("VaelestiaVisualiser");
/// As often as the shell's own widgets move (WidgetStore.beat).
const FRAME: Duration = Duration::from_micros(33_333);
/// How often to look around while nothing moves.
const IDLE: Duration = Duration::from_millis(250);

/// Where the shell put something: over which window, on which four pixels.
#[derive(Clone, Copy, PartialEq)]
struct Place {
    owner: isize,
    corners: [(f32, f32); 4],
    width: f32,
    height: f32,
    opacity: f32,
    live: bool,
}

/// What goes there.
#[derive(Clone, PartialEq)]
enum Content {
    Bars { look: Look, bands: usize },
    Scene { shapes: Vec<Shape>, shadow: bool },
}

enum Said {
    Put(String, Place, Content),
    Picture(String, String, Picture),
    Forget(String, String),
    Remove(String),
}

/// The window, its corners and its size, which every widget's line starts with.
fn place(words: &[&str], opacity: &str, live: &str) -> Option<Place> {
    let number = |text: &str| text.parse::<f32>().ok().filter(|v| v.is_finite());
    let mut corners = [(0.0, 0.0); 4];
    for (i, corner) in corners.iter_mut().enumerate() {
        *corner = (number(words[1 + 2 * i])?, number(words[2 + 2 * i])?);
        if corner.0.abs() > 100_000.0 || corner.1.abs() > 100_000.0 {
            return None;
        }
    }
    Some(Place {
        owner: words[0].parse().ok()?,
        corners,
        width: number(words[9])?.clamp(1.0, 8000.0),
        height: number(words[10])?.clamp(1.0, 8000.0),
        opacity: number(opacity)?.clamp(0.0, 1.0),
        live: live == "1",
    })
}

/// None for a line that is not one of ours, or does not add up.
fn parse(line: &str) -> Option<Said> {
    let (head, shapes) = match line.split_once('|') {
        Some((head, rest)) => (head, Some(rest)),
        None => (line, None),
    };
    let mut words = head.split_ascii_whitespace();
    let kind = words.next()?;
    let key = words.next()?.to_owned();
    let words: Vec<&str> = words.collect();
    match (kind, words.len()) {
        ("x", 0) => Some(Said::Remove(key)),
        ("f", 1) => Some(Said::Forget(key, words[0].to_owned())),
        ("p", 4) => {
            let width: usize = words[1].parse().ok().filter(|v| (1..=4096).contains(v))?;
            let height: usize = words[2].parse().ok().filter(|v| (1..=4096).contains(v))?;
            let alpha = scene::unpack(words[3]).filter(|a| a.len() == width * height)?;
            Some(Said::Picture(key, words[0].to_owned(), Picture::new(width, height, alpha)))
        }
        ("w", 21) => {
            let number = |at: usize| words[at].parse::<f32>().ok().filter(|v| v.is_finite());
            let flag = |at: usize| words[at] == "1";
            let place = place(&words, words[18], words[19])?;
            let look = Look {
                width: place.width,
                height: place.height,
                bars: (number(11)? as usize).clamp(1, 512),
                gap: number(12)?.max(0.0),
                bar_width: number(13)?.clamp(0.5, 8000.0),
                least: number(14)?.max(0.0),
                mirror: flag(15),
                colour: colour(words[16])?,
                shadow: flag(17),
            };
            let bands = words[20].parse().ok()?;
            Some(Said::Put(key, place, Content::Bars { look, bands }))
        }
        ("s", 14) => {
            let place = place(&words, words[11], words[13])?;
            let shapes = shapes
                .unwrap_or("")
                .split('|')
                .filter(|s| !s.is_empty())
                .map(scene::parse)
                .collect::<Option<Vec<_>>>()?;
            Some(Said::Put(key, place, Content::Scene { shapes, shadow: words[12] == "1" }))
        }
        _ => None,
    }
}

/// The pixels a window shows, shared with GDI.
struct Surface {
    dc: HDC,
    bitmap: HBITMAP,
    before: HGDIOBJ,
    bits: *mut u32,
    width: usize,
    height: usize,
}

impl Surface {
    unsafe fn new(width: usize, height: usize) -> Result<Self> {
        let info = BITMAPINFO {
            bmiHeader: BITMAPINFOHEADER {
                biSize: size_of::<BITMAPINFOHEADER>() as u32,
                biWidth: width as i32,
                biHeight: -(height as i32), // rows from the top
                biPlanes: 1,
                biBitCount: 32,
                biCompression: BI_RGB.0,
                ..Default::default()
            },
            ..Default::default()
        };
        let mut bits = std::ptr::null_mut();
        let dc = CreateCompatibleDC(None);
        let bitmap = match CreateDIBSection(Some(dc), &info, DIB_RGB_COLORS, &mut bits, None, 0) {
            Ok(bitmap) => bitmap,
            Err(error) => {
                let _ = DeleteDC(dc);
                return Err(error);
            }
        };
        let before = SelectObject(dc, bitmap.into());
        Ok(Self { dc, bitmap, before, bits: bits.cast(), width, height })
    }

    fn pixels(&mut self) -> &mut [u32] {
        // SAFETY: the bitmap is width by height 32-bit pixels for as long as
        // self lives, and only this thread touches it.
        unsafe { std::slice::from_raw_parts_mut(self.bits, self.width * self.height) }
    }
}

impl Drop for Surface {
    fn drop(&mut self) {
        // SAFETY: made in new() and released once.
        unsafe {
            SelectObject(self.dc, self.before);
            let _ = DeleteObject(self.bitmap.into());
            let _ = DeleteDC(self.dc);
        }
    }
}

struct Widget {
    window: HWND,
    place: Place,
    content: Content,
    surface: Option<Surface>,
    canvas: Canvas,
    shade: Shade,
    heights: Vec<f32>,
    /// The heights on screen, in quarters of a unit: the same again is not drawn.
    drawn: Vec<i32>,
    /// The place or content changed since it was drawn.
    stale: bool,
    /// The window has a picture to show.
    ready: bool,
    visible: bool,
    /// Draws that failed, one after another.
    failures: u32,
}

impl Drop for Widget {
    fn drop(&mut self) {
        // SAFETY: our own window.
        let _ = unsafe { DestroyWindow(self.window) };
    }
}

impl Widget {
    unsafe fn new(place: Place, content: Content) -> Result<Self> {
        let window = CreateWindowExW(
            WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
            CLASS,
            w!("vaelestia-visualiser"),
            WS_POPUP,
            0,
            0,
            0,
            0,
            None,
            None,
            Some(GetModuleHandleW(None)?.into()),
            None,
        )?;
        Ok(Self {
            window,
            place,
            content,
            surface: None,
            canvas: Canvas::default(),
            shade: Shade::default(),
            heights: Vec::new(),
            drawn: Vec::new(),
            stale: true,
            ready: false,
            visible: false,
            failures: 0,
        })
    }

    fn wanted(&self) -> bool {
        self.place.opacity > 0.0
    }

    /// The bands of sound it wants to hear, if it is one that listens.
    fn listening(&self) -> Option<usize> {
        match &self.content {
            Content::Bars { bands, .. } if self.wanted() && self.place.live => Some((*bands).clamp(1, 512)),
            _ => None,
        }
    }

    unsafe fn hide(&mut self) {
        self.ready = false;
        if self.visible {
            let _ = ShowWindow(self.window, SW_HIDE);
            self.visible = false;
        }
    }

    /// Draws it, if that changes anything.
    unsafe fn draw(&mut self, levels: &[f32], pictures: Option<&HashMap<String, Picture>>) -> Result<()> {
        if !self.wanted() {
            self.hide();
            return Ok(());
        }
        let mut now = Vec::new();
        match &self.content {
            Content::Bars { look, .. } => {
                // Covered, it keeps its last picture.
                if !self.place.live && !self.stale && self.ready {
                    return Ok(());
                }
                draw::heights(look, if self.place.live { levels } else { &[] }, &mut self.heights);
                now.extend(self.heights.iter().map(|h| (h * 4.0).round() as i32));
                if !self.stale && self.ready && now == self.drawn {
                    return Ok(());
                }
            }
            Content::Scene { .. } => {
                if !self.stale && self.ready {
                    return Ok(());
                }
            }
        }

        // The window: around the four corners, with room for the shadow.
        let Place { corners: c, width: flat_width, height: flat_height, .. } = self.place;
        let along = |a: usize, b: usize, flat: f32| (c[a].0 - c[b].0).hypot(c[a].1 - c[b].1) / flat;
        let scale = along(1, 0, flat_width)
            .max(along(2, 3, flat_width))
            .max(along(3, 0, flat_height))
            .max(along(2, 1, flat_height));
        let reach = match &self.content {
            Content::Bars { look, .. } => draw::reach(look),
            Content::Scene { shadow: true, .. } => scene::REACH,
            Content::Scene { shadow: false, .. } => 1.0,
        };
        let margin = (reach * scale).ceil() + 1.0;
        let least = |f: fn(&(f32, f32)) -> f32| c.iter().map(f).fold(f32::MAX, f32::min);
        let most = |f: fn(&(f32, f32)) -> f32| c.iter().map(f).fold(f32::MIN, f32::max);
        let left = (least(|p| p.0) - margin).floor();
        let top = (least(|p| p.1) - margin).floor();
        let width = ((most(|p| p.0) + margin).ceil() - left).clamp(1.0, 8192.0) as usize;
        let height = ((most(|p| p.1) + margin).ceil() - top).clamp(1.0, 8192.0) as usize;
        let Some(plane) = Plane::new(flat_width, flat_height, c.map(|(x, y)| (x - left, y - top))) else {
            self.hide();
            return Ok(());
        };
        if self.surface.as_ref().is_none_or(|s| s.width != width || s.height != height) {
            self.surface = None;
            self.surface = Some(Surface::new(width, height)?);
            self.canvas.resize(width, height);
        }
        let Some(surface) = &mut self.surface else { return Ok(()) };
        match &self.content {
            Content::Bars { look, .. } => self.canvas.draw(look, &plane, &self.heights, surface.pixels()),
            Content::Scene { shapes, shadow } => {
                let none = HashMap::new();
                scene::paint(shapes, &plane, pictures.unwrap_or(&none), surface.pixels(), width, height);
                if *shadow {
                    self.shade.under(surface.pixels(), width, height, scale);
                }
            }
        }

        let position = POINT { x: left as i32, y: top as i32 };
        let size = SIZE { cx: width as i32, cy: height as i32 };
        let blend = BLENDFUNCTION {
            BlendOp: AC_SRC_OVER as u8,
            BlendFlags: 0,
            SourceConstantAlpha: (self.place.opacity * 255.0).round() as u8,
            AlphaFormat: AC_SRC_ALPHA as u8,
        };
        UpdateLayeredWindow(
            self.window,
            None,
            Some(&position),
            Some(&size),
            Some(surface.dc),
            Some(&POINT::default()),
            COLORREF(0),
            Some(&blend),
            ULW_ALPHA,
        )?;
        self.drawn = now;
        self.stale = false;
        self.ready = true;
        Ok(())
    }

    /// Draws, and puts the window in its place. A draw can fail while the screen
    /// is being changed or locked: it is tried again, and only if it goes on
    /// failing does the program give up, so that the shell draws it all itself.
    unsafe fn show(&mut self, levels: &[f32], pictures: Option<&HashMap<String, Picture>>, ours: &[HWND]) -> Result<()> {
        match self.draw(levels, pictures) {
            Ok(()) => self.failures = 0,
            Err(error) if self.failures >= 300 => return Err(error),
            Err(_) => {
                self.failures += 1;
                self.stale = true;
            }
        }
        self.follow(ours);
        Ok(())
    }

    /// Keeps the window directly above the shell's widget window: over the
    /// widgets, under every app. A new picture is first shown in that place.
    unsafe fn follow(&mut self, ours: &[HWND]) {
        let owner = HWND(self.place.owner as *mut _);
        if !self.ready || !IsWindow(Some(owner)).as_bool() {
            return;
        }
        if self.visible {
            let mut above = GetWindow(owner, GW_HWNDPREV).ok();
            while let Some(window) = above {
                if window == self.window {
                    return;
                }
                if !ours.contains(&window) && IsWindowVisible(window).as_bool() {
                    break;
                }
                above = GetWindow(window, GW_HWNDPREV).ok();
            }
        }
        // Under what is just above the widgets; to the top of the ordinary
        // windows if that is one which stays on top.
        let after = match GetWindow(owner, GW_HWNDPREV) {
            Ok(window) if window == self.window => None,
            Ok(window) if GetWindowLongPtrW(window, GWL_EXSTYLE) as u32 & WS_EX_TOPMOST.0 == 0 => Some(window),
            _ => Some(HWND_TOP),
        };
        const STILL: SET_WINDOW_POS_FLAGS =
            SET_WINDOW_POS_FLAGS(SWP_NOMOVE.0 | SWP_NOSIZE.0 | SWP_NOACTIVATE.0 | SWP_NOOWNERZORDER.0);
        let show = if self.visible { STILL } else { STILL | SWP_SHOWWINDOW };
        let put = |after: Option<HWND>, how| SetWindowPos(self.window, after, 0, 0, 0, 0, how).is_ok();
        let placed = match after {
            None => put(None, show | SWP_NOZORDER),
            // Windows lets a program in the background raise a window only by
            // way of the ones that stay on top (the shell does the same).
            Some(HWND_TOP) => put(Some(HWND_TOPMOST), show) && put(Some(HWND_NOTOPMOST), STILL),
            Some(window) => put(Some(window), show),
        };
        if !placed {
            return;
        }
        self.visible = true;
        // Kept under the widgets all the same (their window has the keyboard,
        // say): they are put under this one instead.
        if !self.is_above(owner) {
            let _ = SetWindowPos(owner, Some(self.window), 0, 0, 0, 0, STILL);
        }
    }

    unsafe fn is_above(&self, other: HWND) -> bool {
        let mut above = GetWindow(other, GW_HWNDPREV).ok();
        while let Some(window) = above {
            if window == self.window {
                return true;
            }
            above = GetWindow(window, GW_HWNDPREV).ok();
        }
        false
    }
}

unsafe extern "system" fn procedure(window: HWND, message: u32, wparam: WPARAM, lparam: LPARAM) -> LRESULT {
    if message == WM_NCHITTEST {
        return LRESULT(HTTRANSPARENT as isize);
    }
    DefWindowProcW(window, message, wparam, lparam)
}

/// Lines from the shell, on a thread of their own. None: the shell has gone.
unsafe fn listen() -> mpsc::Receiver<Option<Said>> {
    let (send, receive) = mpsc::channel();
    let main = GetCurrentThreadId();
    // The thread must have a message queue before it can be woken.
    let mut message = MSG::default();
    let _ = PeekMessageW(&mut message, None, 0, 0, PM_NOREMOVE);
    std::thread::spawn(move || {
        let wake = || {
            // SAFETY: posting to a thread needs nothing but its number.
            let _ = unsafe { PostThreadMessageW(main, WM_APP, WPARAM(0), LPARAM(0)) };
        };
        for line in std::io::stdin().lock().lines() {
            let Ok(line) = line else { break };
            if let Some(said) = parse(&line) {
                if send.send(Some(said)).is_err() {
                    return;
                }
                wake();
            }
        }
        let _ = send.send(None);
        wake();
    });
    receive
}

unsafe fn run() -> Result<()> {
    let _ = SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(None, COINIT_MULTITHREADED).ok()?;
    let class = WNDCLASSW {
        lpfnWndProc: Some(procedure),
        hInstance: GetModuleHandleW(None)?.into(),
        lpszClassName: CLASS,
        ..Default::default()
    };
    RegisterClassW(&class);
    // A timer fine enough for 30 frames a second without speeding up Windows'.
    let timer: HANDLE = CreateWaitableTimerExW(
        None,
        None,
        CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
        TIMER_ALL_ACCESS.0,
    )?;

    let said = listen();
    let mut widgets: HashMap<String, Widget> = HashMap::new();
    // By widget, then by name: they may come before the widget they are for.
    let mut pictures: HashMap<String, HashMap<String, Picture>> = HashMap::new();
    let mut sound = audio::Loopback::new();
    let mut levels = Vec::new();
    let mut next = Instant::now();
    let mut heard = Instant::now();
    loop {
        let mut message = MSG::default();
        while PeekMessageW(&mut message, None, 0, 0, PM_REMOVE).as_bool() {
            DispatchMessageW(&message);
        }
        while let Ok(line) = said.try_recv() {
            match line {
                None => return Ok(()),
                Some(Said::Remove(key)) => {
                    widgets.remove(&key);
                    pictures.remove(&key);
                }
                Some(Said::Forget(key, id)) => {
                    if let Some(held) = pictures.get_mut(&key) {
                        held.remove(&id);
                    }
                }
                Some(Said::Picture(key, id, picture)) => {
                    if let Some(widget) = widgets.get_mut(&key) {
                        widget.stale = true;
                    }
                    pictures.entry(key).or_default().insert(id, picture);
                }
                Some(Said::Put(key, place, content)) => {
                    // Bars are drawn on the clock: have them seen to soon.
                    if matches!(content, Content::Bars { .. }) {
                        next = next.min(Instant::now() + FRAME);
                    }
                    match widgets.get_mut(&key) {
                        Some(widget) => {
                            if widget.place != place || widget.content != content {
                                widget.place = place;
                                widget.content = content;
                                widget.stale = true;
                            }
                        }
                        None => {
                            widgets.insert(key, Widget::new(place, content)?);
                        }
                    }
                }
            }
        }

        let ours: Vec<HWND> = widgets.values().map(|w| w.window).collect();
        // What the shell has changed is drawn at once.
        for (key, widget) in &mut widgets {
            if widget.stale && widget.failures == 0 && matches!(widget.content, Content::Scene { .. }) {
                widget.show(&[], pictures.get(key), &ours)?;
            }
        }

        let now = Instant::now();
        if now >= next {
            let bands = widgets.values().find_map(Widget::listening);
            match bands {
                Some(count) => {
                    let dt = if sound.listening() {
                        now.duration_since(heard).as_secs_f64().clamp(0.001, 0.1)
                    } else {
                        FRAME.as_secs_f64()
                    };
                    heard = now;
                    sound.bars(dt, count, &mut levels);
                }
                None => {
                    sound.close();
                    levels.clear();
                }
            }
            for (key, widget) in &mut widgets {
                widget.show(&levels, pictures.get(key), &ours)?;
            }
            // By the clock, not from now, so that the pace does not drift.
            next = if bands.is_some() { (next + FRAME).max(now + FRAME / 2) } else { now + IDLE };
        }

        let wait = next.saturating_duration_since(Instant::now());
        if !wait.is_zero() {
            let due = -((wait.as_nanos() / 100).max(1) as i64);
            SetWaitableTimer(timer, &due, 0, None, None, false)?;
            MsgWaitForMultipleObjectsEx(Some(&[timer]), 1000, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        }
    }
}

fn main() {
    // SAFETY: everything Windows is used on this one thread.
    if let Err(error) = unsafe { run() } {
        eprintln!("vaelestia-visualiser: {error}");
        std::process::exit(1);
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    const LINE: &str = "w a1 65812 10 20 430 20 430 140 10 140 420 120 32 4 9.25 4 1 #ffaabbcc 1 0.5 1 45";
    const SCENE: &str = "s b2 65812 10 20 430 20 430 140 10 140 420 120 1 0 1|c 0 0 420 120|b 1 2 3 4 5 #ffffff";

    #[test]
    fn a_line_from_the_shell_is_read() {
        let Some(Said::Put(key, place, Content::Bars { look, bands })) = parse(LINE) else {
            panic!("not read");
        };
        assert_eq!(key, "a1");
        assert_eq!(place.owner, 65812);
        assert_eq!(place.corners[2], (430.0, 140.0));
        assert_eq!((place.opacity, place.live), (0.5, true));
        assert_eq!(look.bars, 32);
        assert_eq!(look.colour, [0xaa, 0xbb, 0xcc, 0xff]);
        assert!(look.mirror && look.shadow);
        assert_eq!(bands, 45);
        assert!(matches!(parse("x a1"), Some(Said::Remove(key)) if key == "a1"));
    }

    #[test]
    fn shapes_and_pictures_are_read() {
        let Some(Said::Put(_, place, Content::Scene { shapes, shadow })) = parse(SCENE) else {
            panic!("not read");
        };
        assert_eq!((place.width, place.height, shadow), (420.0, 120.0, false));
        assert_eq!(shapes.len(), 2);
        assert!(matches!(parse("p b2 t1 3 1 AAD/"), Some(Said::Picture(_, _, p)) if p.alpha == [0, 0, 255]));
        assert!(matches!(parse("f b2 t1"), Some(Said::Forget(_, id)) if id == "t1"));
    }

    #[test]
    fn a_bad_line_is_left_alone() {
        for bad in [
            "",
            "w",
            "w a1 1 2 3",
            "hello a1",
            "p b2 t1 4 4 AAD/",
            &LINE.replace("#ffaabbcc", "red"),
            &LINE.replace(" 420 ", " inf "),
            &SCENE.replace("|b ", "|q "),
        ] {
            assert!(parse(bad).is_none(), "{bad}");
        }
    }
}
