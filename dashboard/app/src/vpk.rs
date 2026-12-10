//! Read-only Valve VPK (v1/v2) reader and VTF -> RGBA decoder.
//! Used locally to show the current map's image and the tab icons; nothing is written back.
use anyhow::{bail, Context, Result};
use std::collections::HashMap;
use std::fs::File;
use std::io::{Read, Seek, SeekFrom};
use std::path::{Path, PathBuf};

#[derive(Clone)]
struct Entry {
    archive: u16,
    offset: u32,
    length: u32,
    preload: Vec<u8>,
}

pub struct Vpk {
    dir_path: PathBuf,
    data_base: u64,
    entries: HashMap<String, Entry>,
}

fn cstr(b: &[u8], o: &mut usize) -> Result<String> {
    let start = *o;
    while *o < b.len() && b[*o] != 0 {
        *o += 1;
    }
    if *o >= b.len() {
        bail!("truncated VPK tree");
    }
    let s = String::from_utf8_lossy(&b[start..*o]).into_owned();
    *o += 1;
    Ok(s)
}

impl Vpk {
    pub fn open(path: &Path) -> Result<Self> {
        let mut f = File::open(path).with_context(|| format!("open {}", path.display()))?;
        let mut hdr = [0u8; 28];
        f.read_exact(&mut hdr[..12])?;
        let sig = u32::from_le_bytes(hdr[0..4].try_into().unwrap());
        let ver = u32::from_le_bytes(hdr[4..8].try_into().unwrap());
        let tree = u32::from_le_bytes(hdr[8..12].try_into().unwrap()) as usize;
        if sig != 0x55AA_1234 {
            bail!("{} is not a VPK", path.display());
        }
        let hdr_len = if ver == 1 { 12 } else { 28 };
        f.seek(SeekFrom::Start(hdr_len as u64))?;
        let mut b = vec![0u8; tree];
        f.read_exact(&mut b)?;
        let mut entries = HashMap::new();
        let mut o = 0;
        loop {
            let ext = cstr(&b, &mut o)?;
            if ext.is_empty() {
                break;
            }
            loop {
                let dir = cstr(&b, &mut o)?;
                if dir.is_empty() {
                    break;
                }
                loop {
                    let name = cstr(&b, &mut o)?;
                    if name.is_empty() {
                        break;
                    }
                    if o + 18 > b.len() {
                        bail!("truncated VPK entry");
                    }
                    let pre = u16::from_le_bytes(b[o + 4..o + 6].try_into().unwrap()) as usize;
                    let archive = u16::from_le_bytes(b[o + 6..o + 8].try_into().unwrap());
                    let offset = u32::from_le_bytes(b[o + 8..o + 12].try_into().unwrap());
                    let length = u32::from_le_bytes(b[o + 12..o + 16].try_into().unwrap());
                    o += 18;
                    let preload = b[o..o + pre].to_vec();
                    o += pre;
                    let d = dir.trim();
                    let full = if d.is_empty() { format!("{name}.{ext}") } else { format!("{d}/{name}.{ext}") };
                    entries.insert(full.to_lowercase(), Entry { archive, offset, length, preload });
                }
            }
        }
        Ok(Vpk { dir_path: path.to_path_buf(), data_base: (hdr_len + tree) as u64, entries })
    }

    pub fn names(&self) -> impl Iterator<Item = &String> {
        self.entries.keys()
    }

    pub fn read(&self, name: &str) -> Result<Vec<u8>> {
        let e = self.entries.get(&name.to_lowercase()).with_context(|| format!("{name} not in VPK"))?;
        let mut out = e.preload.clone();
        if e.length > 0 {
            let (path, base) = if e.archive == 0x7FFF {
                (self.dir_path.clone(), self.data_base)
            } else {
                // pak01_dir.vpk -> pak01_007.vpk
                let stem = self.dir_path.file_name().unwrap().to_string_lossy().replace("_dir.vpk", "");
                (self.dir_path.with_file_name(format!("{stem}_{:03}.vpk", e.archive)), 0)
            };
            let mut f = File::open(&path).with_context(|| format!("open {}", path.display()))?;
            f.seek(SeekFrom::Start(base + e.offset as u64))?;
            let mut data = vec![0u8; e.length as usize];
            f.read_exact(&mut data)?;
            out.extend_from_slice(&data);
        }
        Ok(out)
    }
}

/// Decoded image: width, height, RGBA8 pixels.
pub struct Rgba {
    pub w: usize,
    pub h: usize,
    pub px: Vec<u8>,
}

/// Decode the largest mip of the first frame of a VTF (7.x).
/// Supports RGBA8888, ABGR8888, RGB888, BGR888, BGRA8888, BGRX8888, DXT1, DXT3, DXT5.
pub fn decode_vtf(b: &[u8]) -> Result<Rgba> {
    if b.len() < 64 || &b[0..4] != b"VTF\0" {
        bail!("not a VTF");
    }
    let minor = u32::from_le_bytes(b[8..12].try_into().unwrap());
    let header_size = u32::from_le_bytes(b[12..16].try_into().unwrap()) as usize;
    let w = u16::from_le_bytes(b[16..18].try_into().unwrap()) as usize;
    let h = u16::from_le_bytes(b[18..20].try_into().unwrap()) as usize;
    let frames = u16::from_le_bytes(b[24..26].try_into().unwrap()).max(1) as usize;
    let fmt = i32::from_le_bytes(b[52..56].try_into().unwrap());
    let mips = b[56] as usize;
    let lr_fmt = i32::from_le_bytes(b[57..61].try_into().unwrap());
    let lr_w = b[61] as usize;
    let lr_h = b[62] as usize;
    let depth = if minor >= 2 { u16::from_le_bytes(b[63..65].try_into().unwrap()).max(1) as usize } else { 1 };

    let size_of = |f: i32, w: usize, h: usize| -> Option<usize> {
        let bw = w.max(1);
        let bh = h.max(1);
        Some(match f {
            0 | 1 | 12 | 16 => bw * bh * 4,
            2 | 3 => bw * bh * 3,
            13 | 20 => bw.div_ceil(4) * bh.div_ceil(4) * 8,
            14 | 15 => bw.div_ceil(4) * bh.div_ceil(4) * 16,
            _ => return None,
        })
    };
    let main_sz = |m: usize| size_of(fmt, (w >> m).max(1), (h >> m).max(1));

    // Find the high-res image data start.
    let data_start = if minor >= 3 {
        let num_res = u32::from_le_bytes(b[68..72].try_into().unwrap()) as usize;
        let mut found = None;
        for i in 0..num_res {
            let o = 80 + i * 8;
            if o + 8 > b.len() {
                break;
            }
            let tag = &b[o..o + 3];
            if tag == [0x30, 0, 0] {
                found = Some(u32::from_le_bytes(b[o + 4..o + 8].try_into().unwrap()) as usize);
            }
        }
        found.context("VTF has no high-res resource")?
    } else {
        let lr = if lr_fmt >= 0 { size_of(lr_fmt, lr_w, lr_h).unwrap_or(0) } else { 0 };
        header_size + lr
    };
    // Mips are stored smallest first; the largest (mip 0) is last.
    let mut off = data_start;
    for m in (1..mips).rev() {
        off += main_sz(m).context("unsupported VTF format")? * frames * depth;
    }
    let sz = main_sz(0).with_context(|| format!("unsupported VTF format {fmt}"))?;
    let src = b.get(off..off + sz).context("VTF data truncated")?;

    let mut px = vec![0u8; w * h * 4];
    match fmt {
        0 => px.copy_from_slice(src),
        1 => {
            for (d, s) in px.chunks_mut(4).zip(src.chunks(4)) {
                d.copy_from_slice(&[s[3], s[2], s[1], s[0]]);
            }
        }
        2 | 3 => {
            for (d, s) in px.chunks_mut(4).zip(src.chunks(3)) {
                if fmt == 2 { d.copy_from_slice(&[s[0], s[1], s[2], 255]) } else { d.copy_from_slice(&[s[2], s[1], s[0], 255]) }
            }
        }
        12 | 16 => {
            for (d, s) in px.chunks_mut(4).zip(src.chunks(4)) {
                d.copy_from_slice(&[s[2], s[1], s[0], if fmt == 12 { s[3] } else { 255 }]);
            }
        }
        13 | 20 => texpresso::Format::Bc1.decompress(src, w, h, &mut px),
        14 => texpresso::Format::Bc2.decompress(src, w, h, &mut px),
        15 => texpresso::Format::Bc3.decompress(src, w, h, &mut px),
        _ => bail!("unsupported VTF format {fmt}"),
    }
    Ok(Rgba { w, h, px })
}
