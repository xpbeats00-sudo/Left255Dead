#![cfg_attr(not(debug_assertions), windows_subsystem = "windows")]

mod a2s;
mod app;
mod assets;
mod config;
mod control;
mod db;
mod diagnostics;
mod logs;
mod model;
mod poller;
mod rcon;
mod skin;
mod vpk;
mod wallpaper;

use parking_lot::{Mutex, RwLock};
use std::sync::Arc;

fn main() -> eframe::Result {
    let settings = config::Settings::load();
    let shared = Arc::new(poller::Shared {
        state: Mutex::new(model::State::default()),
        settings: RwLock::new(settings),
        rcon_queue: Mutex::new(Vec::new()),
        console: Mutex::new(Vec::new()),
    });

    let options = eframe::NativeOptions {
        viewport: eframe::egui::ViewportBuilder::default()
            .with_title("XPM Server Dashboard")
            .with_decorations(false)
            .with_inner_size([1672.0, 941.0])
            .with_min_inner_size([1200.0, 720.0]),
        ..Default::default()
    };
    eframe::run_native(
        "XPM Server Dashboard",
        options,
        Box::new(move |cc| {
            poller::spawn(shared.clone(), cc.egui_ctx.clone());
            Ok(Box::new(app::DashboardApp::new(cc, shared)))
        }),
    )
}
