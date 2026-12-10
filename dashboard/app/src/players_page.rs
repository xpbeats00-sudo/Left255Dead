// Included into app.rs: card-style Players page. Portraits are the game's own textures:
// survivors from s_panel_lobby_* / select_* , special infected from hud/zombieteamimage_*.

fn capitalize(s: &str) -> String {
    let mut c = s.chars();
    c.next().map(|f| f.to_uppercase().collect::<String>() + c.as_str()).unwrap_or_default()
}

/// Character name and accent colour from the player's model.
fn character_of(p: &crate::model::Player) -> (Color32, String) {
    match p.model.as_str() {
        "survivor_namvet" => (Color32::from_rgb(40, 160, 60), "Bill".into()),
        "survivor_biker" => (Color32::from_rgb(40, 100, 220), "Francis".into()),
        "survivor_manager" => (Color32::from_rgb(230, 110, 20), "Louis".into()),
        "survivor_teenangst" => (Color32::from_rgb(210, 35, 35), "Zoey".into()),
        "survivor_coach" => (Color32::from_rgb(225, 190, 20), "Coach".into()),
        "survivor_mechanic" => (Color32::from_rgb(40, 100, 220), "Ellis".into()),
        "survivor_gambler" => (Color32::from_rgb(175, 180, 190), "Nick".into()),
        "survivor_producer" => (Color32::from_rgb(220, 45, 150), "Rochelle".into()),
        _ if p.team == 3 => (si_color(&p.class), capitalize(&p.class)),
        _ => (sk::DIM, "Spectator".into()),
    }
}

fn si_color(class: &str) -> Color32 {
    match class {
        "smoker" => Color32::from_rgb(120, 150, 110),
        "boomer" => Color32::from_rgb(160, 170, 60),
        "hunter" => Color32::from_rgb(90, 110, 160),
        "spitter" => Color32::from_rgb(110, 200, 70),
        "jockey" => Color32::from_rgb(200, 140, 70),
        "charger" => Color32::from_rgb(170, 90, 60),
        "tank" => Color32::from_rgb(200, 50, 40),
        "witch" => Color32::from_rgb(200, 200, 220),
        _ => sk::RED,
    }
}

impl DashboardApp {
    /// Owner-supplied special infected art: si_<class>.png/.webp/.jpg in the art folder.
    fn si_art(&mut self, ctx: &egui::Context, class: &str) -> Option<egui::TextureHandle> {
        if let Some(t) = self.si_custom.get(class) {
            return t.clone();
        }
        let dir = self.shared.settings.read().icon_dir.clone();
        let found = ["png", "webp", "jpg", "jpeg"].iter().map(|e| std::path::Path::new(&dir).join(format!("si_{class}.{e}"))).find(|p| p.exists());
        let t = found.and_then(|f| sk::load_cutout(ctx, &f, &format!("si_art:{class}")).ok());
        self.si_custom.insert(class.to_string(), t.clone());
        t
    }

    /// One player card: in-game portrait, name, character, state, health, stats, actions.
    fn player_card(&mut self, ui: &mut egui::Ui, ctx: &egui::Context, p: &crate::model::Player, w: f32, action: &mut Option<String>) {
        let game_dir = self.shared.settings.read().game_dir();
        let (accent, who) = character_of(p);
        let h = 168.0;
        let (rect, resp) = ui.allocate_exact_size(Vec2::new(w, h), Sense::hover());
        let painter = ui.painter_at(rect);
        painter.rect_filled(rect, 10.0, if resp.hovered() { Color32::from_rgb(26, 28, 35) } else { Color32::from_rgb(19, 20, 26) });

        // Portrait column, tinted with the character colour behind it.
        let pr = egui::Rect::from_min_size(rect.min, Vec2::new(132.0, h));
        let mut mesh = egui::Mesh::default();
        for (pt, col) in [(pr.left_top(), accent.gamma_multiply(0.55)), (pr.right_top(), accent.gamma_multiply(0.20)), (pr.right_bottom(), Color32::from_rgb(14, 15, 19)), (pr.left_bottom(), accent.gamma_multiply(0.30))] {
            mesh.colored_vertex(pt, col);
        }
        mesh.add_triangle(0, 1, 2);
        mesh.add_triangle(0, 2, 3);
        painter.add(egui::Shape::mesh(mesh));
        let custom = if p.team == 3 { self.si_art(ctx, &p.class) } else { None };
        let portrait = if p.team == 3 { custom.clone().or_else(|| self.assets.si_icon(ctx, &game_dir, &p.class)) } else { self.assets.survivor_portrait(ctx, &game_dir, &p.model) };
        match portrait {
            Some(t) => {
                let tint = if !p.alive { Color32::from_gray(85) } else if p.incap { Color32::from_rgb(255, 170, 170) } else { Color32::WHITE };
                if p.team == 3 && custom.is_some() {
                    // Owner-supplied S.I. render: fit the width, anchored to the top (head and torso).
                    let [tw, th] = t.resolution();
                    let col = egui::Rect::from_min_max(pr.min, egui::pos2(pr.right() - 3.0, pr.bottom()));
                    let draw_h = col.width() * th as f32 / tw as f32;
                    if draw_h >= col.height() {
                        let v1 = col.height() / draw_h;
                        painter.image(t.id(), col, egui::Rect::from_min_max(egui::Pos2::ZERO, egui::pos2(1.0, v1)), tint);
                    } else {
                        // Wide figure (e.g. Hunter crouch): fit the height and centre it instead.
                        let dw = col.height() * tw as f32 / th as f32;
                        let r = egui::Rect::from_center_size(col.center(), Vec2::new(dw.min(col.width() * 1.4), col.height()));
                        painter.with_clip_rect(col).image(t.id(), r, egui::Rect::from_min_max(egui::Pos2::ZERO, egui::pos2(1.0, 1.0)), tint);
                    }
                } else if p.team == 3 {
                    // SI silhouette icons: contain, centred on the tinted background.
                    let side = pr.width().min(pr.height()) - 12.0;
                    let r = egui::Rect::from_center_size(pr.center(), Vec2::splat(side));
                    painter.image(t.id(), r, egui::Rect::from_min_max(egui::Pos2::ZERO, egui::pos2(1.0, 1.0)), tint);
                } else {
                    // Survivor portraits: cover the whole column, cropping the sides.
                    let [tw, th] = t.resolution();
                    let ta = tw as f32 / th as f32;
                    let a = pr.width() / pr.height();
                    let uv = if ta > a {
                        let u = (1.0 - a / ta) / 2.0;
                        egui::Rect::from_min_max(egui::pos2(u, 0.0), egui::pos2(1.0 - u, 1.0))
                    } else {
                        let v = 1.0 - ta / a;
                        egui::Rect::from_min_max(egui::pos2(0.0, v * 0.2), egui::pos2(1.0, 1.0 - v * 0.8))
                    };
                    painter.image(t.id(), egui::Rect::from_min_max(pr.min, egui::pos2(pr.right() - 3.0, pr.bottom())), uv, tint);
                }
            }
            None => {
                painter.text(pr.center(), Align2::CENTER_CENTER, if p.team == 3 { ph::SKULL } else { ph::USER }, FontId::proportional(48.0), sk::DIM);
            }
        }
        painter.rect_filled(egui::Rect::from_min_size(egui::pos2(pr.right() - 3.0, pr.top()), Vec2::new(3.0, h)), 0.0, accent);

        // Info column.
        let x = pr.right() + 14.0;
        let mut y = rect.top() + 20.0;
        let name: String = p.name.chars().take(22).collect();
        painter.text(egui::pos2(x, y), Align2::LEFT_CENTER, name, FontId::new(20.0, egui::FontFamily::Name("narrow_bold".into())), sk::TEXT);
        if p.bot {
            painter.text(egui::pos2(rect.right() - 12.0, y), Align2::RIGHT_CENTER, format!("{} BOT", ph::ROBOT), FontId::proportional(12.5), sk::DIM);
        }
        y += 22.0;
        let role = match p.team { 2 | 4 => format!("{who} · Survivor"), 3 => format!("{who} · Infected"), _ => who.clone() };
        painter.text(egui::pos2(x, y), Align2::LEFT_CENTER, role, FontId::proportional(14.0), accent);
        let (st_txt, st_col) = if !p.alive { ("DEAD", sk::RED) } else if p.incap { ("INCAPPED", sk::ORANGE) } else if p.ghost { ("GHOST", sk::PURPLE) } else { ("ALIVE", sk::GREEN) };
        let chip = painter.text(egui::pos2(rect.right() - 14.0, y), Align2::RIGHT_CENTER, st_txt, FontId::proportional(12.0), st_col);
        painter.rect_stroke(chip.expand2(Vec2::new(6.0, 3.0)), 4.0, Stroke::new(1.0, st_col), egui::StrokeKind::Outside);

        // Health bar.
        y += 26.0;
        let maxh = if p.max_health > 0 { p.max_health } else { 100 } as f32;
        let frac = (p.health as f32 / maxh).clamp(0.0, 1.0);
        let bar = egui::Rect::from_min_max(egui::pos2(x, y - 4.0), egui::pos2(rect.right() - 64.0, y + 4.0));
        painter.rect_filled(bar, 4.0, Color32::from_rgb(34, 36, 44));
        let hc = if frac > 0.5 { sk::GREEN } else if frac > 0.25 { sk::YELLOW } else { sk::RED };
        painter.rect_filled(egui::Rect::from_min_size(bar.min, Vec2::new(bar.width() * frac, bar.height())), 4.0, hc);
        painter.text(egui::pos2(rect.right() - 12.0, y), Align2::RIGHT_CENTER, format!("{} HP", p.health), FontId::proportional(13.5), sk::TEXT);

        // Stats.
        y += 24.0;
        let ping = if p.bot { "—".to_string() } else { format!("{:.0} ms", p.ping_ms) };
        let time = if p.bot { "—".to_string() } else { fmt_dur(p.time_s as f64) };
        painter.text(egui::pos2(x, y), Align2::LEFT_CENTER, format!("{} {}     {} {}     {} {}", ph::TROPHY, p.frags, ph::WIFI_HIGH, ping, ph::CLOCK, time), FontId::proportional(14.0), Color32::from_gray(200));

        // Actions.
        let by = rect.bottom() - 26.0;
        let bw = (rect.right() - 12.0 - x - 12.0) / 3.0;
        for (i, (icon, label)) in [(ph::SIGN_OUT, "Kick"), (ph::SKULL, "Slay"), (ph::EYE, "Spectate")].iter().enumerate() {
            let br = egui::Rect::from_min_size(egui::pos2(x + i as f32 * (bw + 6.0), by - 13.0), Vec2::new(bw, 26.0));
            // Drawn in place (no layout allocation), so the card flow isn't disturbed.
            let r = ui.interact(br, ui.scope_id().with(("pcard", p.userid, *label)), Sense::click());
            let fill = if r.hovered() { if *label == "Kick" || *label == "Slay" { Color32::from_rgb(150, 35, 35) } else { Color32::from_rgb(50, 54, 66) } } else { Color32::from_rgb(32, 34, 42) };
            painter.rect_filled(br, 5.0, fill);
            painter.text(br.center(), Align2::CENTER_CENTER, format!("{icon} {label}"), FontId::proportional(13.5), sk::TEXT);
            if r.hovered() {
                ui.ctx().set_cursor_icon(egui::CursorIcon::PointingHand);
            }
            if r.clicked() {
                *action = Some(match *label {
                    "Kick" => format!("kickid {} \"Kicked by admin (XPM Dashboard)\"", p.userid),
                    "Slay" => format!("sm_slay #{}", p.userid),
                    _ => format!("sm_switchteam #{} 1", p.userid),
                });
            }
        }
        painter.rect_stroke(rect, 10.0, Stroke::new(1.0, sk::BORDER), egui::StrokeKind::Inside);
    }

    fn player_section(&mut self, ui: &mut egui::Ui, ctx: &egui::Context, icon: &str, title: &str, players: &[crate::model::Player], action: &mut Option<String>) {
        if players.is_empty() {
            return;
        }
        ui.horizontal(|ui| {
            ui.label(RichText::new(icon).size(20.0).color(sk::RED));
            ui.label(RichText::new(format!("{title}  ({})", players.len())).size(19.0).strong());
        });
        ui.add_space(4.0);
        let avail = ui.available_width();
        let per_row = ((avail + 12.0) / 392.0).floor().max(1.0);
        let w = (avail - 12.0 * (per_row - 1.0)) / per_row - 1.0;
        ui.horizontal_wrapped(|ui| {
            ui.spacing_mut().item_spacing = Vec2::new(12.0, 12.0);
            for p in players {
                self.player_card(ui, ctx, p, w, action);
            }
        });
        ui.add_space(14.0);
    }

    fn page_players(&mut self, ui: &mut egui::Ui, st: &State) {
        let ctx = ui.ctx().clone();
        page_title(ui, ph::USERS, "Players", "Everyone on the server right now, by team");
        let humans = st.players.iter().filter(|p| !p.bot).count();
        let d = st.dash.clone().unwrap_or_default();
        tile_row(ui, &[
            (ph::USER, "Humans", humans.to_string(), sk::GREEN),
            (ph::ROBOT, "Bots", (st.players.len() - humans).to_string(), sk::BLUE),
            (ph::SHIELD, "Survivors", st.players.iter().filter(|p| p.team == 2 || p.team == 4).count().to_string(), sk::TEAM_BLUE),
            (ph::SKULL, "Infected", st.players.iter().filter(|p| p.team == 3).count().to_string(), sk::RED),
            (ph::SQUARES_FOUR, "Slots used", format!("{} / {}", d.humans + d.bots, d.maxclients), sk::YELLOW),
        ]);
        ui.horizontal(|ui| {
            ui.label(RichText::new(ph::MAGNIFYING_GLASS).color(sk::DIM));
            ui.add(egui::TextEdit::singleline(&mut self.player_filter).hint_text("Search players").desired_width(280.0));
            ui.checkbox(&mut self.show_bots, "Show bots");
        });
        ui.add_space(8.0);
        let f = self.player_filter.to_lowercase();
        let show_bots = self.show_bots;
        let keep = |p: &&crate::model::Player| (f.is_empty() || p.name.to_lowercase().contains(&f)) && (show_bots || !p.bot);
        let sort = |v: &mut Vec<crate::model::Player>| v.sort_by(|a, b| a.bot.cmp(&b.bot).then(b.frags.cmp(&a.frags)));
        let mut surv: Vec<_> = st.players.iter().filter(|p| p.team == 2 || p.team == 4).filter(keep).cloned().collect();
        let mut inf: Vec<_> = st.players.iter().filter(|p| p.team == 3).filter(keep).cloned().collect();
        let mut spec: Vec<_> = st.players.iter().filter(|p| !matches!(p.team, 2 | 3 | 4)).filter(keep).cloned().collect();
        sort(&mut surv);
        sort(&mut inf);
        sort(&mut spec);
        if surv.is_empty() && inf.is_empty() && spec.is_empty() {
            ui.add_space(40.0);
            ui.vertical_centered(|ui| ui.label(RichText::new(if st.dash.is_none() { "No live data — server offline or xpm_dashboard plugin missing" } else { "No players match" }).size(16.0).color(sk::DIM)));
            return;
        }
        let mut action = None;
        self.player_section(ui, &ctx, ph::SHIELD, "Survivors", &surv, &mut action);
        self.player_section(ui, &ctx, ph::SKULL, "Infected", &inf, &mut action);
        self.player_section(ui, &ctx, ph::EYE, "Spectators", &spec, &mut action);
        if let Some(cmd) = action {
            self.rcon(cmd.clone(), true);
            self.notify(cmd);
        }
    }
}
