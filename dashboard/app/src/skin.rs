//! Visual skin matching the XPM mockup (1672 x 941 design grid).
//! Art and icon crops come from the owner's own mockup (assets/ui), embedded in the exe.
use eframe::egui::{self, Align2, Color32, FontFamily, FontId, Pos2, Rect, Stroke, TextureHandle, TextureOptions, Vec2};
use std::collections::HashMap;
use std::sync::Arc;

pub const DESIGN_W: f32 = 1672.0;
pub const DESIGN_H: f32 = 941.0;

// 2026 palette: deep cool neutrals, soft hairline borders, saturated but not neon accents.
pub const BG: Color32 = Color32::from_rgb(9, 10, 13);
pub const SIDEBAR: Color32 = Color32::from_rgb(13, 14, 18);
pub const PANEL_HI: Color32 = Color32::from_rgb(26, 28, 35);
pub const CARD: Color32 = Color32::from_rgba_premultiplied(17, 18, 23, 232);
pub const BORDER: Color32 = Color32::from_rgb(34, 37, 46);
pub const HAIRLINE: Color32 = Color32::from_rgba_premultiplied(14, 14, 15, 14);   // white @ ~6% for card top highlight
pub const TEXT: Color32 = Color32::from_rgb(236, 237, 240);
pub const DIM: Color32 = Color32::from_rgb(142, 146, 158);
pub const RED: Color32 = Color32::from_rgb(229, 72, 77);
pub const GREEN: Color32 = Color32::from_rgb(48, 196, 116);
pub const BLUE: Color32 = Color32::from_rgb(62, 142, 247);
pub const TEAM_BLUE: Color32 = Color32::from_rgb(56, 160, 240);
pub const PURPLE: Color32 = Color32::from_rgb(142, 102, 240);
pub const ORANGE: Color32 = Color32::from_rgb(240, 146, 52);
pub const YELLOW: Color32 = Color32::from_rgb(245, 196, 64);
pub const ROW_SEL: Color32 = Color32::from_rgb(22, 44, 78);

const ART: &[(&str, &[u8])] = &[
    ("header", include_bytes!("../assets/ui/header.png")),
    ("sidebar_art", include_bytes!("../assets/ui/sidebar_art.png")),
    ("npc_art", include_bytes!("../assets/ui/npc_art.png")),
    ("network_tile", include_bytes!("../assets/ui/network_tile.png")),
    ("ic_info", include_bytes!("../assets/ui/ic_info.png")),
    ("ic_specs", include_bytes!("../assets/ui/ic_specs.png")),
    ("ic_perf", include_bytes!("../assets/ui/ic_perf.png")),
    ("ic_npc", include_bytes!("../assets/ui/ic_npc.png")),
    ("ic_players", include_bytes!("../assets/ui/ic_players.png")),
    ("ic_live", include_bytes!("../assets/ui/ic_live.png")),
    ("ic_ctrl", include_bytes!("../assets/ui/ic_ctrl.png")),
    ("ic_logs", include_bytes!("../assets/ui/ic_logs.png")),
    ("ic_res", include_bytes!("../assets/ui/ic_res.png")),
    ("ic_qa", include_bytes!("../assets/ui/ic_qa.png")),
    ("bi_start", include_bytes!("../assets/ui/bi_start.png")),
    ("bi_stop", include_bytes!("../assets/ui/bi_stop.png")),
    ("bi_restart", include_bytes!("../assets/ui/bi_restart.png")),
    ("bi_clear", include_bytes!("../assets/ui/bi_clear.png")),
    ("bi_rcon", include_bytes!("../assets/ui/bi_rcon.png")),
    ("bi_bots", include_bytes!("../assets/ui/bi_bots.png")),
    ("bi_players", include_bytes!("../assets/ui/bi_players.png")),
    ("bi_settings", include_bytes!("../assets/ui/bi_settings.png")),
    ("crown", include_bytes!("../assets/ui/crown.png")),
    ("signal", include_bytes!("../assets/ui/signal.png")),
];

pub struct Skin {
    tex: HashMap<&'static str, TextureHandle>,
}

impl Skin {
    pub fn load(ctx: &egui::Context) -> Self {
        let mut tex = HashMap::new();
        for (name, bytes) in ART {
            if let Ok(img) = image::load_from_memory(bytes) {
                let rgba = img.to_rgba8();
                let ci = egui::ColorImage::from_rgba_unmultiplied([rgba.width() as usize, rgba.height() as usize], rgba.as_raw());
                tex.insert(*name, ctx.load_texture(*name, ci, TextureOptions::LINEAR));
            }
        }
        Skin { tex }
    }

    pub fn tex(&self, name: &str) -> Option<&TextureHandle> {
        self.tex.get(name)
    }
}

/// Segoe UI (Windows' own UI font) for text, Cascadia Mono / Consolas for logs. The family names
/// "narrow" / "narrow_bold" are kept so every call site stays the same. Falls back to egui's fonts.
pub fn install_fonts(ctx: &egui::Context) {
    let mut defs = egui::FontDefinitions::default();
    let mut add = |key: &str, files: &[&str], family: &str| {
        let found = files.iter().find_map(|f| std::fs::read(format!(r"C:\Windows\Fonts\{f}")).ok());
        if let Some(bytes) = found {
            defs.font_data.insert(key.into(), Arc::new(egui::FontData::from_owned(bytes)));
            let fam = FontFamily::Name(family.into());
            let mut list = vec![key.to_string()];
            list.extend(defs.families.get(&FontFamily::Proportional).cloned().unwrap_or_default());
            defs.families.insert(fam, list);
        } else {
            let fallback = defs.families.get(&FontFamily::Proportional).cloned().unwrap_or_default();
            defs.families.insert(FontFamily::Name(family.into()), fallback);
        }
    };
    add("ui", &["segoeui.ttf", "ARIALN.TTF"], "narrow");
    add("ui_semibold", &["seguisb.ttf", "segoeuib.ttf", "ARIALNB.TTF"], "narrow_bold");
    add("mono_font", &["CascadiaMono.ttf", "consola.ttf"], "mono");
    // Phosphor icons (MIT): fallback glyphs in every family, plus an "icons" family.
    egui_phosphor::add_to_fonts(&mut defs, egui_phosphor::Variant::Regular);
    for fam in ["narrow", "narrow_bold", "mono"] {
        if let Some(list) = defs.families.get_mut(&FontFamily::Name(fam.into())) {
            list.push("phosphor".into());
        }
    }
    // Segoe UI is also the default proportional font, so plain egui widgets on other pages match.
    if defs.font_data.contains_key("ui") {
        defs.families.entry(FontFamily::Proportional).or_default().insert(0, "ui".into());
    }
    ctx.set_fonts(defs);
}

/// Maps the 1672x941 design grid onto the current window, keeping proportions.
#[derive(Clone, Copy)]
pub struct Grid {
    pub origin: Pos2,
    /// Uniform scale for text, strokes and radii (min of sx, sy).
    pub s: f32,
    pub sx: f32,
    pub sy: f32,
}

impl Grid {
    /// Stretches the design grid over the whole window, so there are no empty side bands.
    pub fn fit(screen: Rect) -> Self {
        let sx = screen.width() / DESIGN_W;
        let sy = screen.height() / DESIGN_H;
        Grid { origin: screen.min, s: sx.min(sy), sx, sy }
    }
    pub fn p(&self, x: f32, y: f32) -> Pos2 {
        self.origin + Vec2::new(x * self.sx, y * self.sy)
    }
    pub fn r(&self, x0: f32, y0: f32, x1: f32, y1: f32) -> Rect {
        Rect::from_min_max(self.p(x0, y0), self.p(x1, y1))
    }
    pub fn f(&self, size: f32, family: &str) -> FontId {
        // Segoe UI is wider than the Arial Narrow the layout was drawn for; 0.9 keeps text in its slots.
        let k = if family == "mono" { 1.0 } else { 0.9 };
        FontId::new(size * k * self.s, FontFamily::Name(family.into()))
    }
}

pub fn text(p: &egui::Painter, g: &Grid, x: f32, y: f32, anchor: Align2, s: impl ToString, size: f32, fam: &str, color: Color32) -> Rect {
    p.text(g.p(x, y), anchor, s.to_string(), g.f(size, fam), color)
}

/// Single-line text clipped to `max_w` design units with a trailing "…" (instead of cutting at a
/// fixed character count, which either wasted space or overflowed depending on the glyphs).
pub fn text_clip(p: &egui::Painter, g: &Grid, x: f32, y: f32, s: impl ToString, size: f32, fam: &str, color: Color32, max_w: f32) -> Rect {
    let mut job = egui::text::LayoutJob::single_section(s.to_string(), egui::TextFormat::simple(g.f(size, fam), color));
    job.wrap = egui::text::TextWrapping { max_width: max_w * g.sx, max_rows: 1, break_anywhere: true, overflow_character: Some('…') };
    let galley = p.layout_job(job);
    let pos = g.p(x, y) - Vec2::new(0.0, galley.size().y / 2.0);
    let r = Rect::from_min_size(pos, galley.size());
    p.galley(pos, galley, color);
    r
}

pub fn image(p: &egui::Painter, t: Option<&TextureHandle>, rect: Rect) {
    if let Some(t) = t {
        p.image(t.id(), rect, Rect::from_min_max(Pos2::ZERO, Pos2::new(1.0, 1.0)), Color32::WHITE);
    }
}

/// Panel background: soft drop shadow, 12 px corners, hairline border with a faint top highlight.
pub fn card(p: &egui::Painter, g: &Grid, x0: f32, y0: f32, x1: f32, y1: f32) {
    let r = g.r(x0, y0, x1, y1);
    let rr = 12.0 * g.s;
    p.add(egui::epaint::RectShape::filled(r.translate(Vec2::new(0.0, 3.0 * g.s)), rr, Color32::from_black_alpha(80)).with_blur_width(16.0 * g.s));
    p.rect_filled(r, rr, CARD);
    p.rect_stroke(r, rr, Stroke::new(1.0, BORDER), egui::StrokeKind::Inside);
    p.line_segment([r.left_top() + Vec2::new(rr, 1.0), r.right_top() + Vec2::new(-rr, 1.0)], Stroke::new(1.0, HAIRLINE));
}

/// Panel title: icon in a tinted rounded badge + semibold title.
pub fn card_title(p: &egui::Painter, g: &Grid, icon: &str, x: f32, y: f32, title: &str) {
    let badge = g.r(x, y - 13.0, x + 26.0, y + 13.0);
    p.rect_filled(badge, 7.0 * g.s, RED.gamma_multiply(0.16));
    text(p, g, x + 13.0, y, Align2::CENTER_CENTER, icon, 18.0, "narrow", RED);
    text(p, g, x + 36.0, y, Align2::LEFT_CENTER, title, 19.5, "narrow_bold", TEXT);
}

/// Horizontal gradient fill (used for buttons and the selected sidebar row).
pub fn hgrad(p: &egui::Painter, r: Rect, left: Color32, right: Color32) {
    let mut mesh = egui::Mesh::default();
    mesh.colored_vertex(r.left_top(), left);
    mesh.colored_vertex(r.right_top(), right);
    mesh.colored_vertex(r.right_bottom(), right);
    mesh.colored_vertex(r.left_bottom(), left);
    mesh.add_triangle(0, 1, 2);
    mesh.add_triangle(0, 2, 3);
    p.add(egui::Shape::mesh(mesh));
}

pub fn vgrad(p: &egui::Painter, r: Rect, top: Color32, bottom: Color32) {
    let mut mesh = egui::Mesh::default();
    mesh.colored_vertex(r.left_top(), top);
    mesh.colored_vertex(r.right_top(), top);
    mesh.colored_vertex(r.right_bottom(), bottom);
    mesh.colored_vertex(r.left_bottom(), bottom);
    mesh.add_triangle(0, 1, 2);
    mesh.add_triangle(0, 2, 3);
    p.add(egui::Shape::mesh(mesh));
}

/// Dial like the mockup: dark ring with a coloured arc from the bottom-left, value in the middle.
pub fn dial(p: &egui::Painter, g: &Grid, cx: f32, cy: f32, radius: f32, frac: f32, color: Color32, big: &str, unit: &str, label: &str) {
    let c = g.p(cx, cy);
    let r = radius * g.s;
    let start = std::f32::consts::PI * 0.70;
    let sweep = std::f32::consts::PI * 1.60;
    let arc = |from: f32, to: f32| -> Vec<Pos2> {
        let n = 64;
        (0..=n).map(|i| {
            let a = start + sweep * (from + (to - from) * i as f32 / n as f32);
            c + Vec2::new(a.cos(), a.sin()) * r
        }).collect()
    };
    p.add(egui::Shape::line(arc(0.0, 1.0), Stroke::new(10.0 * g.s, Color32::from_rgb(28, 28, 33))));
    let f = frac.clamp(0.0, 1.0);
    if f > 0.001 {
        // Glow + arc.
        p.add(egui::Shape::line(arc(0.0, f), Stroke::new(16.0 * g.s, color.gamma_multiply(0.18))));
        p.add(egui::Shape::line(arc(0.0, f), Stroke::new(9.0 * g.s, color)));
    }
    let galley_big = p.layout_no_wrap(big.to_string(), g.f(30.0, "narrow_bold"), TEXT);
    let galley_unit = p.layout_no_wrap(unit.to_string(), g.f(17.0, "narrow_bold"), TEXT);
    let w = galley_big.size().x + if unit.is_empty() { 0.0 } else { galley_unit.size().x + 4.0 * g.s };
    let x0 = c.x - w / 2.0;
    p.galley(Pos2::new(x0, c.y - galley_big.size().y / 2.0), galley_big.clone(), TEXT);
    if !unit.is_empty() {
        p.galley(Pos2::new(x0 + galley_big.size().x + 4.0 * g.s, c.y - galley_unit.size().y / 2.0 + 3.0 * g.s), galley_unit, TEXT);
    }
    text(p, g, cx, cy + radius + 18.0, Align2::CENTER_CENTER, label, 17.0, "narrow_bold", TEXT);
}

/// Line chart drawn straight onto the design grid. `ys` already scaled 0..=1.
pub fn chart(p: &egui::Painter, g: &Grid, rect: (f32, f32, f32, f32), series: &[(&[f32], Color32)], fill: bool, grid_lines: &[f32]) {
    let (x0, y0, x1, y1) = rect;
    for gl in grid_lines {
        let y = y1 - (y1 - y0) * gl;
        p.line_segment([g.p(x0, y), g.p(x1, y)], Stroke::new(1.0, Color32::from_rgb(30, 30, 36)));
    }
    for (ys, color) in series {
        if ys.len() < 2 {
            continue;
        }
        let n = ys.len() as f32 - 1.0;
        let pts: Vec<Pos2> = ys.iter().enumerate().map(|(i, v)| g.p(x0 + (x1 - x0) * i as f32 / n, y1 - (y1 - y0) * v.clamp(0.0, 1.0))).collect();
        if fill {
            let base = g.p(0.0, y1).y;
            let mut mesh = egui::Mesh::default();
            for (i, pt) in pts.iter().enumerate() {
                mesh.colored_vertex(*pt, color.gamma_multiply(0.35));
                mesh.colored_vertex(Pos2::new(pt.x, base), color.gamma_multiply(0.02));
                if i > 0 {
                    let k = (i * 2) as u32;
                    mesh.add_triangle(k - 2, k - 1, k);
                    mesh.add_triangle(k - 1, k + 1, k);
                }
            }
            p.add(egui::Shape::mesh(mesh));
        }
        p.add(egui::Shape::line(pts, Stroke::new(1.6 * g.s, *color)));
    }
}

/// Custom NPC card art: keys out a white background, crops to the figure's upper part and
/// grades it dark red so it sits in the card like the mockup's zombie.
pub fn load_npc_art(ctx: &egui::Context, path: &std::path::Path) -> anyhow::Result<TextureHandle> {
    let img = image::open(path)?.to_rgba8();
    let (w, h) = (img.width() as usize, img.height() as usize);
    let mut px = img.into_raw();
    // Already transparent (e.g. a cut-out PNG)? Then don't key out white - it would eat white clothing.
    let has_alpha = px.chunks(4).any(|c| c[3] < 250);
    let (mut x0, mut y0, mut x1, mut y1) = (w, h, 0usize, 0usize);
    for y in 0..h {
        for x in 0..w {
            let i = (y * w + x) * 4;
            let (r, g, b) = (px[i] as f32, px[i + 1] as f32, px[i + 2] as f32);
            // Near-white -> transparent, with a soft edge.
            let minc = r.min(g).min(b);
            let key = if has_alpha { 1.0 } else { ((255.0 - minc) / 40.0).clamp(0.0, 1.0) };
            let a = key * (px[i + 3] as f32 / 255.0);
            // Dark red grade.
            let lum = 0.3 * r + 0.59 * g + 0.11 * b;
            px[i] = (lum * 0.80 + r * 0.25).min(255.0) as u8;
            px[i + 1] = (lum * 0.42 + g * 0.10).min(255.0) as u8;
            px[i + 2] = (lum * 0.42 + b * 0.10).min(255.0) as u8;
            px[i + 3] = (a * 255.0) as u8;
            if a > 0.2 {
                x0 = x0.min(x);
                y0 = y0.min(y);
                x1 = x1.max(x);
                y1 = y1.max(y);
            }
        }
    }
    if x1 <= x0 || y1 <= y0 {
        anyhow::bail!("image looks empty after removing the background");
    }
    // Head and torso: top ~55% of the figure.
    let fh = y1 - y0;
    let cy1 = (y0 + fh * 55 / 100).min(h);
    let (cw, ch) = (x1 - x0 + 1, cy1 - y0);
    let mut out = vec![0u8; cw * ch * 4];
    for y in 0..ch {
        let s = ((y0 + y) * w + x0) * 4;
        out[y * cw * 4..(y + 1) * cw * 4].copy_from_slice(&px[s..s + cw * 4]);
    }
    // Fade the left and bottom edges into the card.
    for y in 0..ch {
        for x in 0..cw {
            let i = (y * cw + x) * 4 + 3;
            let fx = (x as f32 / (cw as f32 * 0.35)).min(1.0);
            let fy = ((ch - y) as f32 / (ch as f32 * 0.25)).min(1.0);
            out[i] = (out[i] as f32 * fx * fy) as u8;
        }
    }
    let ci = egui::ColorImage::from_rgba_unmultiplied([cw, ch], &out);
    Ok(ctx.load_texture("npc_custom", ci, TextureOptions::LINEAR))
}

/// Custom sidebar art (e.g. the hand image): cover-cropped to the sidebar slot's aspect,
/// centred on the bright subject, with the top faded into the menu.
pub fn load_sidebar_art(ctx: &egui::Context, path: &std::path::Path, slot_aspect: f32) -> anyhow::Result<TextureHandle> {
    let img = image::open(path)?.to_rgba8();
    let (w, h) = (img.width() as usize, img.height() as usize);
    let px = img.into_raw();
    // Centre the crop on the brightest column band (the hand / subject).
    let mut best_x = w / 2;
    let mut best = 0f64;
    let band = (w / 12).max(1);
    let col_lum: Vec<f64> = (0..w).map(|x| (0..h).step_by(4).map(|y| { let i = (y * w + x) * 4; (px[i] as f64 + px[i + 1] as f64 + px[i + 2] as f64) / 3.0 }).sum()).collect();
    for x in band..w.saturating_sub(band) {
        let s: f64 = col_lum[x - band..x + band].iter().sum();
        if s > best { best = s; best_x = x; }
    }
    let cw = ((h as f32) * slot_aspect).min(w as f32) as usize;
    let x0 = best_x.saturating_sub(cw / 2).min(w - cw);
    let mut out = vec![0u8; cw * h * 4];
    for y in 0..h {
        let s = (y * w + x0) * 4;
        out[y * cw * 4..(y + 1) * cw * 4].copy_from_slice(&px[s..s + cw * 4]);
        // Fade the top 30% so it blends under the menu items.
        let fy = (y as f32 / (h as f32 * 0.30)).min(1.0);
        for x in 0..cw {
            let i = (y * cw + x) * 4 + 3;
            out[i] = (out[i] as f32 * fy) as u8;
        }
    }
    let ci = egui::ColorImage::from_rgba_unmultiplied([cw, h], &out);
    Ok(ctx.load_texture("sidebar_custom", ci, TextureOptions::LINEAR))
}

/// Header banner (e.g. the survivors group shot): keys out a white background if the image has
/// no transparency, trims to the figures, darkens slightly to sit in the night-time header.
pub fn load_banner(ctx: &egui::Context, path: &std::path::Path) -> anyhow::Result<TextureHandle> {
    let img = image::open(path)?.to_rgba8();
    let (w, h) = (img.width() as usize, img.height() as usize);
    let mut px = img.into_raw();
    let has_alpha = px.chunks(4).any(|c| c[3] < 250);
    let (mut x0, mut y0, mut x1, mut y1) = (w, h, 0usize, 0usize);
    for y in 0..h {
        for x in 0..w {
            let i = (y * w + x) * 4;
            let (r, g, b) = (px[i] as f32, px[i + 1] as f32, px[i + 2] as f32);
            let key = if has_alpha { 1.0 } else { ((255.0 - r.min(g).min(b)) / 30.0).clamp(0.0, 1.0) };
            let a = key * px[i + 3] as f32 / 255.0;
            px[i] = (r * 0.82) as u8;
            px[i + 1] = (g * 0.80) as u8;
            px[i + 2] = (b * 0.84) as u8;
            px[i + 3] = (a * 255.0) as u8;
            if a > 0.3 {
                x0 = x0.min(x); y0 = y0.min(y); x1 = x1.max(x); y1 = y1.max(y);
            }
        }
    }
    if x1 <= x0 || y1 <= y0 {
        anyhow::bail!("banner looks empty after removing the background");
    }
    let (cw, ch) = (x1 - x0 + 1, y1 - y0 + 1);
    let mut out = vec![0u8; cw * ch * 4];
    for y in 0..ch {
        let s = ((y0 + y) * w + x0) * 4;
        out[y * cw * 4..(y + 1) * cw * 4].copy_from_slice(&px[s..s + cw * 4]);
        // Fade the bottom quarter into the header.
        let fy = ((ch - y) as f32 / (ch as f32 * 0.25)).min(1.0);
        for x in 0..cw {
            let i = (y * cw + x) * 4 + 3;
            out[i] = (out[i] as f32 * fy) as u8;
        }
    }
    let ci = egui::ColorImage::from_rgba_unmultiplied([cw, ch], &out);
    Ok(ctx.load_texture("banner_custom", ci, TextureOptions::LINEAR))
}

/// Character cut-out art (e.g. special infected renders): removes a white background when the
/// image has no transparency of its own, then trims to the figure. Mipmapped for crisp scaling.
pub fn load_cutout(ctx: &egui::Context, path: &std::path::Path, name: &str) -> anyhow::Result<TextureHandle> {
    let img = image::open(path)?.to_rgba8();
    let (w, h) = (img.width() as usize, img.height() as usize);
    let mut px = img.into_raw();
    let has_alpha = px.chunks(4).any(|c| c[3] < 250);
    let (mut x0, mut y0, mut x1, mut y1) = (w, h, 0usize, 0usize);
    for y in 0..h {
        for x in 0..w {
            let i = (y * w + x) * 4;
            if !has_alpha {
                let m = px[i].min(px[i + 1]).min(px[i + 2]) as f32;
                px[i + 3] = (((255.0 - m) / 28.0).clamp(0.0, 1.0) * 255.0) as u8;
            }
            if px[i + 3] > 50 {
                x0 = x0.min(x); y0 = y0.min(y); x1 = x1.max(x); y1 = y1.max(y);
            }
        }
    }
    if x1 <= x0 || y1 <= y0 {
        anyhow::bail!("image is empty after removing the background");
    }
    let (cw, ch) = (x1 - x0 + 1, y1 - y0 + 1);
    let mut out = vec![0u8; cw * ch * 4];
    for y in 0..ch {
        let s = ((y0 + y) * w + x0) * 4;
        out[y * cw * 4..(y + 1) * cw * 4].copy_from_slice(&px[s..s + cw * 4]);
    }
    let mut o = TextureOptions::LINEAR;
    o.mipmap_mode = Some(egui::TextureFilter::Linear);
    Ok(ctx.load_texture(name, egui::ColorImage::from_rgba_unmultiplied([cw, ch], &out), o))
}
