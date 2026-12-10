//! Tab icons (from the icon VPKs in Settings) and map images (from the server's pak01_dir.vpk),
//! decoded from VTF into egui textures and cached.
use crate::vpk::{decode_vtf, Vpk};
use eframe::egui::{self, ColorImage, TextureHandle, TextureOptions};
use std::collections::HashMap;
use std::path::{Path, PathBuf};

/// Page -> icon path inside the icon VPKs.
pub const TAB_ICONS: &[(&str, &str)] = &[
    ("Dashboard", "materials/vgui/hud/icon_world_record.vtf"),
    ("Players", "materials/vgui/hud/icon_player_record.vtf"),
    ("Server Control", "materials/vgui/hud/icon_push-the-button.vtf"),
    ("Map Manager", "materials/vgui/hud/icon_saferoom_door.vtf"),
    ("NPCs & Bots", "materials/vgui/tips/tip_tank.vtf"),
    ("Logs", "materials/vgui/hud/icon_info_128.vtf"),
    ("Statistics", "materials/vgui/stats/urik/most_damage_done.vtf"),
    ("Database", "materials/vgui/hud/icon_gold_medal.vtf"),
    ("Diagnostics", "materials/vgui/hud/icon_caution.vtf"),
    ("Settings", "materials/vgui/hud/icon_crowbar.vtf"),
    ("Advanced", "materials/vgui/hud/icon_light_bulb.vtf"),
    ("About", "materials/vgui/hud/icon_red_exclamation.vtf"),
];

pub struct Assets {
    icon_dir: String,
    icons: HashMap<&'static str, TextureHandle>,
    pub icon_error: String,
    map_root: PathBuf,
    map_vpks: Vec<Vpk>,
    maps: HashMap<String, Option<TextureHandle>>,
}

/// Linear filtering with mipmaps: icons and thumbnails stay crisp when drawn smaller than the
/// source texture.
fn sharp() -> TextureOptions {
    let mut o = TextureOptions::LINEAR;
    o.mipmap_mode = Some(egui::TextureFilter::Linear);
    o
}

/// Map thumbnails in the game files are only 256x128. Upscale them once on the CPU (Lanczos3 +
/// light unsharp mask) so the Map Manager's large cards and preview are smooth instead of showing
/// stretched DXT blocks.
fn to_texture_hq(ctx: &egui::Context, name: &str, vtf: &[u8]) -> anyhow::Result<TextureHandle> {
    let img = decode_vtf(vtf)?;
    let buf = image::RgbaImage::from_raw(img.w as u32, img.h as u32, img.px).ok_or_else(|| anyhow::anyhow!("bad image size"))?;
    let k = if buf.width() <= 512 { 4 } else { 1 };
    let out = if k > 1 {
        let up = image::imageops::resize(&buf, buf.width() * k, buf.height() * k, image::imageops::FilterType::Lanczos3);
        image::imageops::unsharpen(&up, 1.2, 2)
    } else {
        buf
    };
    let ci = ColorImage::from_rgba_unmultiplied([out.width() as usize, out.height() as usize], out.as_raw());
    Ok(ctx.load_texture(name, ci, sharp()))
}

fn to_texture(ctx: &egui::Context, name: &str, vtf: &[u8]) -> anyhow::Result<TextureHandle> {
    let img = decode_vtf(vtf)?;
    let ci = ColorImage::from_rgba_unmultiplied([img.w, img.h], &img.px);
    Ok(ctx.load_texture(name, ci, sharp()))
}

impl Assets {
    pub fn new() -> Self {
        Assets { icon_dir: String::new(), icons: HashMap::new(), icon_error: String::new(), map_root: PathBuf::new(), map_vpks: Vec::new(), maps: HashMap::new() }
    }

    /// (Re)load tab icons when the icon folder setting changes.
    pub fn ensure_icons(&mut self, ctx: &egui::Context, icon_dir: &str) {
        if self.icon_dir == icon_dir {
            return;
        }
        self.icon_dir = icon_dir.to_string();
        self.icons.clear();
        self.icon_error.clear();
        let mut vpks = Vec::new();
        for e in walk(Path::new(icon_dir)) {
            if e.extension().map(|x| x.eq_ignore_ascii_case("vpk")).unwrap_or(false) {
                match Vpk::open(&e) {
                    Ok(v) => vpks.push(v),
                    Err(err) => self.icon_error.push_str(&format!("{err}\n")),
                }
            }
        }
        for (page, path) in TAB_ICONS {
            for v in &vpks {
                if let Ok(bytes) = v.read(path) {
                    match to_texture(ctx, page, &bytes) {
                        Ok(t) => {
                            self.icons.insert(page, t);
                            break;
                        }
                        Err(err) => self.icon_error.push_str(&format!("{path}: {err}\n")),
                    }
                }
            }
        }
        if vpks.is_empty() {
            self.icon_error = format!("No .vpk icon packs found in {icon_dir}");
        }
    }

    pub fn icon(&self, page: &str) -> Option<&TextureHandle> {
        self.icons.get(page)
    }

    /// Game VPKs that carry map images, newest content first.
    fn ensure_map_vpks(&mut self, game_dir: &Path) {
        let root = game_dir.parent().unwrap_or(game_dir).to_path_buf();
        if self.map_root != root {
            self.map_root = root.clone();
            self.maps.clear();
            self.map_vpks = ["update", "left4dead2", "left4dead2_dlc3", "left4dead2_dlc2", "left4dead2_dlc1"]
                .iter()
                .filter_map(|d| Vpk::open(&root.join(d).join("pak01_dir.vpk")).ok())
                .collect();
        }
    }

    fn image(&mut self, ctx: &egui::Context, game_dir: &Path, key: &str, candidates: &[String]) -> Option<TextureHandle> {
        self.image_with(ctx, game_dir, key, candidates, false)
    }

    fn image_with(&mut self, ctx: &egui::Context, game_dir: &Path, key: &str, candidates: &[String], hq: bool) -> Option<TextureHandle> {
        self.ensure_map_vpks(game_dir);
        if let Some(t) = self.maps.get(key) {
            return t.clone();
        }
        let tex = candidates
            .iter()
            .find_map(|p| self.map_vpks.iter().find_map(|v| v.read(p).ok()))
            .and_then(|b| if hq { to_texture_hq(ctx, key, &b).ok() } else { to_texture(ctx, key, &b).ok() });
        self.maps.insert(key.to_string(), tex.clone());
        tex
    }

    /// Image for a map (materials/vgui/maps/<map>.vtf), falling back to its campaign image.
    pub fn map_image(&mut self, ctx: &egui::Context, game_dir: &Path, map: &str) -> Option<TextureHandle> {
        if map.is_empty() {
            return None;
        }
        let campaign = map.split('m').next().unwrap_or("");
        let c = [format!("materials/vgui/maps/{map}.vtf"), format!("materials/vgui/maps/{campaign}.vtf")];
        self.image_with(ctx, game_dir, &format!("map:{map}"), &c, true)
    }

    /// Campaign loading-screen art (1024 or 2048 px, vs 256 px map thumbnails) plus the aspect it is
    /// meant to be shown at: the _widescreen files are stored squeezed and displayed at 16:9.
    pub fn loading_screen(&mut self, ctx: &egui::Context, game_dir: &Path, n: u32) -> Option<(TextureHandle, f32)> {
        let name = match n {
            1 => "campaign1", 2 => "darkcarnival", 3 => "swampfever", 4 => "campaign4", 5 => "theparish",
            6 => "thepassing", 7 => "the_sacrifice", 8 => "nomercy", 9 => "crashcourse", 10 => "deathtoll",
            11 => "deadair", 12 => "bloodharvest", 13 => "coldstream", 14 => "laststand", _ => return None,
        };
        let wide = [format!("materials/vgui/loadingscreen_{name}_widescreen.vtf")];
        if let Some(t) = self.image(ctx, game_dir, &format!("loading:{n}:wide"), &wide) {
            return Some((t, 16.0 / 9.0));
        }
        // The Sacrifice ships its widescreen art without the suffix and a "_standard" 4:3 version.
        let aspect = if n == 7 { 16.0 / 9.0 } else { 4.0 / 3.0 };
        let std = [format!("materials/vgui/loadingscreen_{name}.vtf")];
        self.image(ctx, game_dir, &format!("loading:{n}"), &std).map(|t| (t, aspect))
    }

    /// In-game HUD portrait for a special infected class (zombieteamimage_<class>.vtf);
    /// the Witch uses her vgui portrait.
    pub fn si_icon(&mut self, ctx: &egui::Context, game_dir: &Path, class: &str) -> Option<TextureHandle> {
        let c = if class == "witch" {
            vec!["materials/vgui/witch.vtf".to_string()]
        } else {
            vec![format!("materials/vgui/hud/zombieteamimage_{class}.vtf")]
        };
        self.image(ctx, game_dir, &format!("si:{class}"), &c)
    }

    /// In-game survivor portrait for a model: lobby portraits for the L4D2 four, character-select
    /// portraits for the L4D1 four, HUD portrait as fallback.
    pub fn survivor_portrait(&mut self, ctx: &egui::Context, game_dir: &Path, model: &str) -> Option<TextureHandle> {
        let short = model.strip_prefix("survivor_")?;
        let select = match short {
            "namvet" => "bill",
            "teenangst" => "zoey",
            "biker" => "francis",
            "manager" => "louis",
            _ => "",
        };
        let mut c = Vec::new();
        if !select.is_empty() {
            c.push(format!("materials/vgui/select_{select}.vtf"));
        }
        c.push(format!("materials/vgui/s_panel_lobby_{short}.vtf"));
        c.push(format!("materials/vgui/s_panel_{short}.vtf"));
        self.image(ctx, game_dir, &format!("surv:{short}"), &c)
    }

    /// Campaign banner image (materials/vgui/maps/c<N>.vtf).
    pub fn campaign_image(&mut self, ctx: &egui::Context, game_dir: &Path, n: u32) -> Option<TextureHandle> {
        let c = [format!("materials/vgui/maps/c{n}.vtf")];
        self.image(ctx, game_dir, &format!("campaign:{n}"), &c)
    }
}

fn walk(dir: &Path) -> Vec<PathBuf> {
    let mut out = Vec::new();
    if let Ok(rd) = std::fs::read_dir(dir) {
        for e in rd.flatten() {
            let p = e.path();
            if p.is_dir() {
                out.extend(walk(&p));
            } else {
                out.push(p);
            }
        }
    }
    out
}
