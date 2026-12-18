#![windows_subsystem = "windows"]
mod bar;
mod calendar;
mod dock;
mod graphics;
mod hardware;
mod settings;
mod tray;
use graphics::*;
use qdock::*;
use std::{
    cell::Cell,
    path::PathBuf,
    time::{Duration, Instant},
};
use windows::{
    core::*,
    Win32::{
        Foundation::*,
        System::{LibraryLoader::*, Threading::*, WinRT::*},
        UI::{Accessibility::*, HiDpi::*, Input::KeyboardAndMouse::*, WindowsAndMessaging::*},
    },
};

fn flag(b: bool) -> f32 {
    b as u8 as f32
}
fn scale() -> f32 {
    unsafe { GetDpiForSystem() as f32 / 96. }
}
fn wheel(w: WPARAM) -> i32 {
    (w.0 >> 16) as i16 as i32
}
fn down(k: VIRTUAL_KEY) -> bool {
    unsafe { GetAsyncKeyState(k.0 as i32) < 0 }
}
fn alert(s: &str) {
    unsafe {
        MessageBoxW(None, &HSTRING::from(s), w!("qDock"), MB_ICONERROR);
    }
}
fn config(kind: &str) -> Result<PathBuf> {
    let root = std::env::var_os("LOCALAPPDATA").ok_or_else(|| Error::from(E_FAIL))?;
    Ok(PathBuf::from(root).join(format!("qDock-{kind}.txt")))
}
fn save_file(kind: &str, bytes: &[u8]) -> Result<()> {
    write_file(&config(kind)?, bytes)
}
fn write_file(path: &std::path::Path, bytes: &[u8]) -> Result<()> {
    use std::io::Write;
    let tmp = path.with_added_extension(format!("{}.tmp", std::process::id()));
    let mut file = std::fs::File::create_new(&tmp)?;
    let result = file.write_all(bytes);
    drop(file);
    if let Err(e) = result.and_then(|_| std::fs::rename(&tmp, path)) {
        let _ = std::fs::remove_file(tmp);
        return Err(e.into());
    }
    Ok(())
}
fn save(kind: &str, bytes: &[u8]) {
    if let Err(e) = save_file(kind, bytes) {
        alert(&format!("Не удалось сохранить закрепления\n{e}"))
    }
}
#[derive(Default, Copy, Clone)]
struct Spring {
    v: f32,
    speed: f32,
}
impl Spring {
    fn at(v: f32) -> Self {
        Self { v, speed: 0. }
    }
    // Exact damped oscillation. Keep the incoming velocity on a target change.
    fn elastic(&mut self, target: f32, rate: f32, dt: f32) -> bool {
        if self.v == target && self.speed == 0. {
            return false;
        }
        let x = self.v - target;
        let omega = rate * 0.84;
        let (sin, cos) = (omega * dt).sin_cos();
        let k = (self.speed + rate * x) / omega;
        let decay = (-rate * dt).exp();
        let offset = (x * cos + k * sin) * decay;
        self.v = target + offset;
        self.speed = omega * (k * cos - x * sin) * decay - rate * offset;
        if offset.abs() < 0.001 && self.speed.abs() < 0.04 {
            *self = Self::at(target);
        }
        true
    }
    fn popup(&mut self, open: bool, rate: f32, dt: f32) -> bool {
        if settings::current().flow == 1 {
            let changed = self.v != flag(open);
            *self = Self::at(flag(open));
            return changed;
        }
        if open {
            return self.elastic(1., rate, dt);
        }
        let moving = self.update(0., 25., dt);
        if self.v < 0.003 && self.speed <= 0. {
            *self = Self::default()
        }
        moving
    }
    fn update(&mut self, target: f32, rate: f32, dt: f32) -> bool {
        if self.v == target && self.speed == 0. {
            return false;
        }
        let d = self.v - target;
        let impulse = self.speed + d * rate;
        let decay = (-rate * dt).exp();
        self.v = target + (d + impulse * dt) * decay;
        self.speed = (self.speed - impulse * rate * dt) * decay;
        if (self.v - target).abs() < 0.001 && self.speed.abs() < 0.035 {
            *self = Self::at(target)
        }
        true
    }
}
#[derive(Default)]
struct Lens {
    body: [Spring; 4],
    tail: [Spring; 2],
}
impl Lens {
    fn update(&mut self, hover: Option<[f32; 2]>, mouse: [f32; 2], pressed: bool, dt: f32) -> bool {
        let prefs = settings::current();
        let dt = dt * prefs.response as f32 / 100.;
        let mut moving = false;
        if let Some(center) = hover {
            for (j, center) in center.into_iter().enumerate() {
                let target = center + (mouse[j] - center) * (prefs.attraction as f32 * 0.006);
                if self.body[2].v == 0. {
                    self.body[j] = Spring::at(target);
                    self.tail[j] = Spring::at(target)
                }
                moving |= self.body[j].elastic(target, 32., dt)
            }
        }
        for (i, t) in self.tail.iter_mut().enumerate() {
            if hover.is_none() {
                moving |= self.body[i].update(t.v, 28., dt)
            }
            moving |= t.update(self.body[i].v, 39., dt);
        }
        moving |= self.body[2].elastic(flag(hover.is_some()), 29., dt);
        moving |= self.body[3].elastic(flag(pressed), 38., dt);
        moving
    }
    fn write(&self, p: &mut Layout, x: f32, y: f32) {
        let [cx, cy, depth, press] = self.body.map(|v| v.v);
        p.lens = [
            cx,
            cy,
            depth.max(0.),
            press.max(0.) * settings::current().pressure as f32 / 60.,
        ];
        p.wake = [cx - self.tail[0].v, cy - self.tail[1].v, x - cx, y - cy];
    }
}
struct Menu(HMENU);
impl Menu {
    unsafe fn new() -> Self {
        Self(CreatePopupMenu().unwrap_or_default())
    }
    unsafe fn add(&mut self, id: usize, label: &str, flags: MENU_ITEM_FLAGS) {
        let _ = AppendMenuW(self.0, flags, id, &HSTRING::from(label.replace('&', "&&")));
    }
    unsafe fn show(self, h: HWND, p: POINT) -> usize {
        let _ = SetForegroundWindow(h);
        TrackPopupMenu(
            self.0,
            TPM_RETURNCMD | TPM_RIGHTBUTTON,
            p.x,
            p.y,
            None,
            h,
            None,
        )
        .0 as usize
    }
}
impl Drop for Menu {
    fn drop(&mut self) {
        unsafe {
            let _ = DestroyMenu(self.0);
        }
    }
}
thread_local! {
 static HIT: Cell<bar::Hit> = Cell::new(bar::Hit::default());
 static RESCAN: Cell<bool> = const { Cell::new(false) };
 static MOVING: Cell<HWND> = const { Cell::new(HWND(std::ptr::null_mut())) };
 static LOST: Cell<HWND> = const { Cell::new(HWND(std::ptr::null_mut())) };
}
unsafe extern "system" fn procedure(h: HWND, msg: u32, wp: WPARAM, lp: LPARAM) -> LRESULT {
    match msg {
        WM_MOUSEACTIVATE => LRESULT(MA_NOACTIVATE as _),
        WM_NCHITTEST if HIT.get().hwnd == h => LRESULT(
            if HIT
                .get()
                .accept(lp.0 as i16 as f32, (lp.0 >> 16) as i16 as f32)
            {
                HTCLIENT as isize
            } else {
                HTTRANSPARENT as isize
            },
        ),
        WM_CAPTURECHANGED => {
            LOST.set(h);
            LRESULT(0)
        }
        WM_DISPLAYCHANGE | WM_DPICHANGED => {
            RESCAN.set(true);
            LRESULT(0)
        }
        WM_CLOSE => {
            PostQuitMessage(0);
            LRESULT(0)
        }
        _ => DefWindowProcW(h, msg, wp, lp),
    }
}
unsafe extern "system" fn event(
    _: HWINEVENTHOOK,
    msg: u32,
    h: HWND,
    obj: i32,
    child: i32,
    _: u32,
    _: u32,
) {
    if h.is_invalid() || obj != 0 || child != 0 {
        return;
    }
    if msg == EVENT_SYSTEM_MOVESIZESTART {
        MOVING.set(h)
    }
    if !MOVING.get().is_invalid() && h != MOVING.get() && owner(h) == owner(GetShellWindow()) {
        let mut name = [0; 64];
        let n = GetClassNameW(h, &mut name);
        if String::from_utf16_lossy(&name[..n as _]) == "XamlExplorerHostIslandWindow"
            && GetWindowTextLengthW(h) == 0
        {
            let r = dock::bounds(h);
            if r.left == 0
                && r.right == screen().right
                && (0..=bar_height()).contains(&r.top)
                && (1..=screen().bottom / 3).contains(&(r.bottom - r.top))
            {
                let _ = ShowWindowAsync(h, SW_HIDE);
                return;
            }
        }
    }
    if msg == EVENT_OBJECT_LOCATIONCHANGE && h != MOVING.get() {
        return;
    }
    RESCAN.set(true);
    if h == MOVING.get() {
        if msg == EVENT_SYSTEM_MOVESIZEEND {
            MOVING.set(HWND::default())
        }
        let r = dock::bounds(h);
        let mut outer = RECT::default();
        use windows::Win32::Graphics::Gdi::*;
        if r.top < bar_height()
            && r.bottom > 0
            && !IsZoomed(h).as_bool()
            && !IsIconic(h).as_bool()
            && GetWindowLongW(h, GWL_EXSTYLE) as u32 & WS_EX_TOOLWINDOW.0 == 0
            && !(r.left <= 0 && r.right >= screen().right && r.bottom >= screen().bottom)
            && MonitorFromRect(&r, MONITOR_DEFAULTTONULL)
                == MonitorFromPoint(POINT::default(), MONITOR_DEFAULTTOPRIMARY)
            && GetWindowRect(h, &mut outer).is_ok()
        {
            let _ = SetWindowPos(
                h,
                None,
                outer.left,
                outer.top + bar_height() - r.top,
                0,
                0,
                SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS | SWP_NOOWNERZORDER,
            );
        }
    }
}
unsafe fn window(class: PCWSTR, bar: bool) -> Result<HWND> {
    let instance = HINSTANCE(GetModuleHandleW(None)?.0);
    RegisterClassW(&WNDCLASSW {
        lpfnWndProc: Some(procedure),
        hInstance: instance,
        lpszClassName: class,
        hCursor: LoadCursorW(None, if bar { IDC_HAND } else { IDC_ARROW })?,
        ..Default::default()
    });
    let style = WS_EX_LAYERED
        | WS_EX_TOOLWINDOW
        | WS_EX_TOPMOST
        | if bar {
            WS_EX_NOACTIVATE
        } else {
            WS_EX_ACCEPTFILES
        };
    let h = CreateWindowExW(
        style,
        class,
        class,
        WS_POPUP,
        0,
        0,
        1,
        1,
        None,
        None,
        Some(instance),
        None,
    )?;
    SetWindowDisplayAffinity(h, WDA_EXCLUDEFROMCAPTURE)?;
    Ok(h)
}
unsafe fn run() -> Result<()> {
    let preview = std::env::args_os().any(|a| a == "--preview");
    let test = std::env::args_os().any(|a| a == "--test");
    let _lock = CreateMutexW(None, false, LOCK)?;
    if GetLastError() == ERROR_ALREADY_EXISTS {
        return Err(ERROR_ALREADY_EXISTS.into());
    }
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)?;
    RoInitialize(RO_INIT_SINGLETHREADED)?;
    settings::load();
    let mut prefs = settings::current();
    let h = window(w!("qDock"), false)?;
    let top = window(w!("qDockTopBar"), true)?;
    let g = Glass::new()?;
    let mut dock = dock::Dock::load()?;
    let mut bar = bar::Bar::new()?;
    let mut cursor = POINT::default();
    dock.scan(preview);
    dock.draw(h, &g, cursor, 0, 0., true)?;
    bar.draw(top, &g, cursor, 0, 0., None)?;
    if test {
        return Ok(());
    }
    bar.init()?;
    let mut guard = None;
    if !preview {
        for (a, b) in [
            (EVENT_OBJECT_SHOW, EVENT_OBJECT_HIDE),
            (EVENT_OBJECT_UNCLOAKED, EVENT_OBJECT_UNCLOAKED),
            (EVENT_SYSTEM_MOVESIZESTART, EVENT_SYSTEM_MOVESIZEEND),
            (EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE),
        ] {
            if SetWinEventHook(
                a,
                b,
                None,
                Some(event),
                0,
                0,
                WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS,
            )
            .is_invalid()
            {
                return Err(Error::from_thread());
            }
        }
        let mut child =
            std::process::Command::new(std::env::current_exe()?.with_file_name("qDockGuard.exe"))
                .arg(std::process::id().to_string())
                .spawn()?;
        let start = Instant::now();
        while GetPropW(h, READY).is_invalid() {
            if child.try_wait()?.is_some() || start.elapsed() > Duration::from_secs(5) {
                return Err(Error::new(E_FAIL, "Не удалось запустить qDockGuard"));
            }
            // Answer synchronous Explorer messages while the guard reserves its AppBar.
            let _ = PeekMessageW(&mut MSG::default(), None, 0, 0, PM_NOREMOVE);
            std::thread::sleep(Duration::from_millis(10));
        }
        guard = Some(child);
    }
    let timer = CreateWaitableTimerExW(
        None,
        None,
        CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
        TIMER_ALL_ACCESS.0,
    )?;
    let start = Instant::now();
    let mut last = start;
    let mut last_scan = None;
    let mut fg = HWND::default();
    loop {
        let before = Instant::now();
        let now = start.elapsed().as_millis() as u64;
        let dt = (before - last).as_secs_f32().min(0.032);
        last = before;
        if let Some(child) = guard.as_mut() {
            if child.try_wait()?.is_some() {
                restore(h);
                return Err(Error::new(
                    E_FAIL,
                    "qDockGuard завершился. Проверьте панель задач Windows.",
                ));
            }
        }
        let mut m = MSG::default();
        while PeekMessageW(&mut m, None, 0, 0, PM_REMOVE).as_bool() {
            if m.message == WM_QUIT {
                bar.close();
                let _ = DestroyWindow(top);
                let _ = DestroyWindow(h);
                return Ok(());
            }
            if (m.hwnd == h || m.hwnd == top)
                && matches!(
                    m.message,
                    WM_MOUSEMOVE
                        | WM_MOUSEWHEEL
                        | WM_LBUTTONDOWN
                        | WM_LBUTTONUP
                        | WM_RBUTTONUP
                        | WM_MBUTTONUP
                        | WM_DROPFILES
                )
            {
                if m.hwnd == h {
                    if m.message != WM_MOUSEMOVE {
                        dock.input(h, m.message, m.wParam, m.pt, preview);
                        last_scan = None
                    }
                } else {
                    bar.input(top, m.message, m.wParam, m.pt);
                }
            } else {
                let _ = TranslateMessage(&m);
                DispatchMessageW(&m);
            }
            let lost = LOST.replace(HWND::default());
            if lost == h {
                dock.input(h, WM_CAPTURECHANGED, WPARAM(0), cursor, preview)
            }
            if lost == top {
                bar.cancel()
            }
        }
        let _ = GetCursorPos(&mut cursor);
        let interval = if RESCAN.get() { 60 } else { 1000 };
        if last_scan.is_none_or(|t| now >= t + interval) || fg != GetForegroundWindow() {
            RESCAN.set(false);
            fg = GetForegroundWindow();
            dock.scan(preview);
            last_scan = Some(now);
        }
        let next = settings::current();
        if prefs != next {
            if prefs.dock_size != next.dock_size {
                dock.layout(preview);
            }
            prefs = next;
            dock.next = 0;
            bar.next = 0;
        }
        let dt = dt * prefs.speed();
        let mut moving = dock.draw(h, &g, cursor, now, dt, false)?;
        if dock.full {
            bar.hide(top)
        } else {
            moving |= bar.draw(top, &g, cursor, now, dt, Some(dock.matte))?
        }
        let delay = if moving { 8. } else { 24. };
        let due = -((delay - before.elapsed().as_secs_f64() * 1000.).max(1.) * 10000.) as i64;
        SetWaitableTimer(timer, &due, 0, None, None, false)?;
        MsgWaitForMultipleObjects(Some(&[timer]), false, INFINITE, QS_ALLINPUT);
    }
}
fn main() {
    if let Err(e) = unsafe { run() } {
        let h = find(w!("qDock"));
        if owner(h) == std::process::id() {
            unsafe {
                let _ = DestroyWindow(h);
            }
        }
        if !std::env::args_os().any(|a| a == "--test") {
            alert(&e.to_string())
        }
        std::process::exit(1)
    }
}
