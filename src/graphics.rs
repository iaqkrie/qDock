use qdock::rect;
use std::{ptr, slice};
use windows::{
    core::*,
    Win32::{
        Foundation::*,
        Graphics::{
            Direct2D::{Common::*, *},
            Direct3D::{Fxc::*, *},
            Direct3D11::*,
            DirectWrite::*,
            Dxgi::Common::*,
            Gdi::*,
        },
        UI::WindowsAndMessaging::*,
    },
};
#[repr(C)]
pub struct Layout {
    pub width: f32,
    pub height: f32,
    pub scale: f32,
    pub slide: f32,
    pub pointer: [f32; 2],
    pub pitch: f32,
    pub count: u32,
    pub bar: f32,
    pub matte: f32,
    pub open: f32,
    pub hot: f32,
    pub light: f32,
    pub hovered: f32,
    pub pressed: f32,
    pub mic: f32,
    pub sound: f32,
    pub brightness: f32,
    pub sound_drag: f32,
    pub brightness_drag: f32,
    pub sound_stretch: f32,
    pub brightness_stretch: f32,
    pub mic_press: f32,
    pub muted: f32,
    pub wifi: f32,
    pub bluetooth: f32,
    pub mic_ok: f32,
    pub audio_ok: f32,
    pub tray: f32,
    pub center: f32,
    pub tray_height: f32,
    pub anchor: f32,
    pub calendar: f32,
    pub clock_hot: f32,
    pub mic_motion: f32,
    pub track_width: f32,
    pub panel: [f32; 4], // popup origin and XY scale in logical pixels
    pub lens: [f32; 4],  // local center, depth and pressure
    pub wake: [f32; 4],  // trailing displacement and pointer relative to lens
    pub items: [[f32; 4]; 128],
    pub origins: [[f32; 4]; 128],
}
impl Default for Layout {
    fn default() -> Self {
        unsafe { std::mem::zeroed() }
    }
}
const _: () = assert!(size_of::<Layout>() == 4288);
pub struct Dib {
    dc: HDC,
    image: HBITMAP,
    old: HGDIOBJ,
    data: *mut u32,
    pub w: i32,
    pub h: i32,
}
fn info(w: i32, h: i32) -> BITMAPINFO {
    BITMAPINFO {
        bmiHeader: BITMAPINFOHEADER {
            biSize: size_of::<BITMAPINFOHEADER>() as _,
            biWidth: w,
            biHeight: -h,
            biPlanes: 1,
            biBitCount: 32,
            ..Default::default()
        },
        ..Default::default()
    }
}
impl Dib {
    unsafe fn new(w: i32, h: i32) -> Result<Self> {
        if !(1..=32768).contains(&w) || !(1..=8192).contains(&h) {
            return Err(E_INVALIDARG.into());
        }
        let mut data = ptr::null_mut();
        let image = CreateDIBSection(None, &info(w, h), DIB_RGB_COLORS, &mut data, None, 0)?;
        let dc = CreateCompatibleDC(None);
        let old = SelectObject(dc, image.into());
        let result = Self {
            dc,
            image,
            old,
            data: data.cast(),
            w,
            h,
        };
        if old.is_invalid() {
            return Err(Error::from_thread());
        }
        Ok(result)
    }
    pub fn pixels(&mut self) -> &mut [u32] {
        unsafe { slice::from_raw_parts_mut(self.data, (self.w * self.h) as usize) }
    }
    unsafe fn capture(&mut self, p: POINT) -> Result<()> {
        let dc = GetDC(None);
        let ok = BitBlt(
            self.dc,
            0,
            0,
            self.w,
            self.h,
            Some(dc),
            p.x,
            p.y,
            SRCCOPY | CAPTUREBLT,
        );
        let _ = GdiFlush();
        ReleaseDC(None, dc);
        ok
    }
    pub unsafe fn present(&self, hwnd: HWND, p: POINT) -> Result<()> {
        let blend = BLENDFUNCTION {
            SourceConstantAlpha: 255,
            AlphaFormat: AC_SRC_ALPHA as _,
            ..Default::default()
        };
        UpdateLayeredWindow(
            hwnd,
            None,
            Some(&p),
            Some(&SIZE {
                cx: self.w,
                cy: self.h,
            }),
            Some(self.dc),
            Some(&POINT::default()),
            COLORREF(0),
            Some(&blend),
            ULW_ALPHA,
        )?;
        if !IsWindowVisible(hwnd).as_bool() {
            SetWindowPos(
                hwnd,
                Some(HWND_TOPMOST),
                0,
                0,
                0,
                0,
                SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_NOMOVE | SWP_NOSIZE,
            )?
        }
        Ok(())
    }
}
impl Drop for Dib {
    fn drop(&mut self) {
        unsafe {
            SelectObject(self.dc, self.old);
            let _ = DeleteObject(self.image.into());
            let _ = DeleteDC(self.dc);
        }
    }
}
pub unsafe fn icon_pixels(icon: HBITMAP) -> Vec<u32> {
    let mut bitmap = BITMAP::default();
    let mut pixels = vec![0u32; 256 * 256];
    if !icon.is_invalid()
        && GetObjectW(
            icon.into(),
            size_of::<BITMAP>() as _,
            Some((&mut bitmap as *mut BITMAP).cast()),
        ) != 0
    {
        let n = bitmap.bmWidth;
        if n == bitmap.bmHeight && (1..=256).contains(&n) {
            let dc = GetDC(None);
            GetDIBits(
                dc,
                icon,
                0,
                n as _,
                Some(pixels.as_mut_ptr().cast()),
                &mut info(n, n),
                DIB_RGB_COLORS,
            );
            ReleaseDC(None, dc);
            let n = n as usize;
            if n < 256 {
                for y in (0..256).rev() {
                    for x in (0..256).rev() {
                        pixels[y * 256 + x] = pixels[(y * n / 256) * n + x * n / 256]
                    }
                }
            }
        }
    }
    if !icon.is_invalid() {
        let _ = DeleteObject(icon.into());
    }
    if !pixels.iter().any(|c| c >> 24 > 5) {
        if let (Ok(mut dib), Ok(default)) = (Dib::new(256, 256), LoadIconW(None, IDI_APPLICATION)) {
            dib.pixels().fill(0);
            let _ = DrawIconEx(dib.dc, 0, 0, default, 256, 256, 0, None, DI_NORMAL);
            let _ = GdiFlush();
            pixels.copy_from_slice(dib.pixels());
        }
    }
    pixels
}
struct Texture {
    input: ID3D11Texture2D,
    source: ID3D11ShaderResourceView,
}
pub struct Glass {
    device: ID3D11Device,
    ctx: ID3D11DeviceContext,
    effect: ID3D11ComputeShader,
    params: ID3D11Buffer,
    sampler: ID3D11SamplerState,
}
pub struct Frame {
    dib: Dib,
    desktop: Texture,
    popup: Option<(Dib, Texture)>,
    output: ID3D11Buffer,
    stage: ID3D11Buffer,
    target: ID3D11UnorderedAccessView,
}
#[derive(Default)]
pub struct Atlas {
    texture: Option<Texture>,
    loaded: Vec<(u64, [f32; 3])>,
}
impl Atlas {
    pub unsafe fn update<'a>(
        &mut self,
        g: &Glass,
        p: &mut Layout,
        icons: impl Iterator<Item = (u64, &'a [u32], f32, bool)>,
    ) -> Result<()> {
        if self.loaded.len() < p.count as usize {
            let layers = p.count.next_multiple_of(8);
            self.texture = Some(g.texture(256, 256, layers, true)?);
            self.loaded = vec![(0, [0.; 3]); layers as _];
        }
        let Some(t) = &self.texture else {
            return Ok(());
        };
        let mut dirty = false;
        for (i, (id, buf, zoom, running)) in icons.enumerate() {
            let (serial, crop) = &mut self.loaded[i];
            if *serial != id {
                assert_eq!(buf.len(), 65536);
                let (mut l, mut r, mut top, mut b) = (256i32, 0i32, 256i32, 0i32);
                for (j, &color) in buf.iter().enumerate() {
                    if color >> 24 >= 6 {
                        let (x, y) = (j as i32 % 256, j as i32 / 256);
                        l = l.min(x);
                        r = r.max(x + 1);
                        top = top.min(y);
                        b = b.max(y + 1);
                    }
                }
                let n = (r - l).max(b - top);
                *crop = if (1..167).contains(&n) {
                    [
                        ((l + r - n) / 2).clamp(0, 256 - n) as f32 / 256.,
                        ((top + b - n) / 2).clamp(0, 256 - n) as f32 / 256.,
                        n as f32 / 256.,
                    ]
                } else {
                    [0., 0., 1.]
                };
                g.ctx
                    .UpdateSubresource(&t.input, i as u32 * 9, None, buf.as_ptr().cast(), 1024, 0);
                *serial = id;
                dirty = true;
            }
            p.items[i] = [zoom, running as u8 as f32, crop[2], crop[2]];
            p.origins[i] = [crop[0], crop[1], 0., 0.];
        }
        if dirty {
            g.ctx.GenerateMips(&t.source)
        }
        Ok(())
    }
}
const SHADER: &[u8] = include_bytes!("../shaders/material.hlsl");
unsafe fn compile() -> Result<ID3DBlob> {
    let (mut code, mut errors) = (None, None);
    if let Err(e) = D3DCompile(
        SHADER.as_ptr().cast(),
        SHADER.len(),
        None,
        None,
        None,
        s!("main"),
        s!("cs_5_0"),
        0,
        0,
        &mut code,
        Some(&mut errors),
    ) {
        if let Some(msg) = errors {
            let bytes = slice::from_raw_parts(msg.GetBufferPointer().cast(), msg.GetBufferSize());
            return Err(Error::new(e.code(), String::from_utf8_lossy(bytes)));
        }
        return Err(e);
    }
    Ok(code.unwrap())
}
impl Glass {
    pub unsafe fn new() -> Result<Self> {
        Self::with_driver(D3D_DRIVER_TYPE_HARDWARE)
    }
    unsafe fn with_driver(driver: D3D_DRIVER_TYPE) -> Result<Self> {
        let (mut device, mut ctx) = (None, None);
        D3D11CreateDevice(
            None,
            driver,
            HMODULE::default(),
            Default::default(),
            Some(&[D3D_FEATURE_LEVEL_11_0]),
            D3D11_SDK_VERSION,
            Some(&mut device),
            None,
            Some(&mut ctx),
        )?;
        let device = device.unwrap();
        let code = compile()?;
        let (mut effect, mut sampler) = (None, None);
        device.CreateComputeShader(
            slice::from_raw_parts(code.GetBufferPointer().cast(), code.GetBufferSize()),
            None,
            Some(&mut effect),
        )?;
        device.CreateSamplerState(
            &D3D11_SAMPLER_DESC {
                Filter: D3D11_FILTER_MIN_MAG_MIP_LINEAR,
                AddressU: D3D11_TEXTURE_ADDRESS_CLAMP,
                AddressV: D3D11_TEXTURE_ADDRESS_CLAMP,
                AddressW: D3D11_TEXTURE_ADDRESS_CLAMP,
                MaxLOD: f32::MAX,
                ..Default::default()
            },
            Some(&mut sampler),
        )?;
        let params = Self::buffer(
            &device,
            D3D11_BUFFER_DESC {
                ByteWidth: size_of::<Layout>() as _,
                BindFlags: D3D11_BIND_CONSTANT_BUFFER.0 as _,
                ..Default::default()
            },
        )?;
        Ok(Self {
            device,
            ctx: ctx.unwrap(),
            effect: effect.unwrap(),
            params,
            sampler: sampler.unwrap(),
        })
    }
    unsafe fn buffer(device: &ID3D11Device, desc: D3D11_BUFFER_DESC) -> Result<ID3D11Buffer> {
        let mut buf = None;
        device.CreateBuffer(&desc, None, Some(&mut buf))?;
        Ok(buf.unwrap())
    }
    unsafe fn texture(&self, w: u32, h: u32, layers: u32, mips: bool) -> Result<Texture> {
        let mut desc = D3D11_TEXTURE2D_DESC {
            Width: w,
            Height: h,
            MipLevels: 1,
            ArraySize: layers,
            Format: DXGI_FORMAT_B8G8R8A8_UNORM,
            SampleDesc: DXGI_SAMPLE_DESC {
                Count: 1,
                Quality: 0,
            },
            BindFlags: D3D11_BIND_SHADER_RESOURCE.0 as _,
            ..Default::default()
        };
        if mips {
            desc.MipLevels = 0;
            desc.BindFlags |= D3D11_BIND_RENDER_TARGET.0 as u32;
            desc.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS.0 as _;
        }
        let (mut input, mut source) = (None, None);
        self.device.CreateTexture2D(&desc, None, Some(&mut input))?;
        let input = input.unwrap();
        self.device
            .CreateShaderResourceView(&input, None, Some(&mut source))?;
        Ok(Texture {
            input,
            source: source.unwrap(),
        })
    }
    unsafe fn frame(&self, w: u32, h: u32, bar: bool) -> Result<Frame> {
        let dib = Dib::new(w as _, h as _)?;
        let desktop = self.texture(w, h, 1, bar)?;
        let output = Self::buffer(
            &self.device,
            D3D11_BUFFER_DESC {
                ByteWidth: w * h * 4,
                BindFlags: D3D11_BIND_UNORDERED_ACCESS.0 as _,
                MiscFlags: D3D11_RESOURCE_MISC_BUFFER_STRUCTURED.0 as _,
                StructureByteStride: 4,
                ..Default::default()
            },
        )?;
        let stage = Self::buffer(
            &self.device,
            D3D11_BUFFER_DESC {
                ByteWidth: w * h * 4,
                Usage: D3D11_USAGE_STAGING,
                CPUAccessFlags: D3D11_CPU_ACCESS_READ.0 as _,
                ..Default::default()
            },
        )?;
        let mut target = None;
        self.device
            .CreateUnorderedAccessView(&output, None, Some(&mut target))?;
        Ok(Frame {
            dib,
            desktop,
            popup: None,
            output,
            stage,
            target: target.unwrap(),
        })
    }
    pub unsafe fn prepare<'a>(
        &self,
        frame: &'a mut Option<Frame>,
        p: &mut Layout,
        origin: POINT,
        fresh: bool,
    ) -> Result<&'a mut Frame> {
        let (w, h) = (p.width as u32, p.height as u32);
        let resize = frame
            .as_ref()
            .is_none_or(|f| f.dib.w != w as i32 || f.dib.h != h as i32);
        if resize {
            *frame = Some(self.frame(w, h, p.bar > 0.)?)
        }
        let f = frame.as_mut().unwrap();
        let c = &self.ctx;
        if fresh || resize {
            f.dib.capture(origin)?;
            c.UpdateSubresource(&f.desktop.input, 0, None, f.dib.data.cast(), w * 4, 0);
            if p.bar > 0. {
                c.GenerateMips(&f.desktop.source);
                if p.tray > 0. || p.open > 0. {
                    let left = if p.tray > 0. {
                        p.center - 132.
                    } else if p.calendar > 0. {
                        p.width / p.scale * 0.5 - 160.
                    } else {
                        p.width / p.scale - 330.
                    };
                    let light = tone(
                        &mut f.dib,
                        p.scale,
                        left,
                        36.,
                        if p.tray > 0. { 264. } else { 320. },
                        if p.tray > 0. { p.tray_height } else { 324. },
                    );
                    p.light = if light > if p.light > 0. { 122. } else { 146. } {
                        1.
                    } else {
                        0.
                    };
                }
            }
        }
        Ok(f)
    }

    pub unsafe fn popup(
        &self,
        f: &mut Frame,
        ui: &mut Ui,
        p: &Layout,
        paint: impl FnOnce(&Ui),
    ) -> Result<()> {
        // Supersample small labels and icons seen through the moving lens.
        let s = if p.tray > 0. || p.calendar > 0. {
            p.scale.max(2.)
        } else {
            p.scale
        };
        let (w, h) = if p.tray > 0. {
            (264., 224.)
        } else {
            (320., 324.)
        };
        let (w, h) = ((w * s).ceil() as i32, (h * s).ceil() as i32);
        if f.popup.as_ref().is_none_or(|(d, _)| d.w != w || d.h != h) {
            f.popup = Some((Dib::new(w, h)?, self.texture(w as _, h as _, 1, true)?));
        }
        let (d, tex) = f.popup.as_ref().unwrap();
        ui.bind(d, s)?;
        paint(ui);
        ui.canvas.EndDraw(None, None)?;
        let _ = GdiFlush();
        self.ctx
            .UpdateSubresource(&tex.input, 0, None, d.data.cast(), w as u32 * 4, 0);
        self.ctx.GenerateMips(&tex.source);
        Ok(())
    }

    pub unsafe fn draw<'a>(
        &self,
        f: &'a mut Frame,
        p: &Layout,
        atlas: Option<&Atlas>,
    ) -> Result<&'a mut Dib> {
        let (w, h) = (f.dib.w as u32, f.dib.h as u32);
        let c = &self.ctx;
        c.UpdateSubresource(&self.params, 0, None, (p as *const Layout).cast(), 0, 0);
        c.CSSetShader(&self.effect, None);
        c.CSSetConstantBuffers(0, Some(&[Some(self.params.clone())]));
        c.CSSetShaderResources(
            0,
            Some(&[
                Some(f.desktop.source.clone()),
                atlas
                    .and_then(|a| a.texture.as_ref())
                    .map(|t| t.source.clone()),
                f.popup.as_ref().map(|(_, tex)| tex.source.clone()),
            ]),
        );
        c.CSSetSamplers(0, Some(&[Some(self.sampler.clone())]));
        c.CSSetUnorderedAccessViews(0, 1, Some(&Some(f.target.clone())), None);
        c.Dispatch(w.div_ceil(8), h.div_ceil(8), 1);
        c.CopyResource(&f.stage, &f.output);
        let mut mapped = D3D11_MAPPED_SUBRESOURCE::default();
        c.Map(&f.stage, 0, D3D11_MAP_READ, 0, Some(&mut mapped))?;
        ptr::copy_nonoverlapping(mapped.pData.cast::<u32>(), f.dib.data, (w * h) as usize);
        c.Unmap(&f.stage, 0);
        Ok(&mut f.dib)
    }
}
pub fn tone(d: &mut Dib, s: f32, x: f32, y: f32, w: f32, h: f32) -> f32 {
    let mut sum = 0.;
    let mut n = 0;
    let (width, height) = (d.w, d.h);
    let pixels = d.pixels();
    let step = if h > 30. { 16 } else { 2 };
    for j in (0..h as i32).step_by(step) {
        for i in (0..w as i32).step_by(step) {
            let (a, b) = (((x + i as f32) * s) as i32, ((y + j as f32) * s) as i32);
            if (0..width).contains(&a) && (0..height).contains(&b) {
                let c = pixels[(b * width + a) as usize];
                sum += 0.2126 * ((c >> 16) & 255) as f32
                    + 0.7152 * ((c >> 8) & 255) as f32
                    + 0.0722 * (c & 255) as f32;
                n += 1;
            }
        }
    }
    sum / n.max(1) as f32
}

pub struct Ui {
    pub canvas: ID2D1DCRenderTarget,
    brush: ID2D1SolidColorBrush,
    fonts: [IDWriteTextFormat; 4],
    mask: Option<Dib>,
}
pub const BODY: usize = 0;
pub const TITLE: usize = 1;
pub const ICON: usize = 2;
pub const HEADING: usize = 3;
impl Ui {
    pub unsafe fn new() -> Result<Self> {
        let factory: ID2D1Factory = D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, None)?;
        let canvas = factory.CreateDCRenderTarget(&D2D1_RENDER_TARGET_PROPERTIES {
            r#type: D2D1_RENDER_TARGET_TYPE_SOFTWARE,
            pixelFormat: D2D1_PIXEL_FORMAT {
                format: DXGI_FORMAT_B8G8R8A8_UNORM,
                alphaMode: D2D1_ALPHA_MODE_PREMULTIPLIED,
            },
            ..Default::default()
        })?;
        let brush = canvas.CreateSolidColorBrush(
            &D2D1_COLOR_F {
                r: 1.,
                g: 1.,
                b: 1.,
                a: 1.,
            },
            None,
        )?;
        let text: IDWriteFactory = DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED)?;
        let font = |family: PCWSTR, size| -> Result<_> {
            let f = text.CreateTextFormat(
                family,
                None,
                DWRITE_FONT_WEIGHT_SEMI_BOLD,
                DWRITE_FONT_STYLE_NORMAL,
                DWRITE_FONT_STRETCH_NORMAL,
                size,
                w!("ru-RU"),
            )?;
            f.SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER)?;
            f.SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP)?;
            Ok(f)
        };
        Ok(Self {
            canvas,
            brush,
            fonts: [
                font(w!("Segoe UI"), 13.)?,
                font(w!("Segoe UI"), 14.)?,
                font(w!("Segoe Fluent Icons"), 17.)?,
                font(w!("Segoe UI"), 18.)?,
            ],
            mask: None,
        })
    }
    pub unsafe fn begin(&mut self, d: &Dib, s: f32) -> Result<()> {
        let height = qdock::bar_height().min(d.h);
        if self
            .mask
            .as_ref()
            .is_none_or(|m| m.w != d.w || m.h != height)
        {
            self.mask = Some(Dib::new(d.w, height)?)
        }
        self.bind(self.mask.as_ref().unwrap(), s)
    }
    unsafe fn bind(&self, d: &Dib, s: f32) -> Result<()> {
        self.canvas.BindDC(d.dc, &rect(0, 0, d.w, d.h))?;
        self.canvas.SetDpi(s * 96., s * 96.);
        self.canvas.BeginDraw();
        self.canvas.Clear(None);
        self.canvas
            .SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        Ok(())
    }
    pub unsafe fn ink(&self, c: f32, a: f32) {
        self.color([c; 3], a)
    }
    pub unsafe fn color(&self, [r, g, b]: [f32; 3], a: f32) {
        self.brush.SetColor(&D2D1_COLOR_F { r, g, b, a })
    }
    pub unsafe fn contrast(&self, d: &mut Dib, s: f32, x: f32, y: f32, r: f32) {
        self.ink(
            if tone(d, s, x - r, y - 5., r * 2., 10.) > 145. {
                0.055
            } else {
                1.
            },
            1.,
        )
    }
    pub unsafe fn label(&self, value: &str, font: usize, x: f32, y: f32, width: f32, left: bool) {
        let f = &self.fonts[font];
        let _ = f.SetTextAlignment(if left {
            DWRITE_TEXT_ALIGNMENT_LEADING
        } else {
            DWRITE_TEXT_ALIGNMENT_CENTER
        });
        self.canvas.DrawText(
            &value.encode_utf16().collect::<Vec<_>>(),
            f,
            &D2D_RECT_F {
                left: x,
                top: y - 14.,
                right: x + width,
                bottom: y + 14.,
            },
            &self.brush,
            D2D1_DRAW_TEXT_OPTIONS_CLIP,
            DWRITE_MEASURING_MODE_NATURAL,
        );
    }
    pub unsafe fn rounded(&self, x: f32, y: f32, w: f32, h: f32, r: f32) {
        self.canvas.FillRoundedRectangle(
            &D2D1_ROUNDED_RECT {
                rect: D2D_RECT_F {
                    left: x,
                    top: y,
                    right: x + w,
                    bottom: y + h,
                },
                radiusX: r,
                radiusY: r,
            },
            &self.brush,
        )
    }
    pub unsafe fn dot(&self, x: f32, y: f32, r: f32) {
        self.rounded(x - r, y - r, 2. * r, 2. * r, r)
    }
    pub unsafe fn finish(&mut self, d: &mut Dib, matte: f32) -> Result<()> {
        self.canvas.EndDraw(None, None)?;
        let _ = GdiFlush();
        // The lower bevel stays visible even when the center is nearly transparent.
        let mask = self.mask.as_ref().unwrap();
        for (row, line) in d
            .pixels()
            .chunks_exact_mut(mask.w as usize)
            .take(mask.h as usize)
            .enumerate()
        {
            let depth = (mask.h as f32 - row as f32 - 0.5) * 28. / mask.h as f32;
            let edge = (1. - depth / 7.).clamp(0., 1.);
            let alpha = (105. + 139. * matte + 150. * edge * edge).clamp(1., 255.) as u32;
            for c in line {
                *c = premultiply(*c, alpha)
            }
        }
        for (&src, dst) in self.mask.as_mut().unwrap().pixels().iter().zip(d.pixels()) {
            let alpha = src >> 24;
            if alpha == 0 {
                continue;
            }
            let mut result = src;
            for shift in [0, 8, 16, 24] {
                result += ((((*dst >> shift) & 255) * (255 - alpha) + 127) / 255) << shift;
            }
            *dst = result;
        }
        Ok(())
    }
}

fn premultiply(pixel: u32, a: u32) -> u32 {
    let mut value = a << 24;
    for shift in [0, 8, 16] {
        value |= ((((pixel >> shift) & 255) * a + 127) / 255) << shift
    }
    value
}
#[test]
fn strip_colors_use_premultiplied_alpha() {
    assert_eq!(premultiply(0xffffff, 1), 0x01010101);
    assert_eq!(premultiply(0x123456, 255), 0xff123456);
    assert_eq!(premultiply(0xff8000, 128), 0x80804000);
}

#[test]
fn material_changes_without_moving_strip() -> Result<()> {
    unsafe {
        // WARP runs the actual shader on synthetic input, independent of the desktop.
        let g = Glass::with_driver(D3D_DRIVER_TYPE_WARP)?;
        let mut frame = g.frame(640, 96, true)?;
        let white = vec![0xffffffffu32; 640 * 96];
        g.ctx.UpdateSubresource(
            &frame.desktop.input,
            0,
            None,
            white.as_ptr().cast(),
            640 * 4,
            0,
        );
        g.ctx.GenerateMips(&frame.desktop.source);
        let mut p = Layout {
            width: 640.,
            height: 96.,
            bar: 1.,
            ..Default::default()
        };
        for s in [1., 1.25, 1.5, 2.] {
            p.scale = s;
            let edge = (28. * s) as usize * 640;
            for matte in [0., 1.] {
                p.matte = matte;
                p.open = 0.;
                let d = g.draw(&mut frame, &p, None)?;
                let pixels = d.pixels();
                assert!(pixels[..edge].iter().all(|v| v >> 24 == 255));
                assert!(pixels[edge..].iter().all(|v| *v == 0));
                assert_eq!((pixels[0] & 255) > 235, matte == 0.);
                let strip = pixels[..edge].to_vec();
                p.panel = [640. / s - 330., 36., 1., 1.];
                p.open = 1.;
                let d = g.draw(&mut frame, &p, None)?;
                assert!(strip == d.pixels()[..edge]);
                p.open = 0.;
                p.panel = [28., 36., 1., 1.];
                p.tray = 1.;
                p.tray_height = 64.;
                p.center = 160.;
                let d = g.draw(&mut frame, &p, None)?;
                assert!(strip == d.pixels()[..edge]);
                p.tray = 0.;
                // There must be a neck below the active button only during the transition.
                p.anchor = 160.;
                for (open, tray, cal, anchor, offset) in [
                    (0.55, 0., 0., 640. / s - 24., 153.),
                    (0., 0.55, 0., p.anchor, 66.),
                    (0.55, 0., 1., 320. / s, 80.),
                ] {
                    p.open = open;
                    p.tray = tray;
                    p.calendar = cal;
                    p.panel = [anchor - offset, 32., 0.5, 0.6];
                    let pixels = g.draw(&mut frame, &p, None)?.pixels();
                    assert!(strip == pixels[..edge]);
                    let x = (anchor * s) as usize;
                    assert_eq!(pixels[edge + x] >> 24, 255);
                    p.open = if tray > 0. { 0. } else { 1. };
                    p.tray = if tray > 0. { 1. } else { 0. };
                    p.panel[1] = 36.;
                    assert!(g.draw(&mut frame, &p, None)?.pixels()[edge + x] >> 24 < 128);
                }
                p.calendar = 0.;
            }
        }
        Ok(())
    }
}

#[test]
fn lens_tracks_fractional_pixels_without_moving_the_icons() -> Result<()> {
    unsafe {
        let g = Glass::with_driver(D3D_DRIVER_TYPE_WARP)?;
        let mut ui = Ui::new()?;
        let mut f = g.frame(320, 128, true)?;
        let bg = vec![0xff263548u32; 320 * 128];
        g.ctx
            .UpdateSubresource(&f.desktop.input, 0, None, bg.as_ptr().cast(), 320 * 4, 0);
        g.ctx.GenerateMips(&f.desktop.source);
        let mut p = Layout {
            width: 320.,
            height: 128.,
            bar: 1.,
            scale: 1.,
            tray: 1.,
            tray_height: 64.,
            panel: [28., 36., 1., 1.],
            ..Default::default()
        };
        g.popup(&mut f, &mut ui, &p, |ui| {
            ui.ink(1., 1.);
            ui.rounded(23., 23., 18., 18., 4.);
        })?;
        let render = |f: &mut Frame, p: &Layout| -> Result<Vec<u32>> {
            Ok(g.draw(f, p, None)?.pixels().to_vec())
        };
        let plain = render(&mut f, &p)?;
        assert_eq!(plain[68 * 320 + 60], 0xffffffff);
        p.lens = [32., 32., 1., 0.];
        let first = render(&mut f, &p)?;
        p.lens[0] += 0.25;
        let second = render(&mut f, &p)?;
        assert_ne!(first[68 * 320 + 78], second[68 * 320 + 78]);
        assert_eq!(first[68 * 320 + 160], plain[68 * 320 + 160]);
        assert_eq!(second[68 * 320 + 60], 0xffffffff);
        Ok(())
    }
}

#[test]
fn pressed_lenses_are_local_to_controls() -> Result<()> {
    unsafe {
        let g = Glass::with_driver(D3D_DRIVER_TYPE_WARP)?;
        let mut f = g.frame(360, 388, true)?;
        let bg = vec![0xff203241u32; 360 * 388];
        g.ctx
            .UpdateSubresource(&f.desktop.input, 0, None, bg.as_ptr().cast(), 360 * 4, 0);
        g.ctx.GenerateMips(&f.desktop.source);
        let mut p = Layout {
            width: 360.,
            height: 388.,
            scale: 1.,
            bar: 1.,
            panel: [20., 36., 1., 1.],
            open: 1.,
            audio_ok: 1.,
            sound: 0.5,
            track_width: 180.,
            mic_ok: 1.,
            mic: 1.,
            brightness: 0.5,
            ..Default::default()
        };
        let rest = g.draw(&mut f, &p, None)?.pixels().to_vec();
        p.sound_drag = 1.;
        p.mic_press = 1.;
        let pressed = g.draw(&mut f, &p, None)?.pixels().to_vec();
        let sound = 172 * 360 + 178;
        let mic = 258 * 360 + 306;
        let brightness = 216 * 360 + 178;
        assert_ne!(pressed[sound], rest[sound]);
        assert_ne!(pressed[mic], rest[mic]);
        assert_eq!(pressed[brightness], rest[brightness]);
        p.sound_stretch = 0.9;
        let moving = g.draw(&mut f, &p, None)?.pixels();
        assert_ne!(moving[sound - 23], pressed[sound - 23]);
        assert_eq!(moving[brightness], rest[brightness]);
        p.calendar = 1.;
        let calendar = g.draw(&mut f, &p, None)?.pixels().to_vec();
        assert_ne!(calendar[brightness], rest[brightness]);
        assert_eq!(calendar[sound], calendar[brightness]);
        p.lens = [158., 136., 1., 0.];
        let hover = g.draw(&mut f, &p, None)?.pixels();
        assert_ne!(calendar[sound], hover[sound]);
        assert_eq!(calendar[brightness], hover[brightness]);
        Ok(())
    }
}
