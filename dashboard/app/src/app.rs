//! XPM Server Dashboard UI.
use crate::skin::{DIM, ORANGE, RED, TEXT};
use crate::assets::Assets;
use crate::config::{self, Settings};
use crate::db::{self, DbReport};
use crate::diagnostics::{self, Severity};
use crate::logs::Level;
use crate::model::{Sample, State};
use crate::poller::Shared;
use crate::control;
use eframe::egui::{self, Align, Align2, Color32, CornerRadius, FontId, Layout, Margin, RichText, Sense, Stroke, Vec2};
use parking_lot::Mutex;
use std::sync::Arc;
use std::time::Instant;

// Palette lives in skin.rs (sk::*).

#[derive(Clone, Copy, PartialEq, Eq)]
enum Page {
    Dashboard,
    Players,
    Control,
    Maps,
    Npcs,
    Logs,
    Statistics,
    Database,
    Diagnostics,
    Settings,
    Advanced,
    About,
}

const PAGES: &[(Page, &str)] = &[
    (Page::Dashboard, "Dashboard"),
    (Page::Players, "Players"),
    (Page::Control, "Server Control"),
    (Page::Maps, "Map Manager"),
    (Page::Npcs, "NPCs & Bots"),
    (Page::Logs, "Logs"),
    (Page::Statistics, "Statistics"),
    (Page::Database, "Database"),
    (Page::Diagnostics, "Diagnostics"),
    (Page::Settings, "Settings"),
    (Page::Advanced, "Advanced"),
    (Page::About, "About"),
];

pub struct DashboardApp {
    shared: Arc<Shared>,
    assets: Assets,
    page: Page,
    settings_edit: Settings,
    settings_msg: String,
    maps: Vec<String>,
    map_filter: String,
    selected_map: String,
    player_filter: String,
    log_filter: String,
    log_level: Option<Level>,
    log_source: Option<&'static str>,
    log_autoscroll: bool,
    console_input: String,
    db: Arc<Mutex<Option<DbReport>>>,
    db_busy: Arc<Mutex<bool>>,
    toast: Option<(String, Instant)>,
    history_window: usize,
    pending_stop: Option<(u32, Instant)>,
    skin: Option<crate::skin::Skin>,
    npc_custom: Option<Option<egui::TextureHandle>>,
    player_page: usize,
    log_offset: usize,
    wallpaper: crate::wallpaper::Wallpaper,
    sidebar_custom: Option<Option<egui::TextureHandle>>,
    banner_custom: Option<Option<egui::TextureHandle>>,
    bm_synced: bool,
    selected_campaign: u32,
    show_bots: bool,
    si_custom: std::collections::HashMap<String, Option<egui::TextureHandle>>,
    bm_survivors: i32,
    bm_commons: i32,
    bm_specials: i32,
    bm_interval: f32,
    bm_min_fps: f32,
}

fn fmt_dur(secs: f64) -> String {
    let s = secs.max(0.0) as u64;
    format!("{}h {:02}m {:02}s", s / 3600, (s / 60) % 60, s % 60)
}

impl DashboardApp {
    pub fn new(cc: &eframe::CreationContext<'_>, shared: Arc<Shared>) -> Self {
        cc.egui_ctx.set_visuals(egui::Visuals::dark());
        crate::skin::install_fonts(&cc.egui_ctx);
        Self::apply_style(&cc.egui_ctx);

        let settings_edit = shared.settings.read().clone();
        let settings_wall = settings_edit.wallpaper_dir.clone();
        let maps = control::list_maps(&settings_edit);
        // Optional `--page "Map Manager"` to open on a specific page.
        let args: Vec<String> = std::env::args().collect();
        let start_page = args
            .iter()
            .position(|a| a == "--page")
            .and_then(|i| args.get(i + 1))
            .and_then(|want| PAGES.iter().find(|(_, n)| n.eq_ignore_ascii_case(want)).map(|(p, _)| *p))
            .unwrap_or(Page::Dashboard);
        let app = DashboardApp {
            shared,
            assets: Assets::new(),
            page: start_page,
            settings_edit,
            settings_msg: String::new(),
            maps,
            map_filter: String::new(),
            selected_map: String::new(),
            player_filter: String::new(),
            log_filter: String::new(),
            log_level: None,
            log_source: None,
            log_autoscroll: true,
            console_input: String::new(),
            db: Arc::new(Mutex::new(None)),
            db_busy: Arc::new(Mutex::new(false)),
            toast: None,
            history_window: 1800,
            pending_stop: None,
            skin: Some(crate::skin::Skin::load(&cc.egui_ctx)),
            npc_custom: None,
            player_page: 0,
            log_offset: 0,
            wallpaper: crate::wallpaper::Wallpaper::start(&settings_wall),
            sidebar_custom: None,
            banner_custom: None,
            bm_synced: false,
            selected_campaign: 0,
            show_bots: true,
            si_custom: Default::default(),
            bm_survivors: 8,
            bm_commons: 30,
            bm_specials: 6,
            bm_interval: 0.0,
            bm_min_fps: 30.0,
        };
        if app.page == Page::Database {
            app.fetch_db();
        }
        let mut app = app;
        // Optional "--start-server": start the server as soon as the dashboard opens.
        if args.iter().any(|a| a == "--start-server") && app.shared.state.lock().host.srcds_pid.is_none() {
            app.start_server();
        }
        app
    }

    fn rcon(&self, cmd: impl Into<String>, echo: bool) {
        self.shared.rcon_queue.lock().push((cmd.into(), echo));
    }

    fn notify(&mut self, msg: impl Into<String>) {
        let m = msg.into();
        self.shared.state.lock().event(m.clone());
        self.toast = Some((m, Instant::now()));
    }

    fn start_server(&mut self) {
        let s = self.shared.settings.read().clone();
        match control::start(&s) {
            Ok(()) => {
                self.shared.state.lock().expected_running = true;
                self.notify(format!("Starting server: {}", s.launcher));
            }
            Err(e) => self.notify(format!("Start failed: {e:#}")),
        }
    }

    fn stop_server(&mut self) {
        let pid = self.shared.state.lock().host.srcds_pid;
        self.shared.state.lock().expected_running = false;
        if let Some(pid) = pid {
            self.rcon("quit", false);
            self.pending_stop = Some((pid, Instant::now()));
            self.notify("Stopping server (RCON quit)…");
        } else {
            self.notify("Server is not running");
        }
    }

    fn fetch_db(&self) {
        if *self.db_busy.lock() {
            return;
        }
        *self.db_busy.lock() = true;
        let s = self.shared.settings.read().clone();
        let db = self.db.clone();
        let busy = self.db_busy.clone();
        std::thread::spawn(move || {
            let r = db::fetch(&s);
            *db.lock() = Some(r);
            *busy.lock() = false;
        });
    }

}

fn table(ui: &mut egui::Ui, id: &str, cols: &[String], rows: &[Vec<String>]) {
    if rows.is_empty() {
        ui.label(RichText::new("No rows").color(DIM));
        return;
    }
    egui::ScrollArea::both().id_salt(id).max_height(240.0).show(ui, |ui| {
        egui::Grid::new(id).striped(true).num_columns(cols.len()).show(ui, |ui| {
            for c in cols { ui.label(RichText::new(c).strong().color(DIM)); }
            ui.end_row();
            for r in rows {
                for v in r { ui.label(v); }
                ui.end_row();
            }
        });
    });
}

fn level_color(l: Level) -> Color32 {
    match l {
        Level::Info => TEXT,
        Level::Warn => ORANGE,
        Level::Error => RED,
    }
}


include!("skinview.rs");
include!("skindash.rs");

include!("pages.rs");
include!("players_page.rs");
