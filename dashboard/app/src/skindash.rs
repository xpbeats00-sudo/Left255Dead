// Included into app.rs: the Dashboard page drawn on the mockup grid.
impl DashboardApp {
    fn skin_dashboard(&mut self, ui: &mut egui::Ui, p: &egui::Painter, g: &Grid, st: &State) {
        let ctx = ui.ctx().clone();
        let hist: Vec<Sample> = st.history.iter().cloned().collect();
        let d = st.dash.clone().unwrap_or_default();
        let lbl = Color32::from_rgb(205, 205, 210);
        let game_dir = self.shared.settings.read().game_dir();

        // ---------------- Server Information
        sk::card(p, g, 208.0, 127.0, 562.0, 338.0);
        sk::card_title(p, g, ph::HARD_DRIVES, 220.0, 151.0, "Server Information");
        let map = if d.map.is_empty() { st.a2s.as_ref().map(|a| a.map.clone()).unwrap_or_default() } else { d.map.clone() };
        if let Some(t) = self.assets.map_image(&ctx, &game_dir, &map) {
            let r = g.r(209.0, 171.0, 340.0, 337.0);
            let u = ((1.0 - r.width() / r.height()) / 2.0).max(0.0);
            p.image(t.id(), r, egui::Rect::from_min_max(egui::pos2(u, 0.0), egui::pos2(1.0 - u, 1.0)), Color32::WHITE);
        }
        let maxp = st.a2s.as_ref().map(|a| a.max_players as i32).filter(|x| *x > 0).unwrap_or(d.maxclients);
        let mode = {
            let mut c = d.mode.chars();
            c.next().map(|f| f.to_uppercase().collect::<String>() + c.as_str()).unwrap_or_default()
        };
        let online = st.dash.is_some() || st.a2s.is_some();
        let rows = [
            ("Server Name:", st.a2s.as_ref().map(|a| a.name.clone()).unwrap_or_else(|| d.host.clone())),
            ("Game Map:", map.clone()),
            ("Game Mode:", mode),
            ("Players:", if online { format!("{} / {}", d.humans, maxp) } else { String::new() }),
            ("Bots:", if online { d.bots.to_string() } else { String::new() }),
            ("Tick Rate:", if d.tickrate > 0.0 { format!("{:.0}", d.tickrate) } else { String::new() }),
            ("Net Rate:", if d.net_rate > 0 { d.net_rate.to_string() } else { "—".into() }),
        ];
        for (i, (k, v)) in rows.iter().enumerate() {
            let y = [185.0, 209.0, 234.0, 258.0, 280.0, 302.0, 324.0][i];
            sk::text(p, g, 353.0, y, Align2::LEFT_CENTER, k, 15.5, "narrow", lbl);
            let (v, c) = if v.is_empty() { ("—".to_string(), sk::DIM) } else { (v.clone(), sk::TEXT) };
            sk::text_clip(p, g, 447.0, y, v, 15.5, "narrow", c, 106.0);
        }

        // ---------------- System Specs
        sk::card(p, g, 572.0, 127.0, 929.0, 338.0);
        sk::card_title(p, g, ph::CPU, 580.0, 151.0, "System Specs");
        let h = &st.host;
        let bar = |y: f32, frac: f32, col: Color32| {
            p.rect_filled(g.r(733.0, y, 915.0, y + 5.0), 2.0, Color32::from_rgb(30, 30, 36));
            p.rect_filled(g.r(733.0, y, 733.0 + 182.0 * frac.clamp(0.0, 1.0), y + 5.0), 2.0, col);
        };
        let short = |s: &str, n: usize| -> String { s.replace("(R)", "").replace("(TM)", "").replace("  ", " ").chars().take(n).collect() };
        sk::text(p, g, 584.0, 187.0, Align2::LEFT_CENTER, "CPU:", 16.0, "narrow", sk::TEXT);
        sk::text_clip(p, g, 584.0, 205.0, short(&h.cpu_name, 40), 16.0, "narrow", sk::TEXT, 165.0);
        sk::text(p, g, 805.0, 196.0, Align2::RIGHT_CENTER, "Usage:", 16.0, "narrow", sk::TEXT);
        sk::text(p, g, 846.0, 190.0, Align2::LEFT_CENTER, format!("{} threads", h.cores), 12.5, "narrow", sk::YELLOW);
        sk::text(p, g, 846.0, 206.0, Align2::LEFT_CENTER, format!("{:.0}%", h.cpu_pct), 13.0, "narrow", sk::GREEN);
        bar(221.0, h.cpu_pct / 100.0, sk::GREEN);
        sk::text(p, g, 584.0, 244.0, Align2::LEFT_CENTER, "GPU:", 16.0, "narrow", sk::TEXT);
        sk::text(p, g, 805.0, 252.0, Align2::RIGHT_CENTER, "Usage:", 16.0, "narrow", sk::TEXT);
        match &h.gpu {
            Some(gpu) => {
                sk::text_clip(p, g, 584.0, 261.0, short(&gpu.name.replace("NVIDIA GeForce ", "NVIDIA "), 40), 16.0, "narrow", sk::TEXT, 165.0);
                sk::text(p, g, 846.0, 246.0, Align2::LEFT_CENTER, format!("{:.1}/{:.0} GB · {:.0}°C", gpu.mem_used_mb / 1024.0, gpu.mem_total_mb / 1024.0, gpu.temp_c), 12.5, "narrow", sk::YELLOW);
                sk::text(p, g, 846.0, 262.0, Align2::LEFT_CENTER, format!("{:.0}%", gpu.util_pct), 13.0, "narrow", sk::GREEN);
                bar(276.0, gpu.util_pct / 100.0, sk::GREEN);
            }
            None => {
                sk::text(p, g, 584.0, 261.0, Align2::LEFT_CENTER, "not available", 16.0, "narrow", sk::DIM);
                bar(276.0, 0.0, sk::GREEN);
            }
        }
        let ram = h.ram_used_mb / h.ram_total_mb.max(1.0);
        sk::text(p, g, 584.0, 297.0, Align2::LEFT_CENTER, "RAM:", 16.0, "narrow", sk::TEXT);
        sk::text(p, g, 584.0, 314.0, Align2::LEFT_CENTER, format!("{:.1} / {:.1} GB", h.ram_used_mb / 1024.0, h.ram_total_mb / 1024.0), 16.0, "narrow", sk::TEXT);
        sk::text(p, g, 805.0, 303.0, Align2::RIGHT_CENTER, "Usage:", 16.0, "narrow", sk::TEXT);
        sk::text(p, g, 846.0, 297.0, Align2::LEFT_CENTER, format!("srcds {:.0} MB", h.srcds_mem_mb), 12.5, "narrow", sk::YELLOW);
        sk::text(p, g, 846.0, 313.0, Align2::LEFT_CENTER, format!("{:.0}%", ram * 100.0), 13.0, "narrow", sk::GREEN);
        bar(326.0, ram, sk::PURPLE);

        // ---------------- Server Performance
        sk::card(p, g, 940.0, 127.0, 1307.0, 338.0);
        sk::card_title(p, g, ph::PULSE, 948.0, 151.0, "Server Performance");
        let fps = st.stats.as_ref().map(|s| s.fps).unwrap_or(0.0);
        let fps_txt = if st.stats.is_some() { format!("{fps:.1}") } else { "—".to_string() };
        let tick = if d.tickrate > 0.0 { d.tickrate } else { 30.0 };
        let fcol = if fps <= 0.0 { sk::DIM } else if fps < tick { sk::RED } else { sk::GREEN };
        let r = sk::text(p, g, 966.0, 200.0, Align2::LEFT_CENTER, fps_txt.clone(), 46.0, "narrow_bold", fcol);
        p.text(egui::pos2(r.right() + 8.0 * g.s, g.p(0.0, 204.0).y), Align2::LEFT_CENTER, "FPS", g.f(32.0, "narrow_bold"), fcol);
        p.line_segment([g.p(1133.0, 180.0), g.p(1133.0, 222.0)], Stroke::new(1.0, sk::BORDER));
        sk::text(p, g, 1178.0, 187.0, Align2::LEFT_CENTER, "Frame Time", 15.0, "narrow", lbl);
        sk::text(p, g, 1178.0, 210.0, Align2::LEFT_CENTER, if fps > 0.0 { format!("{:.1} ms", 1000.0 / fps) } else { "—".into() }, 23.0, "narrow", sk::TEXT);
        // Scale to the tick rate: a server at its tick rate fills the chart, not 30% of a 0..100 axis.
        let fmax = (tick * 1.1).max(10.0);
        for (t, y) in [(format!("{:.0}", fmax), 251.0), (format!("{:.0}", fmax / 2.0), 288.0), ("0".to_string(), 324.0)] {
            sk::text(p, g, 975.0, y, Align2::RIGHT_CENTER, t, 13.0, "narrow", sk::DIM);
        }
        let fps_s = resample(&hist, 300, 120, |s| s.fps / fmax);
        sk::chart(p, g, (992.0, 251.0, 1295.0, 324.0), &[(&fps_s, sk::GREEN)], true, &[0.0, 0.5, 1.0]);

        // ---------------- NPCs & Entities
        sk::card(p, g, 1318.0, 127.0, 1660.0, 338.0);
        match (self.npc_art(&ctx), &self.skin) {
            (Some(t), _) => {
                let size = t.resolution_vec2();
                let w = (206.0 * size.x / size.y).min(175.0);
                p.image(t.id(), g.r(1658.0 - w, 130.0, 1658.0, 336.0), egui::Rect::from_min_max(egui::Pos2::ZERO, egui::pos2(1.0, 1.0)), Color32::WHITE);
            }
            (None, Some(s)) => sk::image(p, s.tex("npc_art"), g.r(1515.0, 128.0, 1661.0, 338.0)),
            _ => {}
        }
        sk::card_title(p, g, ph::SKULL, 1326.0, 151.0, "NPCs & Entities");
        let npc_rows = [("Common Infected:", d.commons, Color32::from_rgb(140, 220, 60)), ("Special Infected:", d.si_alive, sk::YELLOW), ("Survivor Bots:", d.survivor_bots, sk::YELLOW), ("Total Entities:", d.entities, Color32::from_rgb(240, 190, 40))];
        for (i, (k, v, col)) in npc_rows.iter().enumerate() {
            let y = [190.0, 220.0, 251.0, 282.0][i];
            sk::text(p, g, 1329.0, y, Align2::LEFT_CENTER, k, 18.5, "narrow", sk::TEXT);
            let (txt, c) = if st.dash.is_some() { (thousands(*v), *col) } else { ("—".to_string(), sk::DIM) };
            sk::text(p, g, 1470.0, y, Align2::LEFT_CENTER, txt, 19.0, "narrow_bold", c);
        }
        sk::text(p, g, 1329.0, 318.0, Align2::LEFT_CENTER, format!("Tanks {} · Witches {} · Bots {}", d.tanks, d.witches, d.bots), 13.5, "narrow", sk::DIM);

        // ---------------- Player List
        sk::card(p, g, 208.0, 348.0, 712.0, 690.0);
        let humans = st.players.iter().filter(|x| !x.bot).count();
        sk::card_title(p, g, ph::USERS, 219.0, 372.0, &format!("Player List ({humans}/{maxp})"));
        let sr = g.r(517.0, 358.0, 698.0, 385.0);
        p.rect_filled(sr, 3.0, Color32::from_rgb(12, 12, 15));
        p.rect_stroke(sr, 3.0, Stroke::new(1.0, sk::BORDER), egui::StrokeKind::Inside);
        let te = egui::TextEdit::singleline(&mut self.player_filter).frame(egui::Frame::NONE).hint_text("Search players...").font(g.f(15.0, "narrow")).text_color(sk::TEXT);
        ui.put(g.r(524.0, 361.0, 696.0, 383.0), te);
        for (t, x) in [("#", 233.0), ("Name", 278.0), ("Team", 436.0), ("Score", 518.0), ("Health", 585.0), ("Ping", 651.0)] {
            sk::text(p, g, x, 404.0, Align2::LEFT_CENTER, t, 14.5, "narrow", lbl);
        }
        let f = self.player_filter.to_lowercase();
        let mut list: Vec<&crate::model::Player> = st.players.iter().filter(|x| f.is_empty() || x.name.to_lowercase().contains(&f)).collect();
        list.sort_by(|a, b| a.bot.cmp(&b.bot).then(b.frags.cmp(&a.frags)));
        let per = 10usize;
        let pages = list.len().div_ceil(per).max(1);
        self.player_page = self.player_page.min(pages - 1);
        let table = g.r(216.0, 415.0, 700.0, 656.0);
        if ui.interact(table, ui.scope_id().with("ptable"), Sense::hover()).hovered() {
            let dy = ui.input(|i| i.smooth_scroll_delta.y);
            if dy < 0.0 && self.player_page + 1 < pages { self.player_page += 1; }
            if dy > 0.0 && self.player_page > 0 { self.player_page -= 1; }
        }
        let start = self.player_page * per;
        for (i, pl) in list.iter().skip(start).take(per).enumerate() {
            let y = 427.0 + i as f32 * 24.3;
            let rank = start + i + 1;
            let row = g.r(216.0, y - 12.0, 696.0, y + 12.0);
            if rank == 1 {
                p.rect_filled(row, 0.0, sk::ROW_SEL);
            } else if i % 2 == 1 {
                p.rect_filled(row, 0.0, Color32::from_rgb(15, 15, 18));
            }
            sk::text(p, g, 236.0, y, Align2::CENTER_CENTER, rank, 16.0, "narrow", sk::TEXT);
            if rank == 1 {
                sk::text(p, g, 253.0, 427.0, Align2::CENTER_CENTER, ph::CROWN_SIMPLE, 15.0, "narrow", sk::YELLOW);
            }
            let nm: String = pl.name.chars().take(18).collect();
            sk::text(p, g, 269.0, y, Align2::LEFT_CENTER, nm, 16.0, if rank == 1 { "narrow_bold" } else { "narrow" }, if pl.bot { Color32::from_rgb(170, 170, 178) } else { sk::TEXT });
            let (tn, tc) = match pl.team { 2 => ("Survivor", sk::TEAM_BLUE), 3 => ("Infected", sk::RED), 1 => ("Spectator", sk::DIM), _ => ("—", sk::DIM) };
            sk::text(p, g, 423.0, y, Align2::LEFT_CENTER, tn, 16.0, "narrow", tc);
            sk::text(p, g, 506.0, y, Align2::LEFT_CENTER, pl.frags, 16.0, "narrow", sk::TEXT);
            sk::text(p, g, 600.0, y, Align2::CENTER_CENTER, pl.health, 16.0, "narrow", if pl.alive && pl.health < 40 { sk::RED } else { sk::TEXT });
            let (pt, pc) = if pl.bot { ("BOT".to_string(), sk::DIM) } else { (format!("{:.0}", pl.ping_ms), if pl.ping_ms < 50.0 { sk::GREEN } else if pl.ping_ms < 100.0 { sk::YELLOW } else { sk::ORANGE }) };
            sk::text(p, g, 663.0, y, Align2::CENTER_CENTER, pt, 16.0, "narrow", pc);
        }
        if list.is_empty() {
            sk::text(p, g, 456.0, 520.0, Align2::CENTER_CENTER, if st.dash.is_none() { "No live data — server offline or xpm_dashboard plugin missing" } else { "No players" }, 15.0, "narrow", sk::DIM);
        }
        p.rect_filled(g.r(698.0, 416.0, 704.0, 652.0), 3.0, Color32::from_rgb(22, 22, 26));
        let th = 236.0 / pages as f32;
        let ty = 416.0 + th * self.player_page as f32;
        p.rect_filled(g.r(698.0, ty, 704.0, ty + th), 3.0, Color32::from_rgb(70, 70, 80));
        let shown_to = (start + per).min(list.len());
        sk::text(p, g, 223.0, 671.0, Align2::LEFT_CENTER, format!("Showing {} - {} of {} players", if list.is_empty() { 0 } else { start + 1 }, shown_to, list.len()), 15.0, "narrow", lbl);
        let prev = self.click(ui, g.r(656.0, 660.0, 676.0, 682.0), "pprev");
        let next = self.click(ui, g.r(680.0, 660.0, 700.0, 682.0), "pnext");
        sk::text(p, g, 666.0, 670.0, Align2::CENTER_CENTER, "‹", 24.0, "narrow", if self.player_page > 0 { sk::BLUE } else { Color32::from_gray(70) });
        sk::text(p, g, 690.0, 670.0, Align2::CENTER_CENTER, "›", 24.0, "narrow", if self.player_page + 1 < pages { sk::BLUE } else { Color32::from_gray(70) });
        if prev.clicked() && self.player_page > 0 { self.player_page -= 1; }
        if next.clicked() && self.player_page + 1 < pages { self.player_page += 1; }

        // ---------------- Live Statistics
        sk::card(p, g, 722.0, 348.0, 1200.0, 690.0);
        sk::card_title(p, g, ph::CHART_LINE_UP, 732.0, 372.0, "Live Statistics");
        let windows = [("5 Min", 150usize), ("15 Min", 450), ("1 Hour", 1800), ("Session", usize::MAX)];
        let cur = windows.iter().find(|w| w.1 == self.history_window).map(|w| w.0).unwrap_or("1 Hour");
        let dd = g.r(1105.0, 360.0, 1188.0, 385.0);
        p.rect_filled(dd, 3.0, Color32::from_rgb(14, 14, 17));
        p.rect_stroke(dd, 3.0, Stroke::new(1.0, sk::BORDER), egui::StrokeKind::Inside);
        sk::text(p, g, 1114.0, 372.0, Align2::LEFT_CENTER, cur, 15.5, "narrow", sk::TEXT);
        p.add(egui::Shape::convex_polygon(vec![g.p(1170.0, 369.0), g.p(1180.0, 369.0), g.p(1175.0, 375.0)], sk::TEXT, Stroke::NONE));
        if self.click(ui, dd, "window").clicked() {
            let i = windows.iter().position(|w| w.0 == cur).unwrap_or(2);
            self.history_window = windows[(i + 1) % windows.len()].1;
        }
        let core = st.host.srcds_core_pct;
        sk::dial(p, g, 809.0, 455.0, 52.0, core / 100.0, sk::BLUE, &format!("{core:.0}%"), "", "CPU Usage");
        sk::dial(p, g, 959.0, 453.0, 52.0, fps / tick, sk::GREEN, &fps_txt, "", "FPS");
        sk::dial(p, g, 1109.0, 455.0, 52.0, st.host.srcds_mem_mb / 2048.0, sk::PURPLE, &format!("{:.0}", st.host.srcds_mem_mb), "MB", "Memory");
        sk::text(p, g, 736.0, 546.0, Align2::LEFT_CENTER, "CPU / FPS History", 16.5, "narrow", sk::TEXT);
        p.circle_filled(g.p(1061.0, 546.0), 4.5 * g.s, sk::BLUE);
        sk::text(p, g, 1072.0, 546.0, Align2::LEFT_CENTER, "CPU", 15.0, "narrow", sk::TEXT);
        p.circle_filled(g.p(1131.0, 546.0), 4.5 * g.s, sk::GREEN);
        sk::text(p, g, 1141.0, 546.0, Align2::LEFT_CENTER, "FPS", 15.0, "narrow", sk::TEXT);
        for (t, y) in [("100%", 567.0), ("75%", 589.0), ("50%", 611.0), ("25%", 633.0), ("0%", 655.0)] {
            sk::text(p, g, 765.0, y, Align2::RIGHT_CENTER, t, 13.0, "narrow", sk::TEXT);
        }
        let poll = self.shared.settings.read().poll_secs;
        let win_s = (self.history_window.min(hist.len().max(1)) as f32 * poll).max(poll);
        for (i, x) in [782.0, 880.0, 978.0, 1076.0, 1172.0].iter().enumerate() {
            let ago = win_s * (4 - i) as f32 / 4.0;
            let t = if i == 4 { "Now".to_string() } else if win_s < 20.0 { if i == 0 { format!("-{win_s:.0}s") } else { String::new() } } else if win_s < 120.0 { format!("-{ago:.0}s") } else if win_s < 7200.0 { format!("-{:.0}m", ago / 60.0) } else { format!("-{:.1}h", ago / 3600.0) };
            sk::text(p, g, *x, 671.0, Align2::CENTER_CENTER, t, 13.5, "narrow", sk::TEXT);
        }
        let cpu_s = resample(&hist, self.history_window, 160, |s| s.srcds_core_pct / 100.0);
        let fps_h = resample(&hist, self.history_window, 160, |s| s.fps / fmax);
        sk::chart(p, g, (780.0, 567.0, 1175.0, 655.0), &[(&cpu_s, sk::BLUE), (&fps_h, sk::GREEN)], false, &[0.0, 0.25, 0.5, 0.75, 1.0]);

        // ---------------- Server Controls
        sk::card(p, g, 1210.0, 348.0, 1660.0, 690.0);
        sk::card_title(p, g, ph::SLIDERS, 1219.0, 372.0, "Server Controls");
        let running = st.host.srcds_pid.is_some();
        if self.skin_button(ui, p, g, "start", (1226.0, 407.0, 1410.0, 459.0), Color32::from_rgb(34, 150, 60), Color32::from_rgb(18, 96, 36), "bi_start", (1238.0, 416.0, 1280.0, 452.0), "Start Server", None, !running) { self.start_server(); }
        if self.skin_button(ui, p, g, "stop", (1226.0, 463.0, 1410.0, 515.0), Color32::from_rgb(170, 30, 28), Color32::from_rgb(110, 18, 18), "bi_stop", (1238.0, 472.0, 1278.0, 508.0), "Stop Server", None, running) { self.stop_server(); }
        if self.skin_button(ui, p, g, "restart", (1226.0, 519.0, 1410.0, 571.0), Color32::from_rgb(20, 90, 160), Color32::from_rgb(10, 55, 105), "bi_restart", (1236.0, 528.0, 1280.0, 566.0), "Restart Server", None, running) { self.restart_server(); }
        if self.skin_button(ui, p, g, "clear", (1226.0, 575.0, 1410.0, 627.0), Color32::from_rgb(200, 110, 20), Color32::from_rgb(130, 66, 10), "bi_clear", (1236.0, 584.0, 1280.0, 622.0), "Clear Logs", None, true) { self.shared.state.lock().logs.clear(); }
        sk::text(p, g, 1441.0, 405.0, Align2::LEFT_CENTER, "Map Control", 17.5, "narrow_bold", sk::TEXT);
        if self.selected_map.is_empty() { self.selected_map = map.clone(); }
        let mr = g.r(1441.0, 423.0, 1645.0, 560.0);
        if let Some(t) = self.assets.map_image(&ctx, &game_dir, &self.selected_map) {
            let v = ((1.0 - mr.height() / mr.width()) / 2.0).max(0.0);
            p.image(t.id(), mr, egui::Rect::from_min_max(egui::pos2(0.0, v), egui::pos2(1.0, 1.0 - v)), Color32::WHITE);
            sk::vgrad(p, g.r(1441.0, 515.0, 1645.0, 560.0), Color32::TRANSPARENT, Color32::from_black_alpha(190));
        } else {
            p.rect_filled(mr, 8.0 * g.s, Color32::from_rgb(18, 19, 24));
            sk::text(p, g, 1543.0, 482.0, Align2::CENTER_CENTER, ph::MAP_TRIFOLD, 34.0, "narrow", sk::DIM);
            sk::text(p, g, 1543.0, 512.0, Align2::CENTER_CENTER, if self.selected_map.is_empty() { "Pick a map below" } else { "No preview for this map" }, 14.0, "narrow", sk::DIM);
        }
        p.rect_stroke(mr, 3.0, Stroke::new(1.0, sk::BORDER), egui::StrokeKind::Inside);
        sk::text(p, g, 1452.0, 546.0, Align2::LEFT_CENTER, &self.selected_map, 19.0, "narrow", Color32::BLACK);
        sk::text(p, g, 1451.0, 545.0, Align2::LEFT_CENTER, &self.selected_map, 19.0, "narrow", Color32::WHITE);
        sk::text(p, g, 1441.0, 581.0, Align2::LEFT_CENTER, "Change Map:", 16.0, "narrow", sk::TEXT);
        let cr = g.r(1441.0, 596.0, 1645.0, 623.0);
        p.rect_filled(cr, 3.0, Color32::from_rgb(12, 11, 15));
        p.rect_stroke(cr, 3.0, Stroke::new(1.0, sk::BORDER), egui::StrokeKind::Inside);
        let mut sel = self.selected_map.clone();
        let maps = self.maps.clone();
        ui.scope_builder(egui::UiBuilder::new().max_rect(cr.shrink(2.0)), |ui| {
            ui.style_mut().visuals.widgets.inactive.weak_bg_fill = Color32::TRANSPARENT;
            ui.style_mut().visuals.widgets.inactive.bg_stroke = Stroke::NONE;
            ui.style_mut().visuals.widgets.hovered.weak_bg_fill = Color32::from_rgb(25, 25, 30);
            egui::ComboBox::from_id_salt("skin_map")
                .selected_text(RichText::new(&sel).font(g.f(15.5, "narrow")))
                .width(cr.width() - 6.0)
                .height(400.0)
                .show_ui(ui, |ui| {
                    for m in &maps {
                        ui.selectable_value(&mut sel, m.clone(), m);
                    }
                });
        });
        self.selected_map = sel;
        let lrect = g.r(1441.0, 630.0, 1645.0, 666.0);
        let lresp = self.click(ui, lrect, "loadmap");
        sk::vgrad(p, lrect, if lresp.hovered() { Color32::from_rgb(40, 130, 220) } else { Color32::from_rgb(28, 112, 200) }, Color32::from_rgb(14, 72, 140));
        p.rect_stroke(lrect, 3.0, Stroke::new(1.0, Color32::from_rgb(50, 140, 230)), egui::StrokeKind::Inside);
        sk::text(p, g, 1543.0, 648.0, Align2::CENTER_CENTER, "Load Map", 16.0, "narrow", Color32::WHITE);
        if lresp.clicked() && !st.rcon_ok {
            self.notify("Load Map needs a running server (RCON not connected)");
        }
        if lresp.clicked() && st.rcon_ok && !self.selected_map.is_empty() {
            let c = format!("changelevel {}", self.selected_map);
            self.rcon(c.clone(), true);
            self.notify(c);
        }

        // ---------------- Server Logs
        sk::card(p, g, 208.0, 700.0, 712.0, 878.0);
        sk::card_title(p, g, ph::SCROLL, 221.0, 721.0, "Server Logs");
        let cb = g.r(604.0, 712.0, 621.0, 729.0);
        p.rect_filled(cb, 2.0, if self.log_autoscroll { Color32::from_rgb(28, 112, 220) } else { Color32::from_rgb(30, 30, 36) });
        if self.log_autoscroll {
            p.add(egui::Shape::line(vec![g.p(607.5, 720.5), g.p(611.0, 724.5), g.p(618.0, 715.5)], Stroke::new(2.0 * g.s, Color32::WHITE)));
        }
        sk::text(p, g, 631.0, 721.0, Align2::LEFT_CENTER, "Auto Scroll", 16.0, "narrow", sk::TEXT);
        if self.click(ui, g.r(600.0, 708.0, 705.0, 734.0), "autoscroll").clicked() { self.log_autoscroll = !self.log_autoscroll; }
        let visible = 7usize;
        let n = st.logs.len();
        let la = g.r(214.0, 742.0, 700.0, 872.0);
        if ui.interact(la, ui.scope_id().with("logarea"), Sense::hover()).hovered() {
            let dy = ui.input(|i| i.smooth_scroll_delta.y);
            if dy > 0.0 {
                self.log_autoscroll = false;
                self.log_offset = (self.log_offset + 2).min(n.saturating_sub(visible));
            }
            if dy < 0.0 { self.log_offset = self.log_offset.saturating_sub(2); }
        }
        if self.log_autoscroll { self.log_offset = 0; }
        let end = n.saturating_sub(self.log_offset);
        let begin = end.saturating_sub(visible);
        for (i, l) in st.logs.iter().skip(begin).take(end - begin).enumerate() {
            let y = 753.0 + i as f32 * 18.3;
            let s = log_display(&l.text);
            let (ts, rest) = if s.starts_with('[') && s.len() > 10 { (s[..10].to_string(), s[10..].to_string()) } else { (String::new(), s) };
            let col = match l.level { Level::Info => Color32::from_rgb(220, 220, 225), Level::Warn => sk::ORANGE, Level::Error => Color32::from_rgb(240, 80, 70) };
            let line = format!("{ts} {} {}", level_tag(l.level), rest.trim());
            sk::text_clip(p, g, 222.0, y, line, 13.6, "mono", col, 470.0);
        }
        p.rect_filled(g.r(700.0, 742.0, 706.0, 872.0), 3.0, Color32::from_rgb(22, 22, 26));
        if n > visible {
            let th = (130.0 * visible as f32 / n as f32).max(12.0);
            let pos = 1.0 - (self.log_offset as f32 / (n - visible) as f32);
            let ty = 742.0 + (130.0 - th) * pos;
            p.rect_filled(g.r(700.0, ty, 706.0, ty + th), 3.0, Color32::from_rgb(70, 70, 80));
        }

        // ---------------- Resource Usage
        sk::card(p, g, 722.0, 700.0, 1180.0, 878.0);
        sk::card_title(p, g, ph::GAUGE, 733.0, 722.0, "Resource Usage");
        let gpu_now = st.host.gpu.as_ref().map(|x| x.util_pct).unwrap_or(0.0);
        let tiles: [(&str, f32, Vec<f32>, Color32, Color32, f32, f32); 4] = [
            ("CPU", st.host.cpu_pct, resample(&hist, 300, 60, |s| s.host_cpu / 100.0), sk::GREEN, sk::TEXT, 737.0, 826.0),
            ("GPU", gpu_now, resample(&hist, 300, 60, |s| s.gpu / 100.0), sk::BLUE, sk::BLUE, 848.0, 937.0),
            ("RAM", st.host.ram_used_mb / st.host.ram_total_mb.max(1.0) * 100.0, resample(&hist, 300, 60, |s| s.ram_pct / 100.0), sk::PURPLE, sk::TEXT, 960.0, 1050.0),
            ("DISK", st.host.disk_used_gb / st.host.disk_total_gb.max(1.0) * 100.0, resample(&hist, 300, 60, |s| s.disk_pct / 100.0), sk::ORANGE, sk::TEXT, 1071.0, 1163.0),
        ];
        for (name, val, data, col, lcol, x0, x1) in tiles.iter() {
            let cx = (x0 + x1) / 2.0;
            sk::text(p, g, cx, 761.0, Align2::CENTER_CENTER, *name, 16.0, "narrow", *lcol);
            sk::text(p, g, cx, 791.0, Align2::CENTER_CENTER, format!("{val:.0}%"), 24.0, "narrow_bold", sk::TEXT);
            sk::chart(p, g, (*x0, 815.0, *x1, 860.0), &[(data, *col)], true, &[]);
        }

        // ---------------- Quick Actions
        sk::card(p, g, 1190.0, 700.0, 1485.0, 878.0);
        sk::card_title(p, g, ph::LIGHTNING, 1203.0, 723.0, "Quick Actions");
        let (qt, qb) = (Color32::from_rgb(16, 44, 96), Color32::from_rgb(10, 28, 64));
        if self.skin_button(ui, p, g, "qa_rcon", (1204.0, 747.0, 1326.0, 803.0), qt, qb, "bi_rcon", (1214.0, 760.0, 1246.0, 792.0), "RCON", Some(1249.0), true) { self.page = Page::Advanced; }
        if self.skin_button(ui, p, g, "qa_bots", (1333.0, 747.0, 1471.0, 803.0), qt, qb, "bi_bots", (1340.0, 760.0, 1374.0, 792.0), "Bots", Some(1381.0), true) { self.page = Page::Npcs; }
        if self.skin_button(ui, p, g, "qa_players", (1204.0, 809.0, 1326.0, 865.0), qt, qb, "bi_players", (1212.0, 822.0, 1248.0, 854.0), "Players", Some(1249.0), true) { self.page = Page::Players; }
        if self.skin_button(ui, p, g, "qa_settings", (1333.0, 809.0, 1471.0, 865.0), qt, qb, "bi_settings", (1340.0, 822.0, 1374.0, 854.0), "Settings", Some(1381.0), true) { self.page = Page::Settings; }

        // ---------------- XPM Network tile
        if let Some(s) = &self.skin { sk::image(p, s.tex("network_tile"), g.r(1494.0, 700.0, 1662.0, 880.0)); }
    }
}

impl eframe::App for DashboardApp {
    fn ui(&mut self, ui: &mut egui::Ui, _frame: &mut eframe::Frame) {
        let ctx = ui.ctx().clone();
        // `--screenshot <file.png> [--screenshot-after <seconds>]`: save one picture of the dashboard itself
        // (rendered by the app, so nothing else on the desktop can be in it) and exit. Used for the README images.
        {
            use std::sync::atomic::{AtomicBool, Ordering};
            use std::sync::OnceLock;
            static SHOT: OnceLock<Option<(std::path::PathBuf, f32, std::time::Instant)>> = OnceLock::new();
            static ASKED: AtomicBool = AtomicBool::new(false);
            let shot = SHOT.get_or_init(|| {
                let a: Vec<String> = std::env::args().collect();
                a.iter().position(|x| x == "--screenshot").and_then(|i| a.get(i + 1)).map(|p| {
                    let secs = a.iter().position(|x| x == "--screenshot-after").and_then(|i| a.get(i + 1)).and_then(|s| s.parse().ok()).unwrap_or(20.0);
                    (std::path::PathBuf::from(p), secs, std::time::Instant::now())
                })
            });
            if let Some((path, secs, t0)) = shot {
                if t0.elapsed().as_secs_f32() >= *secs && !ASKED.swap(true, Ordering::Relaxed) {
                    let path = path.clone();
                    ctx.send_viewport_cmd(egui::ViewportCommand::Screenshot(egui::ScreenshotCallback::new(move |img: std::sync::Arc<egui::ColorImage>| {
                        let [w, h] = img.size();
                        let raw: Vec<u8> = img.pixels().iter().flat_map(|c| c.to_array()).collect();
                        let _ = image::save_buffer(&path, &raw, w as u32, h as u32, image::ExtendedColorType::Rgba8);
                        std::process::exit(0);
                    })));
                }
                ctx.request_repaint_after(std::time::Duration::from_millis(200));
            }
        }
        let icon_dir = self.shared.settings.read().icon_dir.clone();
        self.assets.ensure_icons(&ctx, &icon_dir);   // sidebar icons from the VPK icon packs (loads once)

        if let Some((pid, t)) = self.pending_stop {
            let still = self.shared.state.lock().host.srcds_pid == Some(pid);
            if !still {
                self.pending_stop = None;
                self.notify("Server stopped");
            } else if t.elapsed().as_secs() > 10 {
                self.pending_stop = None;
                let r = control::kill(pid);
                self.notify(match r { Ok(()) => format!("Server did not quit; killed PID {pid}"), Err(e) => format!("Kill failed: {e:#}") });
            }
        }

        let st = {
            let g = self.shared.state.lock();
            State {
                host: g.host.clone(), a2s: g.a2s.clone(), a2s_error: g.a2s_error.clone(), rcon_ok: g.rcon_ok,
                rcon_error: g.rcon_error.clone(), stats: g.stats.clone(), dash: g.dash.clone(), dash_error: g.dash_error.clone(),
                players: g.players.clone(), bots: g.bots.clone(), history: g.history.clone(), logs: g.logs.clone(), crashes: g.crashes.clone(),
                events: g.events.clone(), last_poll: g.last_poll.clone(), worst_fps: g.worst_fps, worst_frame_ms: g.worst_frame_ms,
                peak_entities: g.peak_entities, peak_commons: g.peak_commons, peak_core_pct: g.peak_core_pct, peak_mem_mb: g.peak_mem_mb,
                expected_running: g.expected_running,
            }
        };

        let screen = ui.max_rect();
        let p = ui.painter().clone();
        p.rect_filled(screen, 0.0, sk::BG);
        self.wallpaper.paint(&ctx, &p, screen);
        let g = Grid::fit(screen);

        self.header(ui, &p, &g, &st);
        self.skin_sidebar(ui, &p, &g);
        self.status_bar(&p, &g, &st);

        if self.page == Page::Dashboard {
            self.skin_dashboard(ui, &p, &g, &st);
        } else {
            let inner = g.r(214.0, 132.0, 1662.0, 886.0);
            ui.scope_builder(egui::UiBuilder::new().max_rect(inner), |ui| {
                egui::ScrollArea::vertical().auto_shrink([false, false]).show(ui, |ui| match self.page {
                    Page::Dashboard => {}
                    Page::Players => self.page_players(ui, &st),
                    Page::Control => self.page_control(ui, &st),
                    Page::Maps => self.page_maps(ui, &st, &ctx),
                    Page::Npcs => self.page_npcs(ui, &st),
                    Page::Logs => self.page_logs(ui, &st),
                    Page::Statistics => self.page_statistics(ui, &st),
                    Page::Database => self.page_database(ui),
                    Page::Diagnostics => self.page_diagnostics(ui, &st),
                    Page::Settings => self.page_settings(ui),
                    Page::Advanced => self.page_advanced(ui, &st),
                    Page::About => self.page_about(ui),
                });
            });
        }

        if let Some((m, t)) = &self.toast {
            if t.elapsed().as_secs() < 6 {
                sk::text(&p, &g, 1020.0, 917.0, Align2::CENTER_CENTER, m, 15.0, "narrow", sk::YELLOW);
            }
        }

        // Resize grip for the borderless window.
        let grip = egui::Rect::from_min_max(screen.right_bottom() - Vec2::splat(16.0), screen.right_bottom());
        let gr = ui.interact(grip, ui.scope_id().with("grip"), Sense::drag());
        if gr.hovered() { ctx.set_cursor_icon(egui::CursorIcon::ResizeNwSe); }
        if gr.drag_started() { ctx.send_viewport_cmd(egui::ViewportCommand::BeginResize(egui::ResizeDirection::SouthEast)); }

        ctx.request_repaint_after(std::time::Duration::from_millis(if self.wallpaper.active() { 33 } else { 500 }));
    }
}
