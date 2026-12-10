//! Animated wallpaper: decodes the MP4s with Windows Media Foundation (built into Windows)
//! on a background thread and streams frames into a texture drawn behind the dashboard.
use eframe::egui::{self, Color32, ColorImage, Rect, TextureHandle, TextureOptions};
use parking_lot::Mutex;
use std::path::PathBuf;
use std::sync::Arc;
use std::time::{Duration, Instant};

struct Frame {
    w: usize,
    h: usize,
    rgba: Vec<u8>,
    seq: u64,
}

pub struct Wallpaper {
    latest: Arc<Mutex<Option<Frame>>>,
    status: Arc<Mutex<String>>,
    tex: Option<TextureHandle>,
    seen: u64,
    active: bool,
}

impl Wallpaper {
    /// Plays every .mp4 in `dir` in name order, looping forever.
    pub fn start(dir: &str) -> Self {
        let mut files: Vec<PathBuf> = std::fs::read_dir(dir)
            .map(|rd| rd.flatten().map(|e| e.path()).filter(|p| p.extension().map(|x| x.eq_ignore_ascii_case("mp4")).unwrap_or(false)).collect())
            .unwrap_or_default();
        files.sort();
        let latest = Arc::new(Mutex::new(None));
        let status = Arc::new(Mutex::new(String::new()));
        let active = !files.is_empty();
        if active {
            let (l, s) = (latest.clone(), status.clone());
            std::thread::Builder::new().name("xpm-wallpaper".into()).spawn(move || decode_loop(files, l, s)).ok();
        } else {
            *status.lock() = format!("no .mp4 files in {dir}");
        }
        Wallpaper { latest, status, tex: None, seen: 0, active }
    }

    pub fn active(&self) -> bool {
        self.active
    }

    pub fn status(&self) -> String {
        self.status.lock().clone()
    }

    /// Draws the current frame to cover `rect`, darkened so the panels stay readable.
    pub fn paint(&mut self, ctx: &egui::Context, p: &egui::Painter, rect: Rect) {
        if !self.active {
            return;
        }
        if let Some(f) = self.latest.lock().as_ref() {
            if f.seq != self.seen {
                self.seen = f.seq;
                let img = ColorImage::from_rgba_unmultiplied([f.w, f.h], &f.rgba);
                match &mut self.tex {
                    Some(t) if t.resolution() == [f.w, f.h] => t.set(img, TextureOptions::LINEAR),
                    _ => self.tex = Some(ctx.load_texture("wallpaper", img, TextureOptions::LINEAR)),
                }
            }
        }
        let Some(t) = &self.tex else { return };
        // "Cover" fit: crop the video to the window's aspect ratio.
        let [w, h] = t.resolution();
        let va = w as f32 / h as f32;
        let ra = rect.width() / rect.height();
        let uv = if va > ra {
            let u = (1.0 - ra / va) / 2.0;
            Rect::from_min_max(egui::pos2(u, 0.0), egui::pos2(1.0 - u, 1.0))
        } else {
            let v = (1.0 - va / ra) / 2.0;
            Rect::from_min_max(egui::pos2(0.0, v), egui::pos2(1.0, 1.0 - v))
        };
        p.image(t.id(), rect, uv, Color32::WHITE);
        p.rect_filled(rect, 0.0, Color32::from_black_alpha(110));
    }
}

fn decode_loop(files: Vec<PathBuf>, latest: Arc<Mutex<Option<Frame>>>, status: Arc<Mutex<String>>) {
    use windows::Win32::Media::MediaFoundation::*;
    use windows::Win32::System::Com::{CoInitializeEx, COINIT_MULTITHREADED};
    unsafe {
        let _ = CoInitializeEx(None, COINIT_MULTITHREADED);
        if let Err(e) = MFStartup(MF_VERSION, MFSTARTUP_FULL) {
            *status.lock() = format!("Media Foundation unavailable: {e}");
            return;
        }
    }
    let mut seq = 0u64;
    let mut failures = 0;
    loop {
        for path in &files {
            *status.lock() = format!("playing {}", path.file_name().unwrap_or_default().to_string_lossy());
            match unsafe { play_one(path, &latest, &mut seq) } {
                Ok(()) => {
                    failures = 0;
                    *status.lock() = format!("playing {}", path.file_name().unwrap_or_default().to_string_lossy());
                }
                Err(e) => {
                    failures += 1;
                    *status.lock() = format!("{}: {e}", path.display());
                    std::thread::sleep(Duration::from_secs(2));
                }
            }
        }
        if failures >= files.len() * 3 {
            return; // every file keeps failing; give up quietly.
        }
    }
}

unsafe fn play_one(path: &std::path::Path, latest: &Arc<Mutex<Option<Frame>>>, seq: &mut u64) -> windows::core::Result<()> {
    use windows::Win32::Media::MediaFoundation::*;
    unsafe {
        let mut attrs: Option<IMFAttributes> = None;
        MFCreateAttributes(&mut attrs, 1)?;
        let attrs = attrs.unwrap();
        attrs.SetUINT32(&MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, 1)?;
        let url = windows::core::HSTRING::from(path.as_os_str());
        let reader = MFCreateSourceReaderFromURL(&url, &attrs)?;
        let stream = MF_SOURCE_READER_FIRST_VIDEO_STREAM.0 as u32;
        let mt = MFCreateMediaType()?;
        mt.SetGUID(&MF_MT_MAJOR_TYPE, &MFMediaType_Video)?;
        mt.SetGUID(&MF_MT_SUBTYPE, &MFVideoFormat_RGB32)?;
        reader.SetCurrentMediaType(stream, None, &mt)?;
        let cur = reader.GetCurrentMediaType(stream)?;
        let size = cur.GetUINT64(&MF_MT_FRAME_SIZE)?;
        let (w, h) = ((size >> 32) as usize, (size & 0xffff_ffff) as usize);
        let stride = cur.GetUINT32(&MF_MT_DEFAULT_STRIDE).map(|s| s as i32).unwrap_or((w * 4) as i32);
        // Downscale big videos: it's a darkened background.
        let step = if w > 1400 { 2 } else { 1 };
        let (ow, oh) = (w / step, h / step);

        let t0 = Instant::now();
        loop {
            let mut flags = 0u32;
            let mut ts = 0i64;
            let mut sample: Option<IMFSample> = None;
            reader.ReadSample(stream, 0, None, Some(&mut flags), Some(&mut ts), Some(&mut sample))?;
            if flags & (MF_SOURCE_READERF_ENDOFSTREAM.0 as u32) != 0 {
                return Ok(());
            }
            let Some(sample) = sample else { continue };
            let buf = sample.ConvertToContiguousBuffer()?;
            let mut ptr: *mut u8 = std::ptr::null_mut();
            let mut len = 0u32;
            buf.Lock(&mut ptr, None, Some(&mut len))?;
            let data = std::slice::from_raw_parts(ptr, len as usize);
            let mut rgba = vec![0u8; ow * oh * 4];
            let abs_stride = stride.unsigned_abs() as usize;
            for y in 0..oh {
                let sy = y * step;
                let row = if stride < 0 { h - 1 - sy } else { sy };
                let src = row * abs_stride;
                for x in 0..ow {
                    let s = src + x * step * 4;
                    let d = (y * ow + x) * 4;
                    if s + 3 < data.len() {
                        rgba[d] = data[s + 2];
                        rgba[d + 1] = data[s + 1];
                        rgba[d + 2] = data[s];
                        rgba[d + 3] = 255;
                    }
                }
            }
            buf.Unlock()?;
            // Pace to the video's own timestamps (100 ns units).
            let due = Duration::from_nanos((ts.max(0) as u64) * 100);
            let el = t0.elapsed();
            if due > el {
                std::thread::sleep(due - el);
            }
            *seq += 1;
            *latest.lock() = Some(Frame { w: ow, h: oh, rgba, seq: *seq });
        }
    }
}
