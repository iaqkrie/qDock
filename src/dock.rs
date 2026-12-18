use super::*;
use std::{
    collections::HashMap,
    ffi::OsString,
    io,
    os::windows::ffi::{OsStrExt, OsStringExt},
    path::{Path, PathBuf},
};
use windows::Win32::{
    Graphics::Dwm::*,
    System::{Com::*, Threading::*},
    UI::{Controls::Dialogs::*, Shell::*},
};

pub(super) fn path_from(buf: &[u16]) -> PathBuf {
    OsString::from_wide(&buf[..buf.iter().position(|&x| x == 0).unwrap_or(buf.len())]).into()
}
fn decode(bytes: &[u8]) -> io::Result<Vec<PathBuf>> {
    let (pairs, tail) = bytes.as_chunks::<2>();
    if !tail.is_empty() {
        return Err(io::ErrorKind::InvalidData.into());
    }
    let units: Vec<_> = pairs.iter().copied().map(u16::from_le_bytes).collect();
    if units.contains(&0) {
        return Err(io::ErrorKind::InvalidData.into());
    }
    Ok(units
        .split(|&x| x == 10 || x == 13)
        .filter(|s| !s.is_empty())
        .map(path_from)
        .collect())
}
fn encode<'a>(paths: impl Iterator<Item = &'a PathBuf>) -> Vec<u8> {
    paths
        .flat_map(|p| p.as_os_str().encode_wide().chain([10]))
        .flat_map(u16::to_le_bytes)
        .collect()
}
#[test]
fn pin_format() {
    let paths = vec![PathBuf::from(r"C:\Игры\🎮.lnk"), PathBuf::from("a.exe")];
    assert_eq!(decode(&encode(paths.iter())).unwrap(), paths);
    assert_eq!(encode([&PathBuf::from("a")].into_iter()), [97, 0, 10, 0]);
    assert!(decode(&[97]).is_err());
}
unsafe fn resolve(path: &Path) -> Result<PathBuf> {
    let link: IShellLinkW = CoCreateInstance(&ShellLink, None, CLSCTX_INPROC_SERVER)?;
    let file: IPersistFile = link.cast()?;
    file.Load(&HSTRING::from(path), STGM_READ)?;
    let mut buf = vec![0; 32768];
    link.GetPath(&mut buf, std::ptr::null_mut(), 0)?;
    Ok(path_from(&buf))
}
struct App {
    path: PathBuf,
    exe: PathBuf,
    id: u64,
    icon: Vec<u32>,
    windows: Vec<HWND>,
    zoom: Spring,
}
impl App {
    unsafe fn new(path: PathBuf, exe: PathBuf) -> Self {
        use std::sync::atomic::{AtomicU64, Ordering};
        static NEXT: AtomicU64 = AtomicU64::new(1);
        let factory: Result<IShellItemImageFactory> =
            SHCreateItemFromParsingName(&HSTRING::from(path.as_path()), None);
        let bitmap = factory
            .and_then(|f| f.GetImage(SIZE { cx: 256, cy: 256 }, SIIGBF_ICONONLY))
            .unwrap_or_default();
        Self {
            path,
            exe,
            id: NEXT.fetch_add(1, Ordering::Relaxed),
            icon: icon_pixels(bitmap),
            windows: vec![],
            zoom: Spring::default(),
        }
    }
    unsafe fn launch(&self, h: HWND) {
        if ShellExecuteW(
            Some(h),
            w!("open"),
            &HSTRING::from(self.path.as_path()),
            None,
            None,
            SW_SHOWNORMAL,
        )
        .0 as usize
            <= 32
        {
            alert("Не удалось запустить приложение")
        }
    }
    unsafe fn activate(&self, h: HWND, p: POINT) {
        let target = match self.windows.as_slice() {
            [] => return self.launch(h),
            [one] if *one == GetForegroundWindow() => {
                let _ = ShowWindowAsync(*one, SW_MINIMIZE);
                return;
            }
            [one] => *one,
            list => {
                let mut menu = Menu::new();
                for (i, &item) in list.iter().enumerate() {
                    let mut title = [0; 160];
                    let n = GetWindowTextW(item, &mut title);
                    menu.add(
                        i + 1,
                        &String::from_utf16_lossy(&title[..n as usize]),
                        MF_STRING,
                    );
                }
                let Some(&wnd) = list.get(menu.show(h, p).wrapping_sub(1)) else {
                    return;
                };
                wnd
            }
        };
        if IsIconic(target).as_bool() {
            let _ = ShowWindowAsync(target, SW_RESTORE);
        }
        let _ = SetForegroundWindow(target);
    }
}
fn intersects(a: RECT, b: RECT) -> bool {
    a.right > a.left
        && a.bottom > a.top
        && a.left < b.right
        && a.right > b.left
        && a.top < b.bottom
        && a.bottom > b.top
}
fn covers(r: RECT, s: RECT) -> bool {
    r.left <= 0 && r.top <= 0 && r.right >= s.right && r.bottom >= s.bottom
}
pub unsafe fn bounds(h: HWND) -> RECT {
    let mut r = RECT::default();
    if DwmGetWindowAttribute(
        h,
        DWMWA_EXTENDED_FRAME_BOUNDS,
        (&mut r as *mut RECT).cast(),
        size_of::<RECT>() as _,
    )
    .is_err()
    {
        let _ = GetWindowRect(h, &mut r);
    }
    r
}
fn touches_bar(r: RECT, screen: RECT, edge: i32) -> bool {
    intersects(r, screen) && r.top <= edge && r.bottom >= edge
}
#[test]
fn material_requires_contact() {
    let screen = rect(0, 0, 1920, 1080);
    assert!(touches_bar(rect(0, 28, 1920, 1080), screen, 28));
    assert!(touches_bar(rect(200, 20, 850, 400), screen, 35));
    assert!(!touches_bar(rect(300, 29, 970, 750), screen, 28));
    assert!(!touches_bar(rect(300, 120, 970, 750), screen, 28));
    assert!(!touches_bar(rect(1920, 28, 2600, 900), screen, 28));
    assert!(!touches_bar(rect(0, -800, 500, 12), screen, 28));
}
#[test]
fn primary_only() {
    let s = rect(0, 0, 1920, 1080);
    assert!(!intersects(rect(1920, 0, 2200, 400), s));
    assert!(intersects(rect(300, 300, 600, 700), s));
    assert!(!covers(rect(0, 28, 1920, 1080), s));
    assert!(covers(s, s));
}
#[derive(Default)]
pub struct Dock {
    apps: Vec<App>,
    pinned: usize,
    first: usize,
    drag: Option<usize>,
    atlas: Atlas,
    frame: Option<Frame>,
    slide: Spring,
    zone: RECT,
    pos: POINT,
    slots: usize,
    pitch: i32,
    scale: f32,
    blocked: bool,
    edge: Option<u64>,
    leave: u64,
    revealed: bool,
    pub matte: bool,
    pub full: bool,
    pub(super) next: u64,
    previous: POINT,
    cache: HashMap<u32, PathBuf>,
    windows: Vec<RECT>,
}
unsafe fn process_path(pid: u32) -> Option<PathBuf> {
    let process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, false, pid).ok()?;
    let mut path = vec![0; 32768];
    let mut n = path.len() as u32;
    let ok = QueryFullProcessImageNameW(
        process,
        Default::default(),
        PWSTR(path.as_mut_ptr()),
        &mut n,
    );
    let _ = CloseHandle(process);
    ok.ok().map(|_| path_from(&path[..n as usize]))
}
unsafe extern "system" fn inspect(h: HWND, data: LPARAM) -> BOOL {
    let dock = &mut *(data.0 as *mut Dock);
    if !IsWindowVisible(h).as_bool()
        || h == GetShellWindow()
        || GetWindowLongW(h, GWL_EXSTYLE) as u32 & WS_EX_TOOLWINDOW.0 != 0
    {
        return TRUE;
    }
    let mut name = [0; 128];
    let n = GetClassNameW(h, &mut name);
    if n == 0 {
        return TRUE;
    }
    let name = String::from_utf16_lossy(&name[..n as _]);
    if matches!(
        name.as_str(),
        "WorkerW" | "Progman" | "#32768" | "XamlExplorerHostIslandWindow"
    ) || name.starts_with("Shell_")
    {
        return TRUE;
    }
    let mut cloaked = 0u32;
    let _ = DwmGetWindowAttribute(h, DWMWA_CLOAKED, (&mut cloaked as *mut u32).cast(), 4);
    if cloaked != 0 {
        return TRUE;
    }
    let app = GetWindowTextLengthW(h) > 0 && GetWindow(h, GW_OWNER).is_err();
    if !IsIconic(h).as_bool() {
        let r = bounds(h);
        let s = screen();
        if covers(r, s) && h == GetForegroundWindow() {
            dock.full = true
        }
        let framed = GetWindowLongW(h, GWL_STYLE) as u32 & (WS_CAPTION | WS_THICKFRAME).0 != 0;
        if (app || framed) && touches_bar(r, s, bar_height()) {
            dock.matte = true
        }
        dock.windows.push(r);
    }
    if !app {
        return TRUE;
    }
    let pid = owner(h);
    if let std::collections::hash_map::Entry::Vacant(slot) = dock.cache.entry(pid) {
        let Some(path) = process_path(pid) else {
            return TRUE;
        };
        slot.insert(path);
    }
    let path = &dock.cache[&pid];
    if let Some(item) = dock
        .apps
        .iter_mut()
        .find(|a| a.exe == *path || a.exe.as_os_str().eq_ignore_ascii_case(path.as_os_str()))
    {
        item.windows.push(h)
    } else {
        let mut a = App::new(path.clone(), path.clone());
        a.windows.push(h);
        dock.apps.push(a)
    }
    TRUE
}
impl Dock {
    pub unsafe fn load() -> Result<Self> {
        let mut dock = Self::default();
        let paths = match std::fs::read(config("pins")?) {
            Ok(bytes) => decode(&bytes)?,
            Err(e) if e.kind() == io::ErrorKind::NotFound => vec![PathBuf::from(
                std::env::var_os("WINDIR").unwrap_or_else(|| "C:\\Windows".into()),
            )
            .join("explorer.exe")],
            Err(e) => return Err(e.into()),
        };
        for path in paths {
            dock.pin(path);
        }
        Ok(dock)
    }
    unsafe fn pin(&mut self, path: PathBuf) -> bool {
        let ext = path.extension().unwrap_or_default();
        let exe = if ext.eq_ignore_ascii_case("lnk") {
            resolve(&path)
                .ok()
                .filter(|x| !x.as_os_str().is_empty())
                .unwrap_or_else(|| path.clone())
        } else if ext.eq_ignore_ascii_case("exe") {
            path.clone()
        } else {
            return false;
        };
        let existing = self
            .apps
            .iter()
            .position(|a| a.exe.as_os_str().eq_ignore_ascii_case(exe.as_os_str()));
        if existing.is_some_and(|i| i < self.pinned) {
            return false;
        }
        let mut new = App::new(path, exe);
        if let Some(i) = existing {
            new.windows = self.apps.remove(i).windows;
        }
        self.apps.insert(self.pinned, new);
        self.pinned += 1;
        true
    }
    fn save(&self) {
        save(
            "pins",
            &encode(self.apps[..self.pinned].iter().map(|a| &a.path)),
        )
    }
    pub unsafe fn scan(&mut self, preview: bool) {
        if self.drag.is_some() {
            return;
        }
        self.matte = false;
        self.full = false;
        self.windows.clear();
        self.cache.clear();
        for a in &mut self.apps {
            a.windows.clear()
        }
        if EnumWindows(Some(inspect), LPARAM(self as *mut _ as _)).is_err() {
            return;
        }
        let mut i = 0;
        self.apps.retain(|a| {
            i += 1;
            i <= self.pinned || !a.windows.is_empty()
        });
        self.layout(preview);
    }
    pub(super) fn layout(&mut self, preview: bool) {
        let s = screen();
        self.scale = scale() * settings::current().dock_size as f32 / 100.;
        let px = |n: f32| (n * self.scale).round() as i32;
        self.pitch = px(60.);
        self.slots = self
            .apps
            .len()
            .min(((s.right - px(44.)) / self.pitch).clamp(1, 128) as usize);
        self.first = self.first.min(self.apps.len() - self.slots);
        let w = self.pitch * self.slots.max(1) as i32 + px(44.);
        let x = (s.right - w) / 2;
        let y = s.bottom - px(96.) - px(if preview { 60. } else { 2. });
        self.pos = POINT { x, y };
        self.zone = rect(x + px(10.), y + px(10.), x + w - px(10.), y + px(86.));
        self.blocked = self.windows.iter().any(|r| intersects(*r, self.zone));
    }
    fn hit(&self, p: POINT) -> Option<usize> {
        let x = p.x - self.pos.x - (22. * self.scale).round() as i32;
        let y = p.y - (self.slide.v * self.scale).round() as i32;
        if x < 0
            || y < self.zone.top
            || y >= self.zone.bottom
            || x >= self.pitch * self.slots as i32
        {
            return None;
        }
        Some(self.first + (x / self.pitch) as usize)
    }
    unsafe fn add(&mut self, h: HWND) -> bool {
        let mut buf = vec![0; 32768];
        let mut file = OPENFILENAMEW {
            lStructSize: size_of::<OPENFILENAMEW>() as _,
            hwndOwner: h,
            lpstrFilter: w!("Приложения\0*.exe;*.lnk\0"),
            lpstrFile: PWSTR(buf.as_mut_ptr()),
            nMaxFile: buf.len() as _,
            Flags: OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR | OFN_NODEREFERENCELINKS,
            ..Default::default()
        };
        GetOpenFileNameW(&mut file).as_bool() && self.pin(path_from(&buf))
    }
    pub unsafe fn input(&mut self, h: HWND, msg: u32, wp: WPARAM, p: POINT, preview: bool) {
        let idx = self.hit(p);
        let mut changed = false;
        match msg {
            WM_MOUSEWHEEL => {
                self.first = self
                    .first
                    .saturating_add_signed(-wheel(wp).signum() as isize);
                self.layout(preview);
            }
            WM_DROPFILES => {
                let drop = HDROP(wp.0 as _);
                for i in 0..DragQueryFileW(drop, u32::MAX, None) {
                    let mut buf = vec![0; DragQueryFileW(drop, i, None) as usize + 1];
                    if DragQueryFileW(drop, i, Some(&mut buf)) > 0 {
                        changed |= self.pin(path_from(&buf))
                    }
                }
                DragFinish(drop);
            }
            WM_LBUTTONDOWN => {
                self.drag = idx;
                SetCapture(h);
            }
            WM_CAPTURECHANGED => self.drag = None,
            WM_LBUTTONUP => {
                let from = self.drag.take();
                let _ = ReleaseCapture();
                if self.apps.is_empty() {
                    changed = self.add(h)
                } else if let (Some(a), Some(b)) = (from, idx) {
                    if a == b {
                        self.apps[b].activate(h, p)
                    } else if a < self.pinned && b < self.pinned {
                        let app = self.apps.remove(a);
                        self.apps.insert(b, app);
                        changed = true
                    }
                }
            }
            WM_MBUTTONUP => {
                if let Some(i) = idx {
                    self.apps[i].launch(h)
                }
            }
            WM_RBUTTONUP => {
                let mut menu = Menu::new();
                if let Some(i) = idx {
                    menu.add(1, "Запустить", MF_STRING);
                    menu.add(
                        2,
                        if i < self.pinned {
                            "Открепить"
                        } else {
                            "Закрепить"
                        },
                        MF_STRING,
                    );
                    menu.add(0, "", MF_SEPARATOR);
                }
                menu.add(3, "Добавить приложение…", MF_STRING);
                menu.add(5, "Настройки qDock…", MF_STRING);
                menu.add(4, "Выйти из qDock", MF_STRING);
                match (menu.show(h, p), idx) {
                    (1, Some(i)) => self.apps[i].launch(h),
                    (2, Some(i)) => {
                        let a = self.apps.remove(i);
                        if i < self.pinned {
                            self.pinned -= 1;
                            self.apps.insert(self.pinned, a)
                        } else {
                            self.apps.insert(self.pinned, a);
                            self.pinned += 1
                        }
                        changed = true
                    }
                    (3, _) => changed = self.add(h),
                    (5, _) => settings::show(),
                    (4, _) => PostQuitMessage(0),
                    _ => {}
                }
            }
            _ => {}
        }
        if changed {
            self.save();
            self.layout(preview)
        }
        self.next = 0;
    }
    pub unsafe fn draw(
        &mut self,
        h: HWND,
        g: &Glass,
        p: POINT,
        now: u64,
        dt: f32,
        initial: bool,
    ) -> Result<bool> {
        if self.full && !initial {
            let _ = ShowWindow(h, SW_HIDE);
            self.slide = Spring::at(98.);
            self.revealed = false;
            self.edge = None;
            return Ok(false);
        }
        let prefs = settings::current();
        let bottom = screen().bottom;
        let over = (self.zone.left..self.zone.right).contains(&p.x);
        if over && p.y == bottom - 1 {
            if now - *self.edge.get_or_insert(now) >= prefs.reveal as u64 {
                self.revealed = true
            }
        } else {
            self.edge = None
        }
        if over && (self.zone.top..bottom).contains(&p.y) {
            self.leave = now + 350
        }
        if now > self.leave || !self.blocked {
            self.revealed = false
        }
        let hide = prefs.hide == 0 && self.blocked && !self.revealed && self.drag.is_none();
        let sliding = self.slide.update(if hide { 98. } else { 0. }, 30., dt);
        if hide && self.slide.v >= 97.9 && !initial {
            if IsWindowVisible(h).as_bool() {
                let _ = ShowWindow(h, SW_HIDE);
            }
            return Ok(self.edge.is_some());
        }
        let hover = if hide { None } else { self.hit(p) };
        let mut moving = sliding;
        for (i, a) in self.apps.iter_mut().enumerate() {
            moving |= a.zoom.update(flag(hover == Some(i)), 38., dt)
        }
        let fresh = initial || sliding || now >= self.next || !IsWindowVisible(h).as_bool();
        let light = p != self.previous && p.y.max(self.previous.y) > self.zone.top - 120;
        self.previous = p;
        if !moving && !fresh && !light {
            return Ok(false);
        }
        if fresh {
            self.next = now + if moving || self.blocked { 33 } else { 250 }
        }
        let mut params = Layout {
            width: (self.slots.max(1) as i32 * self.pitch) as f32 + (44. * self.scale).round(),
            height: (96. * self.scale).round(),
            scale: self.scale,
            slide: self.slide.v,
            pointer: [(p.x - self.pos.x) as f32, (p.y - self.pos.y) as f32],
            pitch: self.pitch as _,
            count: self.slots as _,
            appearance: prefs.appearance(0.),
            glass: prefs.style(prefs.dock_style),
            accent: settings::color(prefs.dock_accent),
            ..Default::default()
        };
        self.atlas.update(
            g,
            &mut params,
            self.apps[self.first..][..self.slots].iter().map(|a| {
                (
                    a.id,
                    a.icon.as_slice(),
                    a.zoom.v,
                    if a.windows.is_empty() || prefs.marker == 2 {
                        0.
                    } else {
                        1. + prefs.marker as f32
                    },
                )
            }),
        )?;
        let frame = g.prepare(&mut self.frame, &mut params, self.pos, fresh)?;
        let dib = g.draw(frame, &params, Some(&self.atlas))?;
        if !initial {
            dib.present(h, self.pos)?
        }
        Ok(moving || light)
    }
}
