// Included into app.rs (same module): window chrome (header, sidebar, status bar) + shared
// drawing helpers. Clean flat style, Phosphor icons.
use crate::skin::{self as sk, Grid};
use egui_phosphor::regular as ph;

const PAGE_ICONS: &[(&str, &str)] = &[
    ("Dashboard", ph::SQUARES_FOUR),
    ("Players", ph::USERS),
    ("Server Control", ph::GAME_CONTROLLER),
    ("Map Manager", ph::MAP_TRIFOLD),
    ("NPCs & Bots", ph::SKULL),
    ("Logs", ph::SCROLL),
    ("Statistics", ph::CHART_LINE_UP),
    ("Database", ph::DATABASE),
    ("Diagnostics", ph::STETHOSCOPE),
    ("Settings", ph::GEAR),
    ("Advanced", ph::TERMINAL_WINDOW),
    ("About", ph::INFO),
];

fn page_icon(name: &str) -> &'static str {
    PAGE_ICONS.iter().find(|(n, _)| *n == name).map(|(_, i)| *i).unwrap_or(ph::CIRCLE)
}

fn button_glyph(name: &str) -> &'static str {
    match name {
        "bi_start" => ph::PLAY,
        "bi_stop" => ph::STOP,
        "bi_restart" => ph::ARROWS_CLOCKWISE,
        "bi_clear" => ph::BROOM,
        "bi_rcon" => ph::TERMINAL_WINDOW,
        "bi_bots" => ph::ROBOT,
        "bi_players" => ph::USERS,
        "bi_settings" => ph::GEAR,
        _ => ph::CIRCLE,
    }
}

fn log_display(text: &str) -> String {
    // "L 12/08/2026 - 22:49:49: message" -> "[22:49:49] message"
    let t = text.trim_start_matches("L ");
    let t_red = crate::config::redact_ipv4(t);
    let t = t_red.as_str();
    let out = if t.len() > 23 && t.as_bytes().get(11) == Some(&b'-') {
        match (t.get(13..21), t.get(22..)) {
            (Some(time), Some(rest)) => format!("[{}] {}", time, rest.trim_start_matches(':').trim()),
            _ => text.to_string(),
        }
    } else {
        text.to_string()
    };
    // Drop boilerplate so the part that differs between lines fits: plugin tags and the server
    // console's identity string ("Console<0><Console><Console>") are the same on every admin line.
    let re = regex_lite_plugin_tag(&out);
    re.replace("\"Console<0><Console><Console>\"", "Console")
}

/// "[basecommands.smx] text" -> "text" (the source is already shown by the level tag colour).
fn regex_lite_plugin_tag(s: &str) -> String {
    if let Some(i) = s.find("] [") {
        if let Some(j) = s[i + 2..].find(".smx] ") {
            let tag_end = i + 2 + j + 6;
            return format!("{}{}", &s[..i + 2], &s[tag_end..]);
        }
    }
    s.to_string()
}

fn level_tag(l: Level) -> &'static str {
    match l {
        Level::Info => "<INFO>",
        Level::Warn => "<WARN>",
        Level::Error => "<ERROR>",
    }
}

/// Values of the last `window` samples, resampled to at most `points`.
fn resample(h: &[Sample], window: usize, points: usize, f: impl Fn(&Sample) -> f32) -> Vec<f32> {
    let n = h.len().saturating_sub(window);
    let slice = &h[n..];
    if slice.is_empty() {
        return vec![];
    }
    let step = (slice.len() as f32 / points as f32).max(1.0);
    let mut out = Vec::new();
    let mut i = 0.0;
    while (i as usize) < slice.len() {
        out.push(f(&slice[i as usize]));
        i += step;
    }
    out
}

fn thousands(v: i32) -> String {
    if v >= 1000 { format!("{},{:03}", v / 1000, v % 1000) } else { v.to_string() }
}

impl DashboardApp {
    fn click(&self, ui: &egui::Ui, rect: egui::Rect, id: &str) -> egui::Response {
        ui.interact(rect, ui.scope_id().with(("xpmclick", id)), Sense::click())
    }

    /// Flat rounded button with a Phosphor icon and label, at design coordinates.
    #[allow(clippy::too_many_arguments)]
    fn skin_button(&self, ui: &egui::Ui, p: &egui::Painter, g: &Grid, id: &str, r: (f32, f32, f32, f32), top: Color32, _bottom: Color32, icon: &str, icon_r: (f32, f32, f32, f32), label: &str, label_x: Option<f32>, enabled: bool) -> bool {
        let rect = g.r(r.0, r.1, r.2, r.3);
        let resp = self.click(ui, rect, id);
        let fill = if !enabled { top.gamma_multiply(0.30) } else if resp.hovered() { top.gamma_multiply(1.15) } else { top };
        p.rect_filled(rect, 10.0 * g.s, fill);
        p.rect_stroke(rect, 10.0 * g.s, Stroke::new(1.0, Color32::from_white_alpha(if enabled { 22 } else { 8 })), egui::StrokeKind::Inside);
        let col = if enabled { Color32::WHITE } else { Color32::from_gray(140) };
        sk::text(p, g, (icon_r.0 + icon_r.2) / 2.0, (icon_r.1 + icon_r.3) / 2.0, Align2::CENTER_CENTER, button_glyph(icon), 24.0, "narrow", col);
        match label_x {
            Some(x) => { sk::text_clip(p, g, x, (r.1 + r.3) / 2.0, label, 15.0, "narrow", col, r.2 - x - 6.0); }
            None => { sk::text(p, g, (r.0 + r.2) / 2.0 + 18.0, (r.1 + r.3) / 2.0, Align2::CENTER_CENTER, label, 17.0, "narrow_bold", col); }
        }
        if resp.hovered() && enabled {
            ui.ctx().set_cursor_icon(egui::CursorIcon::PointingHand);
        }
        enabled && resp.clicked()
    }

    fn npc_art(&mut self, ctx: &egui::Context) -> Option<egui::TextureHandle> {
        if self.npc_custom.is_none() {
            let dir = self.shared.settings.read().icon_dir.clone();
            let found = ["NPCS_entities.png", "npc_art.png", "npc_art.jpg", "npc_art.jpeg", "npc_art.webp"].iter().map(|n| std::path::Path::new(&dir).join(n)).find(|p| p.exists());
            self.npc_custom = Some(found.and_then(|p| sk::load_npc_art(ctx, &p).ok()));
        }
        self.npc_custom.clone().flatten()
    }

    fn header(&mut self, ui: &egui::Ui, p: &egui::Painter, g: &Grid, st: &State) {
        let ctx = ui.ctx().clone();
        // One continuous background for the whole band.
        let band = g.r(0.0, 0.0, 1672.0, 120.0);
        sk::vgrad(p, band, Color32::from_rgb(22, 23, 29), Color32::from_rgb(13, 14, 18));
        sk::hgrad(p, g.r(0.0, 118.0, 1672.0, 120.0), Color32::from_rgb(170, 30, 30), Color32::from_rgb(40, 10, 10));

        // XPM / L4D2 logo from the mockup art, faded into the band on its right edge.
        if let Some(s) = &self.skin {
            if let Some(t) = s.tex("header") {
                p.image(t.id(), g.r(0.0, 0.0, 500.0, 118.0), egui::Rect::from_min_max(egui::Pos2::ZERO, egui::pos2(500.0 / 1672.0, 118.0 / 120.0)), Color32::WHITE);
                sk::hgrad(p, g.r(400.0, 0.0, 500.0, 118.0), Color32::TRANSPARENT, Color32::from_rgb(18, 19, 24));
                sk::vgrad(p, g.r(0.0, 0.0, 500.0, 22.0), Color32::from_rgb(22, 23, 29), Color32::TRANSPARENT);
            }
        }

        // Survivors banner, straight onto the same background.
        if self.banner_custom.is_none() {
            let dir = self.shared.settings.read().icon_dir.clone();
            let found = ["survivors.png", "header_banner.png", "header_banner.jpg", "header_banner.jpeg", "header_banner.webp"].iter().map(|n| std::path::Path::new(&dir).join(n)).find(|f| f.exists());
            self.banner_custom = Some(found.and_then(|f| sk::load_banner(&ctx, &f).ok()));
        }
        if let Some(t) = self.banner_custom.clone().flatten() {
            let [tw, th] = t.resolution();
            let (zx0, zx1, zy0, zy1) = (1030.0, 1430.0, 6.0, 118.0);
            let full_h = (zx1 - zx0) * th as f32 / tw as f32;
            let v1 = ((zy1 - zy0) / full_h).min(1.0);
            p.image(t.id(), g.r(zx0, zy0, zx1, zy1), egui::Rect::from_min_max(egui::Pos2::ZERO, egui::pos2(1.0, v1)), Color32::WHITE);
            sk::vgrad(p, g.r(zx0, 92.0, zx1, 118.0), Color32::TRANSPARENT, Color32::from_rgb(13, 14, 18));
        }

        // Drag the window by the header; double-click to maximise.
        let drag = ui.interact(g.r(0.0, 0.0, 1560.0, 118.0), ui.scope_id().with("hdrdrag"), Sense::click_and_drag());
        if drag.drag_started() {
            ctx.send_viewport_cmd(egui::ViewportCommand::StartDrag);
        }
        if drag.double_clicked() {
            let max = ctx.input(|i| i.viewport().maximized.unwrap_or(false));
            ctx.send_viewport_cmd(egui::ViewportCommand::Maximized(!max));
        }

        // Status chip.
        let sb = g.r(520.0, 18.0, 1010.0, 102.0);
        p.rect_filled(sb, 10.0 * g.s, Color32::from_rgba_unmultiplied(28, 30, 37, 235));
        p.rect_stroke(sb, 10.0 * g.s, Stroke::new(1.0, sk::BORDER), egui::StrokeKind::Inside);
        let (dot, txt) = if st.online() { (sk::GREEN, "Server Online") } else if st.host.srcds_pid.is_some() { (sk::YELLOW, "Server Starting") } else { (sk::RED, "Server Offline") };
        p.circle_filled(g.p(552.0, 60.0), 7.0 * g.s, dot);
        p.circle_filled(g.p(552.0, 60.0), 12.0 * g.s, dot.gamma_multiply(0.18));
        sk::text(p, g, 572.0, 48.0, Align2::LEFT_CENTER, txt, 21.0, "narrow_bold", dot);
        let up = st.dash.as_ref().map(|d| fmt_dur(d.uptime_s)).unwrap_or_else(|| "—".into());
        sk::text(p, g, 572.0, 72.0, Align2::LEFT_CENTER, format!("Uptime  {up}"), 15.5, "narrow", sk::DIM);
        p.line_segment([g.p(762.0, 34.0), g.p(762.0, 86.0)], Stroke::new(1.0, sk::BORDER));
        sk::text(p, g, 794.0, 60.0, Align2::CENTER_CENTER, ph::HARD_DRIVES, 30.0, "narrow", Color32::from_rgb(200, 205, 215));
        let name = st.a2s.as_ref().map(|a| a.name.clone()).or_else(|| st.dash.as_ref().map(|d| d.host.clone())).unwrap_or_else(|| "XPM Server".into());
        let name: String = name.chars().take(26).collect();
        sk::text(p, g, 822.0, 48.0, Align2::LEFT_CENTER, name, 20.0, "narrow_bold", sk::TEXT);
        sk::text(p, g, 822.0, 72.0, Align2::LEFT_CENTER, self.shared.settings.read().addr_display(), 15.5, "narrow", sk::DIM);

        // User chip.
        let ab = g.r(1452.0, 44.0, 1662.0, 102.0);
        p.rect_filled(ab, 10.0 * g.s, Color32::from_rgba_unmultiplied(28, 30, 37, 235));
        p.rect_stroke(ab, 10.0 * g.s, Stroke::new(1.0, sk::BORDER), egui::StrokeKind::Inside);
        sk::text(p, g, 1484.0, 73.0, Align2::CENTER_CENTER, ph::USER_CIRCLE, 32.0, "narrow", Color32::from_rgb(210, 215, 225));
        let user = "Server Owner";   // never the Windows account name
        sk::text(p, g, 1510.0, 62.0, Align2::LEFT_CENTER, user, 18.0, "narrow_bold", sk::TEXT);
        sk::text(p, g, 1510.0, 84.0, Align2::LEFT_CENTER, "Level: Owner", 14.5, "narrow", sk::GREEN);

        // Window controls.
        for (id, glyph, x) in [("min", ph::MINUS, 1580.0), ("max", ph::SQUARE, 1612.0), ("close", ph::X, 1644.0)] {
            let rect = g.r(x - 15.0, 6.0, x + 15.0, 34.0);
            let resp = self.click(ui, rect, id);
            if resp.hovered() {
                p.rect_filled(rect, 4.0 * g.s, if id == "close" { Color32::from_rgb(190, 40, 40) } else { Color32::from_white_alpha(24) });
            }
            sk::text(p, g, x, 20.0, Align2::CENTER_CENTER, glyph, 17.0, "narrow", sk::TEXT);
            if resp.clicked() {
                match id {
                    "min" => ctx.send_viewport_cmd(egui::ViewportCommand::Minimized(true)),
                    "max" => {
                        let m = ctx.input(|i| i.viewport().maximized.unwrap_or(false));
                        ctx.send_viewport_cmd(egui::ViewportCommand::Maximized(!m));
                    }
                    _ => ctx.send_viewport_cmd(egui::ViewportCommand::Close),
                }
            }
        }
    }

    fn skin_sidebar(&mut self, ui: &egui::Ui, p: &egui::Painter, g: &Grid) {
        let bar = g.r(0.0, 120.0, 197.0, 893.0);
        p.rect_filled(bar, 0.0, sk::SIDEBAR);
        p.line_segment([g.p(197.0, 120.0), g.p(197.0, 893.0)], Stroke::new(1.0, sk::BORDER));

        // Art at the bottom, faded into the bar.
        if self.sidebar_custom.is_none() {
            let dir = self.shared.settings.read().icon_dir.clone();
            let found = ["sidebar.png", "sidebar_art.png", "sidebar_art.jpg", "sidebar_art.jpeg", "sidebar_art.webp"].iter().map(|n| std::path::Path::new(&dir).join(n)).find(|p| p.exists());
            self.sidebar_custom = Some(found.and_then(|f| sk::load_sidebar_art(ui.ctx(), &f, 197.0 / 215.0).ok()));
        }
        let art = g.r(0.0, 678.0, 197.0, 893.0);
        match (self.sidebar_custom.clone().flatten(), &self.skin) {
            (Some(t), _) => {
                p.image(t.id(), art, egui::Rect::from_min_max(egui::Pos2::ZERO, egui::pos2(1.0, 1.0)), Color32::WHITE);
                sk::vgrad(p, g.r(0.0, 678.0, 197.0, 720.0), sk::SIDEBAR, Color32::TRANSPARENT);
                sk::vgrad(p, g.r(0.0, 820.0, 197.0, 893.0), Color32::TRANSPARENT, Color32::from_black_alpha(170));
                sk::text(p, g, 98.0, 846.0, Align2::CENTER_CENTER, "SURVIVE", 24.0, "narrow_bold", Color32::from_rgb(240, 240, 240));
                sk::text(p, g, 98.0, 870.0, Align2::CENTER_CENTER, "TOGETHER", 24.0, "narrow_bold", Color32::from_rgb(240, 240, 240));
            }
            (None, Some(s)) => sk::image(p, s.tex("sidebar_art"), art),
            _ => {}
        }

        for (i, (page, name)) in PAGES.iter().enumerate() {
            let cy = 152.0 + i as f32 * 44.0;
            let rect = g.r(10.0, cy - 19.0, 187.0, cy + 19.0);
            let resp = self.click(ui, rect, name);
            let sel = self.page == *page;
            // Selected: tinted pill + accent bar. Hover: faint lift. Icons are one consistent line set.
            if sel {
                p.rect_filled(rect, 10.0 * g.s, sk::RED.gamma_multiply(0.16));
                p.rect_stroke(rect, 10.0 * g.s, Stroke::new(1.0, sk::RED.gamma_multiply(0.35)), egui::StrokeKind::Inside);
                p.rect_filled(g.r(10.0, cy - 11.0, 13.0, cy + 11.0), 2.0, sk::RED);
            } else if resp.hovered() {
                p.rect_filled(rect, 10.0 * g.s, Color32::from_white_alpha(8));
            }
            let (ic, tc) = if sel { (sk::RED, Color32::WHITE) } else if resp.hovered() { (sk::TEXT, sk::TEXT) } else { (sk::DIM, Color32::from_rgb(200, 203, 211)) };
            // The owner's icons from the VPK icon packs; a Phosphor line icon only if one is missing.
            match self.assets.icon(name) {
                Some(t) => {
                    let [tw, th] = t.resolution();
                    let (bw, bh) = if tw >= th { (28.0, 28.0 * th as f32 / tw as f32) } else { (28.0 * tw as f32 / th as f32, 28.0) };
                    let r = egui::Rect::from_center_size(g.p(36.0, cy), Vec2::new(bw * g.s, bh * g.s));
                    p.image(t.id(), r, egui::Rect::from_min_max(egui::Pos2::ZERO, egui::pos2(1.0, 1.0)), Color32::WHITE);
                }
                None => { sk::text(p, g, 36.0, cy, Align2::CENTER_CENTER, page_icon(name), 21.0, "narrow", ic); }
            }
            sk::text(p, g, 60.0, cy, Align2::LEFT_CENTER, *name, 17.5, if sel { "narrow_bold" } else { "narrow" }, tc);
            if resp.hovered() {
                ui.ctx().set_cursor_icon(egui::CursorIcon::PointingHand);
            }
            if resp.clicked() {
                self.page = *page;
                if *page == Page::Database {
                    self.fetch_db();
                }
            }
        }
    }

    fn status_bar(&self, p: &egui::Painter, g: &Grid, st: &State) {
        p.rect_filled(g.r(0.0, 893.0, 1672.0, 941.0), 0.0, sk::SIDEBAR);
        p.line_segment([g.p(0.0, 893.0), g.p(1672.0, 893.0)], Stroke::new(1.0, sk::BORDER));
        sk::text(p, g, 24.0, 917.0, Align2::LEFT_CENTER, "XPM Dashboard v1.0.0   ·   Left 4 Dead 2 · XPM Network", 15.0, "narrow", sk::DIM);
        let (c, t) = if st.rcon_ok { (sk::GREEN, format!("Connected · port {}", self.shared.settings.read().port)) } else { (sk::RED, "Not connected".to_string()) };
        sk::text(p, g, 1652.0, 917.0, Align2::RIGHT_CENTER, ph::WIFI_HIGH, 18.0, "narrow", c);
        let r = sk::text(p, g, 1628.0, 917.0, Align2::RIGHT_CENTER, t, 15.0, "narrow", sk::TEXT);
        p.circle_filled(egui::pos2(r.left() - 12.0 * g.s, r.center().y), 5.0 * g.s, c);
    }

    fn restart_server(&mut self) {
        self.stop_server();
        self.toast = Some(("Restarting…".into(), Instant::now()));
        let shared = self.shared.clone();
        std::thread::spawn(move || {
            for _ in 0..60 {
                std::thread::sleep(std::time::Duration::from_millis(500));
                if shared.state.lock().host.srcds_pid.is_none() {
                    break;
                }
            }
            let s = shared.settings.read().clone();
            let r = control::start(&s);
            let mut st = shared.state.lock();
            st.expected_running = r.is_ok();
            st.event(match r {
                Ok(()) => "Restart: server started".to_string(),
                Err(e) => format!("Restart: start failed: {e:#}"),
            });
        });
    }
}
