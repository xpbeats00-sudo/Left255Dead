// Included into app.rs: every page except the Dashboard, in one consistent clean style.
// Building blocks: page_title, panel, stat_tile, chart. All data is live (see README).

fn kv(ui: &mut egui::Ui, k: &str, v: impl Into<String>) {
    ui.label(RichText::new(k).color(sk::DIM));
    ui.label(RichText::new(v.into()).color(sk::TEXT));
    ui.end_row();
}

fn page_title(ui: &mut egui::Ui, icon: &str, title: &str, subtitle: &str) {
    ui.horizontal(|ui| {
        ui.label(RichText::new(icon).size(26.0).color(sk::RED));
        ui.vertical(|ui| {
            ui.label(RichText::new(title).size(24.0).strong().color(sk::TEXT));
            if !subtitle.is_empty() {
                ui.label(RichText::new(subtitle).size(14.0).color(sk::DIM));
            }
        });
    });
    ui.add_space(8.0);
}

/// Rounded panel with an icon + title header.
fn panel<R>(ui: &mut egui::Ui, icon: &str, title: &str, add: impl FnOnce(&mut egui::Ui) -> R) -> R {
    egui::Frame::new()
        .fill(Color32::from_rgb(19, 20, 26))
        .stroke(Stroke::new(1.0, sk::BORDER))
        .corner_radius(CornerRadius::same(8))
        .inner_margin(Margin::same(14))
        .show(ui, |ui| {
            ui.set_width(ui.available_width());
            ui.horizontal(|ui| {
                ui.label(RichText::new(icon).size(19.0).color(sk::RED));
                ui.label(RichText::new(title).size(18.0).strong().color(sk::TEXT));
            });
            ui.add_space(6.0);
            add(ui)
        })
        .inner
}

/// Headline number tile.
fn stat_tile(ui: &mut egui::Ui, width: f32, icon: &str, label: &str, value: impl Into<String>, color: Color32) {
    egui::Frame::new()
        .fill(Color32::from_rgb(19, 20, 26))
        .stroke(Stroke::new(1.0, sk::BORDER))
        .corner_radius(CornerRadius::same(8))
        .inner_margin(Margin::symmetric(14, 10))
        .show(ui, |ui| {
            ui.set_width(width - 30.0);
            ui.set_min_height(46.0);
            ui.set_max_height(46.0);
            ui.horizontal(|ui| {
                ui.label(RichText::new(icon).size(26.0).color(color));
                ui.vertical(|ui| {
                    ui.label(RichText::new(label).size(13.5).color(sk::DIM));
                    ui.label(RichText::new(value.into()).size(22.0).strong().color(sk::TEXT));
                });
            });
        });
}

/// Row of equal-width stat tiles.
fn tile_row(ui: &mut egui::Ui, tiles: &[(&str, &str, String, Color32)]) {
    let n = tiles.len().max(1) as f32;
    let w = (ui.available_width() - 10.0 * (n - 1.0)) / n;
    ui.horizontal_top(|ui| {
        ui.spacing_mut().item_spacing.x = 10.0;
        for (icon, label, value, col) in tiles {
            stat_tile(ui, w, icon, label, value.clone(), *col);
        }
    });
    ui.add_space(10.0);
}

/// Line chart in the dashboard style: grid, y labels, legend, optional fill.
fn chart(ui: &mut egui::Ui, height: f32, series: &[(&str, Vec<f32>, Color32)], fill: bool) {
    let w = ui.available_width();
    let (rect, _) = ui.allocate_exact_size(Vec2::new(w, height), Sense::hover());
    let p = ui.painter_at(rect);
    let max = series.iter().flat_map(|(_, v, _)| v.iter().copied()).fold(1.0f32, f32::max);
    let nice = {
        let m = max * 1.1;
        let mag = 10f32.powf(m.log10().floor());
        ((m / mag).ceil() * mag).max(4.0)
    };
    let plot = egui::Rect::from_min_max(rect.min + Vec2::new(42.0, 22.0), rect.max - Vec2::new(6.0, 6.0));
    for i in 0..=4 {
        let y = plot.bottom() - plot.height() * i as f32 / 4.0;
        p.line_segment([egui::pos2(plot.left(), y), egui::pos2(plot.right(), y)], Stroke::new(1.0, Color32::from_rgb(32, 34, 41)));
        p.text(egui::pos2(plot.left() - 6.0, y), Align2::RIGHT_CENTER, format!("{:.0}", nice * i as f32 / 4.0), FontId::proportional(12.0), sk::DIM);
    }
    let mut lx = plot.left();
    for (name, _, c) in series {
        p.circle_filled(egui::pos2(lx + 5.0, rect.top() + 9.0), 4.0, *c);
        let r = p.text(egui::pos2(lx + 13.0, rect.top() + 9.0), Align2::LEFT_CENTER, *name, FontId::proportional(13.0), sk::TEXT);
        lx = r.right() + 16.0;
    }
    for (_, ys, c) in series {
        if ys.len() < 2 {
            continue;
        }
        let n = ys.len() as f32 - 1.0;
        let pts: Vec<egui::Pos2> = ys.iter().enumerate().map(|(i, v)| egui::pos2(plot.left() + plot.width() * i as f32 / n, plot.bottom() - plot.height() * (v / nice).clamp(0.0, 1.0))).collect();
        if fill {
            let mut mesh = egui::Mesh::default();
            for (i, pt) in pts.iter().enumerate() {
                mesh.colored_vertex(*pt, c.gamma_multiply(0.30));
                mesh.colored_vertex(egui::pos2(pt.x, plot.bottom()), c.gamma_multiply(0.02));
                if i > 0 {
                    let k = (i * 2) as u32;
                    mesh.add_triangle(k - 2, k - 1, k);
                    mesh.add_triangle(k - 1, k + 1, k);
                }
            }
            p.add(egui::Shape::mesh(mesh));
        }
        p.add(egui::Shape::line(pts, Stroke::new(1.6, *c)));
    }
    if series.iter().all(|(_, v, _)| v.len() < 2) {
        p.text(plot.center(), Align2::CENTER_CENTER, "No data yet — the server is offline or just started", FontId::proportional(14.0), sk::DIM);
    }
}

fn accent_button(ui: &mut egui::Ui, icon: &str, text: &str, fill: Color32, enabled: bool) -> bool {
    ui.add_enabled(
        enabled,
        egui::Button::new(RichText::new(format!("{icon}  {text}")).size(16.0).color(Color32::WHITE))
            .fill(fill)
            .corner_radius(CornerRadius::same(6))
            .min_size(Vec2::new(170.0, 38.0)),
    )
    .clicked()
}

impl DashboardApp {
    /// Global egui style so every page matches the dashboard.
    fn apply_style(ctx: &egui::Context) {
        let mut style = (*ctx.global_style()).clone();
        use egui::{FontFamily, TextStyle};
        let narrow = FontFamily::Name("narrow".into());
        style.text_styles = [
            (TextStyle::Small, FontId::new(13.0, narrow.clone())),
            (TextStyle::Body, FontId::new(16.0, narrow.clone())),
            (TextStyle::Button, FontId::new(16.0, narrow.clone())),
            (TextStyle::Heading, FontId::new(22.0, FontFamily::Name("narrow_bold".into()))),
            (TextStyle::Monospace, FontId::new(13.5, FontFamily::Name("mono".into()))),
        ]
        .into();
        style.spacing.item_spacing = Vec2::new(8.0, 7.0);
        style.spacing.button_padding = Vec2::new(12.0, 6.0);
        style.spacing.interact_size.y = 30.0;
        let v = &mut style.visuals;
        v.panel_fill = sk::BG;
        v.window_fill = Color32::from_rgb(19, 20, 26);
        v.extreme_bg_color = Color32::from_rgb(12, 13, 16);
        v.faint_bg_color = Color32::from_rgb(24, 26, 32);
        v.selection.bg_fill = Color32::from_rgb(150, 30, 32);
        v.selection.stroke = Stroke::new(1.0, sk::RED);
        v.override_text_color = Some(sk::TEXT);
        for w in [&mut v.widgets.inactive, &mut v.widgets.hovered, &mut v.widgets.active, &mut v.widgets.open, &mut v.widgets.noninteractive] {
            w.corner_radius = CornerRadius::same(6);
        }
        v.widgets.inactive.weak_bg_fill = Color32::from_rgb(30, 32, 40);
        v.widgets.inactive.bg_fill = Color32::from_rgb(30, 32, 40);
        v.widgets.inactive.bg_stroke = Stroke::new(1.0, sk::BORDER);
        v.widgets.hovered.weak_bg_fill = Color32::from_rgb(42, 45, 55);
        v.widgets.hovered.bg_fill = Color32::from_rgb(42, 45, 55);
        v.widgets.hovered.bg_stroke = Stroke::new(1.0, Color32::from_rgb(70, 74, 86));
        v.widgets.active.weak_bg_fill = Color32::from_rgb(150, 30, 32);
        v.widgets.active.bg_fill = Color32::from_rgb(150, 30, 32);
        v.widgets.noninteractive.bg_stroke = Stroke::new(1.0, sk::BORDER);
        ctx.set_global_style(style);
    }

    fn page_control(&mut self, ui: &mut egui::Ui, st: &State) {
        page_title(ui, ph::GAME_CONTROLLER, "Server Control", "Start, stop and restart the server process");
        let running = st.host.srcds_pid.is_some();
        ui.columns(2, |c| {
            panel(&mut c[0], ph::POWER, "Process", |ui| {
                ui.horizontal_wrapped(|ui| {
                    if accent_button(ui, ph::PLAY, "Start Server", Color32::from_rgb(34, 140, 60), !running) { self.start_server(); }
                    if accent_button(ui, ph::STOP, "Stop Server", Color32::from_rgb(180, 36, 36), running) { self.stop_server(); }
                    if accent_button(ui, ph::ARROWS_CLOCKWISE, "Restart Server", Color32::from_rgb(28, 100, 180), running) { self.restart_server(); }
                    if accent_button(ui, ph::BROOM, "Clear Logs", Color32::from_rgb(190, 110, 20), true) { self.shared.state.lock().logs.clear(); }
                });
                ui.add_space(8.0);
                egui::Grid::new("procinfo").num_columns(2).spacing([24.0, 8.0]).show(ui, |ui| {
                    let s = self.shared.settings.read().clone();
                    kv(ui, "Server folder", s.server_dir.clone());
                    kv(ui, "Launcher", s.launcher.clone());
                    kv(ui, "Address", s.addr_display());
                    kv(ui, "srcds.exe PID", st.host.srcds_pid.map(|p| p.to_string()).unwrap_or_else(|| "not running".into()));
                    kv(ui, "CPU (one core)", format!("{:.1}%", st.host.srcds_core_pct));
                    kv(ui, "Memory", format!("{:.0} MB of 2048", st.host.srcds_mem_mb));
                    kv(ui, "RCON", if st.rcon_ok { "connected".into() } else { format!("not connected {}", st.rcon_error) });
                    kv(ui, "Server query", st.a2s.as_ref().map(|a| format!("ok · {:.0} ms", a.ping_ms)).unwrap_or_else(|| if st.host.srcds_pid.is_none() { "no answer (server not running)".to_string() } else { format!("no answer: {}", crate::config::redact_ipv4(st.a2s_error.split(" (os error").next().unwrap_or(""))) }));
                });
            });
            panel(&mut c[1], ph::CLOCK_COUNTER_CLOCKWISE, "Recent events", |ui| {
                egui::ScrollArea::vertical().max_height(420.0).show(ui, |ui| {
                    if st.events.is_empty() {
                        ui.label(RichText::new("Nothing yet").color(sk::DIM));
                    }
                    for e in st.events.iter().rev().take(60) {
                        ui.label(RichText::new(e).color(sk::TEXT));
                    }
                });
            });
        });
    }

    fn page_maps(&mut self, ui: &mut egui::Ui, st: &State, ctx: &egui::Context) {
        let game_dir = self.shared.settings.read().game_dir();
        let live = st.dash.as_ref().map(|d| d.map.clone()).unwrap_or_default();
        // Group maps by campaign (cNmK_name); everything else is "other".
        let mut by_c: std::collections::BTreeMap<u32, Vec<(u32, String)>> = Default::default();
        let mut other = Vec::new();
        for m in &self.maps {
            match parse_map(m) {
                Some((c, k)) => by_c.entry(c).or_default().push((k, m.clone())),
                None => other.push(m.clone()),
            }
        }
        for v in by_c.values_mut() {
            v.sort();
        }
        if self.selected_campaign == 0 || !by_c.contains_key(&self.selected_campaign) {
            self.selected_campaign = parse_map(&live).map(|x| x.0).filter(|c| by_c.contains_key(c)).or_else(|| by_c.keys().next().copied()).unwrap_or(1);
        }
        let cur_c = self.selected_campaign;
        let chapters = by_c.get(&cur_c).cloned().unwrap_or_default();
        if parse_map(&self.selected_map).map(|x| x.0) != Some(cur_c) {
            self.selected_map = chapters.first().map(|x| x.1.clone()).unwrap_or_default();
        }
        page_title(ui, ph::MAP_TRIFOLD, "Map Manager", &format!("{} campaigns · {} maps in the server's game files{}", by_c.len(), self.maps.len(), if live.is_empty() { String::new() } else { format!(" · live: {live}") }));

        // ---- campaign strip
        egui::ScrollArea::horizontal().id_salt("campaigns").show(ui, |ui| {
            ui.horizontal(|ui| {
                ui.spacing_mut().item_spacing.x = 10.0;
                for (c, maps) in &by_c {
                    let (rect, resp) = ui.allocate_exact_size(Vec2::new(176.0, 104.0), Sense::click());
                    let p = ui.painter();
                    let first = maps.first().map(|x| x.1.clone()).unwrap_or_default();
                    if let Some((t, src_a)) = self.assets.loading_screen(ctx, &game_dir, *c) {
                        p.image(t.id(), rect, cover_uv_at(src_a, rect.width() / rect.height(), 0.12), Color32::WHITE);
                    } else if let Some(t) = self.assets.map_image(ctx, &game_dir, &first) {
                        p.image(t.id(), rect, cover_uv(2.0, rect.width() / rect.height()), Color32::WHITE);
                    } else {
                        p.rect_filled(rect, 8.0, Color32::from_rgb(24, 26, 32));
                    }
                    let shade = egui::Rect::from_min_max(egui::pos2(rect.left(), rect.top() + 26.0), rect.max);
                    let mut mesh = egui::Mesh::default();
                    for (pt, col) in [(shade.left_top(), Color32::TRANSPARENT), (shade.right_top(), Color32::TRANSPARENT), (shade.right_bottom(), Color32::from_black_alpha(250)), (shade.left_bottom(), Color32::from_black_alpha(250))] {
                        mesh.colored_vertex(pt, col);
                    }
                    mesh.add_triangle(0, 1, 2);
                    mesh.add_triangle(0, 2, 3);
                    p.add(egui::Shape::mesh(mesh));
                    p.text(egui::pos2(rect.left() + 10.0, rect.bottom() - 34.0), Align2::LEFT_CENTER, format!("CAMPAIGN {c}"), FontId::proportional(11.5), Color32::from_rgb(255, 120, 110));
                    p.text(egui::pos2(rect.left() + 10.0, rect.bottom() - 16.0), Align2::LEFT_CENTER, campaign_name(*c), FontId::new(17.0, egui::FontFamily::Name("narrow_bold".into())), Color32::WHITE);
                    if maps.iter().any(|(_, m)| *m == live) {
                        p.text(egui::pos2(rect.right() - 8.0, rect.top() + 12.0), Align2::RIGHT_CENTER, "● LIVE", FontId::proportional(11.5), sk::GREEN);
                    }
                    let sel = *c == cur_c;
                    p.rect_stroke(rect, 8.0, Stroke::new(if sel { 2.5 } else { 1.0 }, if sel { sk::RED } else if resp.hovered() { Color32::from_gray(120) } else { sk::BORDER }), egui::StrokeKind::Inside);
                    if resp.clicked() {
                        self.selected_campaign = *c;
                        self.selected_map = maps.first().map(|x| x.1.clone()).unwrap_or_default();
                    }
                    if resp.hovered() {
                        ui.ctx().set_cursor_icon(egui::CursorIcon::PointingHand);
                    }
                }
            });
        });
        ui.add_space(10.0);

        let total = ui.available_width();
        ui.horizontal_top(|ui| {
            // ---- left: campaign banner + chapter cards
            ui.allocate_ui_with_layout(Vec2::new(total * 0.62, 900.0), Layout::top_down(Align::Min), |ui| {
                let bw = ui.available_width();
                let (banner, _) = ui.allocate_exact_size(Vec2::new(bw, 200.0), Sense::hover());
                let p = ui.painter();
                p.rect_filled(banner, 10.0, Color32::from_rgb(18, 19, 24));
                let n = chapters.len().max(1) as f32;
                let sw = banner.width() / n;
                if let Some((t, src_a)) = self.assets.loading_screen(ctx, &game_dir, cur_c) {
                    p.image(t.id(), banner, cover_uv_at(src_a, banner.width() / banner.height(), 0.18), Color32::from_gray(210));
                } else {
                for (i, (_, m)) in chapters.iter().enumerate() {
                    if let Some(t) = self.assets.map_image(ctx, &game_dir, m) {
                        let r = egui::Rect::from_min_size(egui::pos2(banner.left() + sw * i as f32, banner.top()), Vec2::new(sw, banner.height()));
                        // crop the square map shot to the slice's shape
                        let a = r.width() / r.height();
                        let (u, v) = if a >= 1.0 { (0.0, ((1.0 - 1.0 / a) / 2.0).max(0.0)) } else { (((1.0 - a) / 2.0).max(0.0), 0.0) };
                        p.image(t.id(), r, egui::Rect::from_min_max(egui::pos2(u, v), egui::pos2(1.0 - u, 1.0 - v)), Color32::from_gray(200));
                    }
                }
                }
                let mut mesh = egui::Mesh::default();
                for (pt, col) in [(banner.left_top(), Color32::from_black_alpha(220)), (egui::pos2(banner.left() + banner.width() * 0.7, banner.top()), Color32::TRANSPARENT), (egui::pos2(banner.left() + banner.width() * 0.7, banner.bottom()), Color32::TRANSPARENT), (banner.left_bottom(), Color32::from_black_alpha(220))] {
                    mesh.colored_vertex(pt, col);
                }
                mesh.add_triangle(0, 1, 2);
                mesh.add_triangle(0, 2, 3);
                p.add(egui::Shape::mesh(mesh));
                p.rect_stroke(banner, 10.0, Stroke::new(1.0, sk::BORDER), egui::StrokeKind::Inside);
                p.text(egui::pos2(banner.left() + 24.0, banner.top() + 58.0), Align2::LEFT_CENTER, format!("CAMPAIGN {cur_c}"), FontId::proportional(15.0), Color32::from_rgb(255, 120, 110));
                p.text(egui::pos2(banner.left() + 24.0, banner.top() + 98.0), Align2::LEFT_CENTER, campaign_name(cur_c).to_uppercase(), FontId::new(44.0, egui::FontFamily::Name("narrow_bold".into())), Color32::WHITE);
                p.text(egui::pos2(banner.left() + 24.0, banner.top() + 138.0), Align2::LEFT_CENTER, format!("{} chapters  ·  {}", chapters.len(), chapters.first().map(|x| x.1.as_str()).unwrap_or("")), FontId::proportional(15.0), Color32::from_gray(210));
                ui.add_space(12.0);
                ui.horizontal_wrapped(|ui| {
                    ui.spacing_mut().item_spacing = Vec2::new(12.0, 12.0);
                    let n = chapters.len().clamp(1, 5) as f32;
                    let cw = ((bw - 12.0 * n - 2.0) / n).clamp(140.0, 260.0);
                    for (k, m) in &chapters {
                        let (rect, resp) = ui.allocate_exact_size(Vec2::new(cw, cw * 0.62 + 70.0), Sense::click());
                        let sel = self.selected_map == *m;
                        let p = ui.painter();
                        p.rect_filled(rect, 10.0, if resp.hovered() { Color32::from_rgb(30, 32, 40) } else { Color32::from_rgb(20, 21, 27) });
                        let img = egui::Rect::from_min_size(rect.min + Vec2::new(8.0, 8.0), Vec2::new(cw - 16.0, cw * 0.62 - 8.0));
                        if let Some(t) = self.assets.map_image(ctx, &game_dir, m) {
                            let a = img.width() / img.height();
                            let v = ((1.0 - 1.0 / a) / 2.0).max(0.0);
                            p.image(t.id(), img, egui::Rect::from_min_max(egui::pos2(0.0, v), egui::pos2(1.0, 1.0 - v)), Color32::WHITE);
                        }
                        p.text(egui::pos2(rect.left() + 12.0, img.bottom() + 16.0), Align2::LEFT_CENTER, format!("CHAPTER {k}"), FontId::proportional(12.0), Color32::from_rgb(255, 120, 110));
                        p.text(egui::pos2(rect.left() + 12.0, img.bottom() + 38.0), Align2::LEFT_CENTER, chapter_name(cur_c, *k).unwrap_or(m.as_str()), FontId::new(19.0, egui::FontFamily::Name("narrow_bold".into())), Color32::WHITE);
                        p.text(egui::pos2(rect.left() + 12.0, img.bottom() + 58.0), Align2::LEFT_CENTER, m, FontId::proportional(12.5), sk::DIM);
                        if *m == live {
                            p.text(egui::pos2(rect.right() - 12.0, img.bottom() + 16.0), Align2::RIGHT_CENTER, "● LIVE", FontId::proportional(11.5), sk::GREEN);
                        }
                        p.rect_stroke(rect, 10.0, Stroke::new(if sel { 2.5 } else { 1.0 }, if sel { sk::RED } else { sk::BORDER }), egui::StrokeKind::Inside);
                        if resp.clicked() {
                            self.selected_map = m.clone();
                        }
                        if resp.hovered() {
                            ui.ctx().set_cursor_icon(egui::CursorIcon::PointingHand);
                        }
                    }
                });
                if !other.is_empty() {
                    ui.add_space(12.0);
                    panel(ui, ph::PUZZLE_PIECE, "Other maps", |ui| {
                        ui.horizontal_wrapped(|ui| {
                            for m in &other {
                                if ui.selectable_label(self.selected_map == *m, m).clicked() {
                                    self.selected_map = m.clone();
                                }
                            }
                        });
                    });
                }
            });

            // ---- right: dedicated preview
            ui.allocate_ui_with_layout(Vec2::new(ui.available_width(), 900.0), Layout::top_down(Align::Min), |ui| {
                panel(ui, ph::EYE, "Map preview", |ui| {
                    let m = self.selected_map.clone();
                    let w = ui.available_width();
                    if let Some(t) = self.assets.map_image(ctx, &game_dir, &m) {
                        ui.add(egui::Image::new(&t).fit_to_exact_size(Vec2::new(w, w * 0.62)).corner_radius(8));
                    }
                    ui.add_space(6.0);
                    match parse_map(&m) {
                        Some((c, k)) => {
                            ui.label(RichText::new(format!("CHAPTER {k}  ·  CAMPAIGN {c}")).size(13.0).color(Color32::from_rgb(255, 120, 110)));
                            ui.label(RichText::new(chapter_name(c, k).unwrap_or(&m)).size(28.0).strong());
                            ui.label(RichText::new(format!("{}  ·  {}", campaign_name(c), m)).color(sk::DIM));
                        }
                        None => {
                            ui.label(RichText::new(&m).size(26.0).strong());
                        }
                    }
                    if m == live && !live.is_empty() {
                        ui.label(RichText::new("● Currently loaded on the server").color(sk::GREEN));
                    }
                    ui.add_space(8.0);
                    let ok = st.rcon_ok && !m.is_empty();
                    ui.horizontal_wrapped(|ui| {
                        if accent_button(ui, ph::PLAY, "Change level", sk::RED, ok) {
                            let c = format!("changelevel {m}");
                            self.rcon(c.clone(), true);
                            self.notify(c);
                        }
                        if accent_button(ui, ph::ARROWS_CLOCKWISE, "Full reload", Color32::from_rgb(55, 60, 72), ok) {
                            let c = format!("map {m}");
                            self.rcon(c.clone(), true);
                            self.notify(c);
                        }
                    });
                    if !st.rcon_ok {
                        ui.label(RichText::new("Start the server to change maps.").color(sk::DIM));
                    }
                    ui.add_space(6.0);
                    ui.horizontal(|ui| {
                        ui.label(RichText::new(ph::MAGNIFYING_GLASS).color(sk::DIM));
                        ui.add(egui::TextEdit::singleline(&mut self.map_filter).hint_text("Jump to map…").desired_width(200.0));
                        if ui.button(format!("{} Rescan", ph::ARROWS_CLOCKWISE)).clicked() {
                            self.maps = control::list_maps(&self.shared.settings.read());
                        }
                    });
                    let f = self.map_filter.to_lowercase();
                    if !f.is_empty() {
                        for mm in self.maps.iter().filter(|x| x.contains(&f)).take(8) {
                            if ui.selectable_label(false, mm).clicked() {
                                self.selected_map = mm.clone();
                                if let Some((c, _)) = parse_map(mm) {
                                    self.selected_campaign = c;
                                }
                            }
                        }
                    }
                });
            });
        });
    }

    fn page_npcs(&mut self, ui: &mut egui::Ui, st: &State) {
        page_title(ui, ph::SKULL, "NPCs & Bots", "Live infected and bot counts, and the XPM Bot Manager");
        let d = st.dash.clone().unwrap_or_default();
        tile_row(ui, &[
            (ph::SKULL, "Common infected", format!("{}  (peak {})", d.commons, st.peak_commons), Color32::from_rgb(140, 220, 60)),
            (ph::BIOHAZARD, "Special infected", d.si_alive.to_string(), sk::YELLOW),
            (ph::FIRE, "Tanks · Witches", format!("{} · {}", d.tanks, d.witches), sk::ORANGE),
            (ph::ROBOT, "Survivor bots", d.survivor_bots.to_string(), sk::BLUE),
            (ph::CUBE, "Entities", format!("{} / {}", d.entities, d.max_entities.max(2048)), sk::PURPLE),
        ]);
        ui.columns(2, |c| {
            panel(&mut c[0], ph::CHART_LINE_UP, "Population over time", |ui| {
                let h: Vec<Sample> = st.history.iter().cloned().collect();
                chart(ui, 260.0, &[
                    ("Commons", resample(&h, 1800, 200, |s| s.commons as f32), Color32::from_rgb(140, 220, 60)),
                    ("Special infected", resample(&h, 1800, 200, |s| s.si as f32), sk::YELLOW),
                    ("Bot clients", resample(&h, 1800, 200, |s| s.bots as f32), sk::BLUE),
                ], false);
                ui.add_space(6.0);
                egui::Grid::new("si_classes").num_columns(6).spacing([22.0, 4.0]).show(ui, |ui| {
                    for (n, v) in [("Smoker", d.si_smoker), ("Boomer", d.si_boomer), ("Hunter", d.si_hunter), ("Spitter", d.si_spitter), ("Jockey", d.si_jockey), ("Charger", d.si_charger)] {
                        ui.vertical(|ui| {
                            ui.label(RichText::new(n).size(13.0).color(sk::DIM));
                            ui.label(RichText::new(v.to_string()).size(18.0).strong());
                        });
                    }
                });
            });
            panel(&mut c[1], ph::ROBOT, "XPM Bot Manager", |ui| self.bot_manager_controls(ui, st));
        });
    }

    /// Controls for xpm_botmanager.smx. Every control sends a real RCON command; values shown
    /// come back from the plugin's live status, not from these widgets.
    fn bot_manager_controls(&mut self, ui: &mut egui::Ui, st: &State) {
        let Some(b) = st.bots.clone() else {
            ui.label(RichText::new(format!("{} Bot manager not detected on this server", ph::WARNING)).color(sk::ORANGE));
            ui.label(RichText::new("No reply to xpm_bots_status. Install xpm_botmanager.smx in addons/sourcemod/plugins and run `sm plugins load xpm_botmanager` (or restart the server).").color(sk::DIM));
            return;
        };
        if !self.bm_synced {
            self.bm_survivors = b.survivor_target;
            self.bm_commons = b.common_limit;
            self.bm_specials = b.special_limit;
            self.bm_interval = b.spawn_interval;
            self.bm_min_fps = b.perf_min_fps;
            self.bm_synced = true;
        }
        egui::Grid::new("bm_live").num_columns(2).spacing([18.0, 5.0]).show(ui, |ui| {
            kv(ui, "Survivors", format!("{} bots + {} humans · target {}{}", b.survivor_bots, b.survivor_humans, b.survivor_target, if b.abm { " (via ABM)" } else { " (fallback mode)" }));
            kv(ui, "Common infected", format!("{} alive · limit {}{}", b.commons, b.common_limit_effective, if b.guard_active { format!(" (guard reduced from {})", b.common_limit) } else { String::new() }));
            kv(ui, "Special infected", format!("{} alive · cap {}", b.specials, b.special_limit));
            kv(ui, "Spawns blocked", format!("cap {} · throttle {} · class {} · allowed {}", b.blocked_cap, b.blocked_throttle, b.blocked_class, b.specials_spawned));
            kv(ui, "Server FPS", format!("{:.1} · guard floor {:.0} · guard {}", b.server_fps, b.perf_min_fps, if b.perf_guard == 1 { "on" } else { "off" }));
        });
        ui.separator();
        let mut send: Vec<String> = Vec::new();
        egui::Grid::new("bm_ctrls").num_columns(3).spacing([10.0, 8.0]).show(ui, |ui| {
            ui.add(egui::Slider::new(&mut self.bm_survivors, 1..=28).text("Survivor target"));
            if ui.button("Apply").clicked() { send.push(format!("xpm_survivor_target {}", self.bm_survivors)); }
            ui.horizontal(|ui| {
                if ui.button(format!("{} Add", ph::PLUS)).clicked() { send.push("xpm_bot_add 1".into()); self.bm_survivors = (self.bm_survivors + 1).min(28); }
                if ui.button(format!("{} Remove", ph::MINUS)).clicked() { send.push("xpm_bot_remove 1".into()); self.bm_survivors = (self.bm_survivors - 1).max(1); }
            });
            ui.end_row();
            ui.add(egui::Slider::new(&mut self.bm_commons, 0..=300).text("Common limit"));
            if ui.button("Apply").clicked() { send.push(format!("xpm_common_limit {}", self.bm_commons)); }
            ui.label("");
            ui.end_row();
            ui.add(egui::Slider::new(&mut self.bm_specials, 0..=28).text("Special cap (0 = off)"));
            if ui.button("Apply").clicked() { send.push(format!("xpm_special_limit {}", self.bm_specials)); }
            ui.label("");
            ui.end_row();
            ui.add(egui::Slider::new(&mut self.bm_interval, 0.0..=30.0).text("Spawn interval s"));
            if ui.button("Apply").clicked() { send.push(format!("xpm_spawn_interval {:.1}", self.bm_interval)); }
            ui.label("");
            ui.end_row();
            ui.add(egui::Slider::new(&mut self.bm_min_fps, 10.0..=60.0).text("Guard FPS floor"));
            if ui.button("Apply").clicked() { send.push(format!("xpm_perf_min_fps {:.0}", self.bm_min_fps)); }
            ui.label("");
            ui.end_row();
        });
        ui.add_space(4.0);
        ui.horizontal_wrapped(|ui| {
            let flip = |on: bool| if on { "0" } else { "1" };
            if ui.selectable_label(b.auto_replace == 1, format!("{} Auto-replace", ph::ARROWS_CLOCKWISE)).clicked() { send.push(format!("xpm_auto_replace {}", flip(b.auto_replace == 1))); }
            if ui.selectable_label(b.hordes == 1, format!("{} Hordes", ph::USERS_THREE)).clicked() { send.push(format!("xpm_hordes {}", flip(b.hordes == 1))); }
            if ui.selectable_label(b.perf_guard == 1, format!("{} Perf guard", ph::SHIELD_CHECK)).clicked() { send.push(format!("xpm_perf_guard {}", flip(b.perf_guard == 1))); }
        });
        ui.horizontal_wrapped(|ui| {
            if ui.button(format!("{} Force horde", ph::LIGHTNING)).clicked() { send.push("xpm_horde".into()); }
            if ui.button(format!("{} Remove commons", ph::BROOM)).clicked() { send.push("xpm_kill_commons".into()); }
            if ui.button(format!("{} Kick infected bots", ph::SIGN_OUT)).clicked() { send.push("xpm_kick_infected_bots".into()); }
        });
        ui.horizontal(|ui| {
            ui.label(RichText::new("Presets").color(sk::DIM));
            for p in ["light", "standard", "large", "max"] {
                if ui.button(p).clicked() { send.push(format!("xpm_preset {p}")); self.bm_synced = false; }
            }
        });
        ui.label(RichText::new("Changes apply live. Defaults: cfg/sourcemod/xpm_botmanager.cfg").size(13.0).color(sk::DIM));
        for c in send {
            self.rcon(c.clone(), true);
            self.notify(c);
        }
    }

    fn page_logs(&mut self, ui: &mut egui::Ui, st: &State) {
        page_title(ui, ph::SCROLL, "Logs", "Engine, SourceMod and SourceMod error logs, live");
        panel(ui, ph::FUNNEL, "Filter", |ui| {
            ui.horizontal_wrapped(|ui| {
                ui.label(RichText::new(ph::MAGNIFYING_GLASS).color(sk::DIM));
                ui.add(egui::TextEdit::singleline(&mut self.log_filter).hint_text("Search").desired_width(240.0));
                ui.separator();
                for (lbl, lv) in [("All", None), ("Info", Some(Level::Info)), ("Warnings", Some(Level::Warn)), ("Errors", Some(Level::Error))] {
                    if ui.selectable_label(self.log_level == lv, lbl).clicked() { self.log_level = lv; }
                }
                ui.separator();
                for (lbl, src) in [("All sources", None), ("Engine", Some("engine")), ("SourceMod", Some("sourcemod")), ("SM errors", Some("sm-errors"))] {
                    if ui.selectable_label(self.log_source == src, lbl).clicked() { self.log_source = src; }
                }
                ui.separator();
                ui.checkbox(&mut self.log_autoscroll, "Auto scroll");
                ui.label(RichText::new(format!("{} lines", st.logs.len())).color(sk::DIM));
            });
        });
        ui.add_space(8.0);
        egui::Frame::new().fill(Color32::from_rgb(12, 13, 16)).stroke(Stroke::new(1.0, sk::BORDER)).corner_radius(CornerRadius::same(8)).inner_margin(Margin::same(12)).show(ui, |ui| {
            let f = self.log_filter.to_lowercase();
            egui::ScrollArea::vertical().stick_to_bottom(self.log_autoscroll).auto_shrink([false, false]).max_height(560.0).show(ui, |ui| {
                for l in st.logs.iter() {
                    if self.log_level.map(|x| x != l.level).unwrap_or(false) { continue; }
                    if self.log_source.map(|x| x != l.source).unwrap_or(false) { continue; }
                    if !f.is_empty() && !l.text.to_lowercase().contains(&f) { continue; }
                    ui.label(RichText::new(format!("{} {} {}", log_display(&l.text).chars().take(14).collect::<String>().split(']').next().map(|x| format!("{x}]")).unwrap_or_default(), level_tag(l.level), log_display(&l.text).splitn(2, "] ").nth(1).map(|x| x.to_string()).unwrap_or_else(|| crate::config::redact_ipv4(&l.text)))).monospace().color(level_color(l.level)));
                }
            });
        });
    }

    fn page_statistics(&mut self, ui: &mut egui::Ui, st: &State) {
        page_title(ui, ph::CHART_LINE_UP, "Statistics", &format!("{} samples this session · CSV in {}", st.history.len(), config::history_dir().display()));
        tile_row(ui, &[
            (ph::GAUGE, "Worst server FPS", st.worst_fps.map(|x| format!("{x:.1}")).unwrap_or_else(|| "—".into()), sk::RED),
            (ph::TIMER, "Worst frame", format!("{:.0} ms", st.worst_frame_ms), sk::ORANGE),
            (ph::CPU, "Peak server CPU", format!("{:.0}% core", st.peak_core_pct), sk::BLUE),
            (ph::MEMORY, "Peak memory", format!("{:.0} MB", st.peak_mem_mb), sk::PURPLE),
            (ph::CUBE, "Peak entities", st.peak_entities.to_string(), sk::YELLOW),
            (ph::SKULL, "Peak commons", st.peak_commons.to_string(), Color32::from_rgb(140, 220, 60)),
        ]);
        ui.horizontal(|ui| {
            ui.label(RichText::new("Window").color(sk::DIM));
            for (lbl, n) in [("5 min", 150usize), ("15 min", 450), ("1 hour", 1800), ("Session", usize::MAX)] {
                if ui.selectable_label(self.history_window == n, lbl).clicked() { self.history_window = n; }
            }
        });
        ui.add_space(6.0);
        let h: Vec<Sample> = st.history.iter().cloned().collect();
        let w = self.history_window;
        let r = |f: fn(&Sample) -> f32| resample(&h, w, 240, f);
        ui.columns(2, |c| {
            panel(&mut c[0], ph::PULSE, "Server FPS & frame time", |ui| chart(ui, 190.0, &[("FPS", r(|s| s.fps), sk::GREEN), ("Frame ms", r(|s| s.frame_ms), sk::RED)], false));
            panel(&mut c[1], ph::CPU, "CPU", |ui| chart(ui, 190.0, &[("Server % of one core", r(|s| s.srcds_core_pct), sk::BLUE), ("Host CPU %", r(|s| s.host_cpu), sk::PURPLE)], false));
            c[0].add_space(10.0);
            c[1].add_space(10.0);
            panel(&mut c[0], ph::USERS, "Players & bots", |ui| chart(ui, 190.0, &[("Humans", r(|s| s.humans as f32), sk::GREEN), ("Bots", r(|s| s.bots as f32), sk::BLUE), ("Special infected", r(|s| s.si as f32), sk::RED)], false));
            panel(&mut c[1], ph::WIFI_HIGH, "Network", |ui| chart(ui, 190.0, &[("In KB/s", r(|s| s.in_kbs), sk::GREEN), ("Out KB/s", r(|s| s.out_kbs), sk::BLUE), ("Avg ping ms", r(|s| s.avg_ping), sk::ORANGE)], false));
            c[0].add_space(10.0);
            c[1].add_space(10.0);
            panel(&mut c[0], ph::SKULL, "Commons & entities", |ui| chart(ui, 190.0, &[("Commons", r(|s| s.commons as f32), sk::YELLOW), ("Entities / 10", r(|s| s.entities as f32 / 10.0), sk::PURPLE)], true));
            panel(&mut c[1], ph::MEMORY, "Server memory (MB)", |ui| chart(ui, 190.0, &[("srcds MB", r(|s| s.srcds_mem_mb), sk::PURPLE)], true));
        });
    }

    fn page_database(&mut self, ui: &mut egui::Ui) {
        page_title(ui, ph::DATABASE, "Database", "xpmod_db on MariaDB_XPM (read-only; player tokens are never shown)");
        let rep = self.db.lock().clone();
        let busy = *self.db_busy.lock();
        ui.horizontal(|ui| {
            if ui.add_enabled(!busy, egui::Button::new(format!("{} Refresh", ph::ARROWS_CLOCKWISE))).clicked() { self.fetch_db(); }
            if busy { ui.spinner(); }
            if let Some(r) = &rep { ui.label(RichText::new(format!("fetched {}", r.fetched_at)).color(sk::DIM)); }
        });
        ui.add_space(6.0);
        let Some(r) = rep else { ui.label("Loading…"); return; };
        if !r.ok {
            panel(ui, ph::WARNING, "Database error", |ui| {
                ui.label(RichText::new(&r.error).color(sk::RED));
                ui.label(RichText::new(format!("Endpoint (from databases.cfg): {}", r.endpoint)).color(sk::DIM));
            });
            return;
        }
        tile_row(ui, &[
            (ph::DATABASE, "Server", r.server_version.clone(), sk::BLUE),
            (ph::PLUG, "Endpoint", r.endpoint.clone(), sk::DIM),
            (ph::CLOCK, "Event scheduler", r.event_scheduler.clone(), if r.event_scheduler.eq_ignore_ascii_case("ON") { sk::GREEN } else { sk::ORANGE }),
            (ph::USERS, "Registered players", r.users.to_string(), sk::YELLOW),
        ]);
        ui.columns(2, |c| {
            panel(&mut c[0], ph::TABLE, "Tables & views", |ui| {
                egui::ScrollArea::vertical().id_salt("dbt").max_height(260.0).show(ui, |ui| {
                    egui::Grid::new("dbtables").striped(true).num_columns(3).spacing([18.0, 5.0]).show(ui, |ui| {
                        for (n, t, rows) in &r.tables { ui.label(n); ui.label(RichText::new(t).color(sk::DIM)); ui.label(rows.to_string()); ui.end_row(); }
                    });
                });
            });
            panel(&mut c[1], ph::PROHIBIT, "Recent bans", |ui| table(ui, "bans", &r.ban_columns, &r.recent_bans));
        });
        ui.add_space(10.0);
        panel(ui, ph::TROPHY, "Top players by XP", |ui| table(ui, "top", &r.top_columns, &r.top_players));
    }

    fn page_diagnostics(&mut self, ui: &mut egui::Ui, st: &State) {
        let findings = diagnostics::evaluate(st, &self.shared.settings.read());
        page_title(ui, ph::STETHOSCOPE, "Diagnostics", "Live checks over telemetry, logs, config files and the Windows crash log");
        let cnt = |s: Severity| findings.iter().filter(|f| f.severity == s).count();
        tile_row(ui, &[
            (ph::WARNING_OCTAGON, "Critical", cnt(Severity::Critical).to_string(), sk::RED),
            (ph::WARNING, "Warnings", cnt(Severity::Warning).to_string(), sk::ORANGE),
            (ph::INFO, "Info", cnt(Severity::Info).to_string(), sk::BLUE),
            (ph::BUG, "Crash records", st.crashes.len().to_string(), sk::PURPLE),
        ]);
        for f in &findings {
            let (col, tag, icon) = match f.severity {
                Severity::Critical => (sk::RED, "CRITICAL", ph::WARNING_OCTAGON),
                Severity::Warning => (sk::ORANGE, "WARNING", ph::WARNING),
                Severity::Info => (sk::BLUE, "INFO", ph::INFO),
                Severity::Ok => (sk::GREEN, "OK", ph::CHECK_CIRCLE),
            };
            let resp = egui::Frame::new().fill(Color32::from_rgb(19, 20, 26)).stroke(Stroke::new(1.0, sk::BORDER)).corner_radius(CornerRadius::same(8)).inner_margin(Margin { left: 18, right: 14, top: 10, bottom: 10 }).show(ui, |ui| {
                ui.set_width(ui.available_width());
                ui.horizontal(|ui| {
                    ui.label(RichText::new(icon).size(18.0).color(col));
                    ui.label(RichText::new(tag).strong().color(col));
                    ui.label(RichText::new(f.area).color(sk::DIM));
                    ui.label(RichText::new(&f.title).strong());
                });
                ui.label(RichText::new(&f.evidence).color(sk::TEXT));
                if !f.fix.is_empty() { ui.label(RichText::new(format!("{}  {}", ph::WRENCH, f.fix)).color(sk::DIM)); }
            });
            let r = resp.response.rect;
            ui.painter().rect_filled(egui::Rect::from_min_size(r.min, Vec2::new(4.0, r.height())), CornerRadius { nw: 8, sw: 8, ne: 0, se: 0 }, col);
            ui.add_space(6.0);
        }
        ui.add_space(6.0);
        panel(ui, ph::BUG, &format!("srcds crash records ({})", st.crashes.len()), |ui| {
            if st.crashes.is_empty() { ui.label(RichText::new("None recorded").color(sk::DIM)); }
            for c in &st.crashes { ui.label(RichText::new(format!("{}  {}", c.when, c.detail)).monospace()); }
        });
    }

    fn page_settings(&mut self, ui: &mut egui::Ui) {
        // never show the Windows account name: the profile folder is written as %USERPROFILE%
        let mut saved = config::settings_path().display().to_string();
        if let Ok(home) = std::env::var("USERPROFILE") { if !home.is_empty() { saved = saved.replace(&home, "%USERPROFILE%"); } }
        page_title(ui, ph::GEAR, "Settings", &format!("Saved to {saved}"));
        panel(ui, ph::HARD_DRIVES, "Server", |ui| {
            let s = &mut self.settings_edit;
            egui::Grid::new("settings").num_columns(2).spacing([16.0, 10.0]).show(ui, |ui| {
                ui.label("Server folder (contains srcds.exe)"); ui.add(egui::TextEdit::singleline(&mut s.server_dir).desired_width(420.0)); ui.end_row();
                ui.label("Launcher (.bat in that folder)"); ui.add(egui::TextEdit::singleline(&mut s.launcher).desired_width(420.0)); ui.end_row();
                ui.label("Host (blank = this PC's LAN IP)"); ui.add(egui::TextEdit::singleline(&mut s.host).desired_width(420.0)); ui.end_row();
                ui.label("Port"); ui.add(egui::DragValue::new(&mut s.port).range(1..=65535)); ui.end_row();
                ui.label("Poll interval (seconds)"); ui.add(egui::Slider::new(&mut s.poll_secs, 0.5..=10.0)); ui.end_row();
                ui.label("Record telemetry CSV"); ui.checkbox(&mut s.record_history, ""); ui.end_row();
                ui.label("Hidden server console"); ui.checkbox(&mut s.headless_console, "srcds runs without its own window; live output and commands on the Advanced page"); ui.end_row();
            });
        });
        ui.add_space(10.0);
        panel(ui, ph::IMAGE, "Appearance", |ui| {
            let s = &mut self.settings_edit;
            egui::Grid::new("settings2").num_columns(2).spacing([16.0, 10.0]).show(ui, |ui| {
                ui.label("Art folder"); ui.add(egui::TextEdit::singleline(&mut s.icon_dir).desired_width(420.0)); ui.end_row();
                ui.label("Wallpaper folder (.mp4, restart to apply)"); ui.add(egui::TextEdit::singleline(&mut s.wallpaper_dir).desired_width(420.0)); ui.end_row();
            });
            ui.label(RichText::new(format!("Wallpaper: {}", self.wallpaper.status())).color(sk::DIM));
            ui.label(RichText::new("Art folder drop-ins: NPCS_entities.png (NPC card), sidebar.png (sidebar), survivors.png (header banner).").color(sk::DIM));
        });
        ui.add_space(10.0);
        ui.horizontal(|ui| {
            if accent_button(ui, ph::FLOPPY_DISK, "Save", sk::RED, true) {
                *self.shared.settings.write() = self.settings_edit.clone();
                self.settings_msg = match self.settings_edit.save() { Ok(()) => "Saved.".into(), Err(e) => format!("Save failed: {e}") };
                self.maps = control::list_maps(&self.settings_edit);
            }
            if ui.button(format!("{} Install / patch server (Left 255 Dead)", ph::WRENCH)).clicked() {
                self.settings_msg = match control::run_installer(&self.settings_edit) {
                    Ok(p) => format!("Installer started: {}", p.display()),
                    Err(e) => format!("Installer: {e:#}"),
                };
            }
            if ui.button(format!("{} Join with my game", ph::GAME_CONTROLLER))
                .on_hover_text("Starts your Left 4 Dead 2 with -insecure (VAC off), loads the client patch for more than 32 slots and connects to this server")
                .clicked()
            {
                self.settings_msg = match control::join_game(&self.settings_edit) {
                    Ok(p) => format!("Join script started: {}", p.display()),
                    Err(e) => format!("Join: {e:#}"),
                };
            }
            ui.label(RichText::new(&self.settings_msg).color(sk::GREEN));
        });
        ui.label(RichText::new("RCON password and database login are read from the server's own server.cfg and databases.cfg; they are never stored here.").color(sk::DIM));
    }

    fn page_advanced(&mut self, ui: &mut egui::Ui, st: &State) {
        page_title(ui, ph::TERMINAL_WINDOW, "Server Console", "Live srcds output (console.log) · commands run over RCON");
        let headless = self.shared.settings.read().headless_console;
        ui.horizontal(|ui| {
            let (srv, sc) = match st.host.srcds_pid { Some(pid) => (format!("{} srcds running · PID {pid}{}", ph::CIRCLE, if headless { " · hidden console" } else { "" }), sk::GREEN), None => (format!("{} srcds not running", ph::CIRCLE), sk::DIM) };
            ui.label(RichText::new(srv).color(sc));
            ui.add_space(16.0);
            ui.label(RichText::new(if st.rcon_ok { format!("{} RCON connected", ph::CHECK_CIRCLE) } else { format!("{} RCON not connected — commands wait until it connects", ph::WARNING) }).color(if st.rcon_ok { sk::GREEN } else { sk::ORANGE }));
        });
        ui.add_space(6.0);
        egui::Frame::new().fill(Color32::from_rgb(12, 13, 16)).stroke(Stroke::new(1.0, sk::BORDER)).corner_radius(CornerRadius::same(8)).inner_margin(Margin::same(12)).show(ui, |ui| {
            let console: Vec<String> = self.shared.console.lock().clone();
            egui::ScrollArea::vertical().stick_to_bottom(true).max_height(520.0).auto_shrink([false, false]).show(ui, |ui| {
                for l in console.iter().rev().take(2000).collect::<Vec<_>>().into_iter().rev() {
                    let low = l.to_ascii_lowercase();
                    let col = if l.starts_with(']') { sk::YELLOW }
                        else if low.contains("error") || low.contains("failed") || low.contains("crash") { sk::RED }
                        else if low.contains("warning") || low.contains("refused") { sk::ORANGE }
                        else if l.starts_with("[XPM") || l.starts_with("[SM]") || l.starts_with("[AUTOPILOT]") { sk::BLUE }
                        else { Color32::from_rgb(210, 212, 218) };
                    let shown = crate::config::redact_ipv4(&if l.starts_with("L ") { log_display(l) } else { l.clone() });   // "L 12/10/2026 - 11:53:21: x" -> "[11:53:21] x"
                    ui.label(RichText::new(shown).monospace().size(13.0).color(col));
                }
            });
        });
        ui.add_space(8.0);
        ui.horizontal(|ui| {
            ui.label(RichText::new(ph::CARET_RIGHT).color(sk::RED));
            let r = ui.add(egui::TextEdit::singleline(&mut self.console_input).font(egui::TextStyle::Monospace).desired_width(ui.available_width() - 200.0).hint_text("status · sm plugins list · xpm_bots_status · changelevel c5m5_bridge"));
            let send = ui.button(format!("{} Send", ph::PAPER_PLANE_RIGHT)).clicked() || (r.lost_focus() && ui.input(|i| i.key_pressed(egui::Key::Enter)));
            if send && !self.console_input.trim().is_empty() {
                let c = self.console_input.trim().to_string();
                self.rcon(c, true);
                self.console_input.clear();
                r.request_focus();
            }
            if ui.button("Clear").clicked() { self.shared.console.lock().clear(); }
        });
    }

    fn page_about(&mut self, ui: &mut egui::Ui) {
        page_title(ui, ph::INFO, "About", "XPM Dashboard v1.0.0");
        panel(ui, ph::INFO, "Where the data comes from", |ui| {
            for (i, t) in [
                (ph::CPU, "Host: CPU, RAM and disk via sysinfo; GPU via NVIDIA NVML; power plan via powercfg."),
                (ph::HARD_DRIVES, "Server: RCON `stats`, `xpm_dash` (xpm_dashboard plugin) and `xpm_bots_status` (bot manager), plus A2S queries."),
                (ph::SCROLL, "Logs: the server's own engine and SourceMod log files. Crashes: Windows Application event log."),
                (ph::IMAGE, "Map images are decoded locally from the server's VPK files; icons are Phosphor (MIT)."),
                (ph::FILE_CSV, "Telemetry CSV is written to the history folder each poll."),
            ] {
                ui.horizontal(|ui| {
                    ui.label(RichText::new(i).size(18.0).color(sk::RED));
                    ui.label(t);
                });
            }
            ui.label(RichText::new(format!("History: {}", config::history_dir().display())).color(sk::DIM));
        });
    }
}

/// "c5m2_park" -> (5, 2)
fn parse_map(m: &str) -> Option<(u32, u32)> {
    let rest = m.strip_prefix('c')?;
    let mpos = rest.find('m')?;
    let c: u32 = rest[..mpos].parse().ok()?;
    let after = &rest[mpos + 1..];
    let end = after.find('_').unwrap_or(after.len());
    let k: u32 = after[..end].parse().ok()?;
    Some((c, k))
}

const CAMPAIGNS: &[(u32, &str, &[&str])] = &[
    (1, "Dead Center", &["Hotel", "Streets", "Mall", "Atrium"]),
    (2, "Dark Carnival", &["Highway", "Fairground", "Coaster", "Barns", "Concert"]),
    (3, "Swamp Fever", &["Plank Country", "Swamp", "Shanty Town", "Plantation"]),
    (4, "Hard Rain", &["Milltown", "Sugar Mill", "Mill Escape", "Return to Town", "Town Escape"]),
    (5, "The Parish", &["Waterfront", "Park", "Cemetery", "Quarter", "Bridge"]),
    (6, "The Passing", &["Riverbank", "Underground", "Port"]),
    (7, "The Sacrifice", &["Docks", "Barge", "Port"]),
    (8, "No Mercy", &["Apartments", "Subway", "Sewer", "Hospital", "Rooftop"]),
    (9, "Crash Course", &["Alleys", "Truck Depot"]),
    (10, "Death Toll", &["Turnpike", "Drains", "Church", "Town", "Boathouse"]),
    (11, "Dead Air", &["Greenhouse", "Crane", "Construction Site", "Terminal", "Runway"]),
    (12, "Blood Harvest", &["Woods", "Tunnel", "Bridge", "Train Station", "Farmhouse"]),
    (13, "Cold Stream", &["Alpine Creek", "South Pine Stream", "Memorial Bridge", "Cut-throat Creek"]),
    (14, "The Last Stand", &["Junkyard", "Lighthouse"]),
];

fn campaign_name(c: u32) -> &'static str {
    CAMPAIGNS.iter().find(|x| x.0 == c).map(|x| x.1).unwrap_or("Campaign")
}

fn chapter_name(c: u32, k: u32) -> Option<&'static str> {
    CAMPAIGNS.iter().find(|x| x.0 == c).and_then(|x| x.2.get(k as usize - 1).copied())
}


/// UV rect that fills a target of aspect `dst` with a source shown at aspect `src` (centre crop, like CSS cover).
fn cover_uv(src: f32, dst: f32) -> egui::Rect {
    cover_uv_at(src, dst, 0.5)
}

/// Like cover_uv, but `anchor` (0 = top, 0.5 = centre, 1 = bottom) picks which part of a too-tall
/// source is kept. Loading screens have their title logo at the bottom, so the art is anchored high.
fn cover_uv_at(src: f32, dst: f32, anchor: f32) -> egui::Rect {
    if dst > src {
        let keep = src / dst;
        let v0 = (1.0 - keep) * anchor.clamp(0.0, 1.0);
        egui::Rect::from_min_max(egui::pos2(0.0, v0), egui::pos2(1.0, v0 + keep))
    } else {
        let u = ((1.0 - dst / src) / 2.0).max(0.0);
        egui::Rect::from_min_max(egui::pos2(u, 0.0), egui::pos2(1.0 - u, 1.0))
    }
}
