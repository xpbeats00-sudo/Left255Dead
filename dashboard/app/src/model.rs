//! Shared data model filled by the background poller and read by the UI.
use crate::a2s::A2sInfo;
use crate::logs::LogLine;
use serde::Deserialize;
use std::collections::VecDeque;

#[derive(Clone, Debug, Default, Deserialize)]
pub struct Dash {
    pub v: String,
    pub host: String,
    pub map: String,
    pub mode: String,
    pub maxclients: i32,
    pub tickrate: f32,
    pub uptime_s: f64,
    pub map_time_s: f64,
    pub humans: i32,
    pub bots: i32,
    pub survivor_bots: i32,
    pub si_alive: i32,
    pub si_bots: i32,
    pub tanks: i32,
    pub witches: i32,
    pub commons: i32,
    pub si_smoker: i32,
    pub si_boomer: i32,
    pub si_hunter: i32,
    pub si_spitter: i32,
    pub si_jockey: i32,
    pub si_charger: i32,
    pub entities: i32,
    pub max_entities: i32,
    #[serde(default)]
    pub net_rate: i32,
    /// Simulated frames per second measured by the plugin (xpm_dashboard 1.0.4+); 0 with older plugins.
    #[serde(default)]
    pub tps: f32,
    /// Longest single frame since the previous poll, in ms (plugin 1.0.4+).
    #[serde(default)]
    pub worst_ms: f32,
}

/// `xpm_bots_status` from the XPM Bot Manager plugin.
#[derive(Clone, Debug, Default, Deserialize)]
#[serde(default)]
pub struct BotStatus {
    pub v: String,
    pub enabled: i32,
    pub abm: bool,
    pub survivor_target: i32,
    pub survivor_bots: i32,
    pub survivor_humans: i32,
    pub common_limit: i32,
    pub common_limit_effective: i32,
    pub commons: i32,
    pub special_limit: i32,
    pub specials: i32,
    pub spawn_interval: f32,
    pub auto_replace: i32,
    pub hordes: i32,
    pub perf_guard: i32,
    pub perf_min_fps: f32,
    pub server_fps: f32,
    pub guard_active: bool,
    pub blocked_cap: i32,
    pub blocked_throttle: i32,
    pub blocked_class: i32,
    pub specials_spawned: i32,
    pub mob_max: i32,
    pub mega_mob: i32,
    pub logging: i32,
}

#[derive(Clone, Debug, Default, Deserialize)]
pub struct Player {
    pub idx: i32,
    pub userid: i32,
    pub name: String,
    pub steamid64: String,
    pub bot: bool,
    pub team: i32,
    pub class: String,
    pub alive: bool,
    pub incap: bool,
    pub ghost: bool,
    pub health: i32,
    pub max_health: i32,
    pub frags: i32,
    pub deaths: i32,
    pub ping_ms: f32,
    pub loss_pct: f32,
    pub time_s: f32,
    #[serde(default)]
    pub model: String,
}

impl Player {
    pub fn team_name(&self) -> &'static str {
        match self.team {
            1 => "Spectator",
            2 => "Survivor",
            3 => "Infected",
            4 => "L4D1 Survivor",
            _ => "Unassigned",
        }
    }
}

/// Parsed `stats` console command.
#[derive(Clone, Debug, Default)]
pub struct EngineStats {
    pub cpu: f32,
    pub in_kbs: f32,
    pub out_kbs: f32,
    pub uptime_min: f32,
    pub users: i32,
    pub fps: f32,
    pub players: i32,
}

#[derive(Clone, Debug, Default)]
pub struct Gpu {
    pub name: String,
    pub util_pct: f32,
    pub mem_used_mb: f32,
    pub mem_total_mb: f32,
    pub temp_c: f32,
}

#[derive(Clone, Debug, Default)]
pub struct Host {
    pub cpu_name: String,
    pub cores: usize,
    pub cpu_pct: f32,
    pub per_core: Vec<f32>,
    pub ram_used_mb: f32,
    pub ram_total_mb: f32,
    pub disk_used_gb: f32,
    pub disk_total_gb: f32,
    pub gpu: Option<Gpu>,
    pub gpu_error: String,
    pub power_plan: String,
    /// srcds.exe for the configured server folder.
    pub srcds_pid: Option<u32>,
    /// Percent of ONE core (the server simulation is single-threaded).
    pub srcds_core_pct: f32,
    pub srcds_mem_mb: f32,
}

#[derive(Clone, Debug, Default)]
pub struct Sample {
    pub t: f64,
    pub fps: f32,
    pub frame_ms: f32,
    pub srcds_core_pct: f32,
    pub engine_cpu: f32,
    pub host_cpu: f32,
    pub gpu: f32,
    pub ram_pct: f32,
    pub disk_pct: f32,
    pub srcds_mem_mb: f32,
    pub players: i32,
    pub humans: i32,
    pub bots: i32,
    pub commons: i32,
    pub si: i32,
    pub entities: i32,
    pub in_kbs: f32,
    pub out_kbs: f32,
    pub avg_ping: f32,
}

#[derive(Clone, Debug)]
pub struct CrashRecord {
    pub when: String,
    pub detail: String,
}

#[derive(Default)]
pub struct State {
    pub host: Host,
    pub a2s: Option<A2sInfo>,
    pub a2s_error: String,
    pub rcon_ok: bool,
    pub rcon_error: String,
    pub stats: Option<EngineStats>,
    pub dash: Option<Dash>,
    pub dash_error: String,
    pub players: Vec<Player>,
    pub bots: Option<BotStatus>,
    pub history: VecDeque<Sample>,
    pub logs: VecDeque<LogLine>,
    pub crashes: Vec<CrashRecord>,
    pub events: VecDeque<String>,
    pub last_poll: String,
    /// Peak/worst values seen this session (gap hunting).
    pub worst_fps: Option<f32>,
    pub worst_frame_ms: f32,
    pub peak_entities: i32,
    pub peak_commons: i32,
    pub peak_core_pct: f32,
    pub peak_mem_mb: f32,
    pub expected_running: bool,
}

pub const HISTORY_MAX: usize = 7200;
pub const LOG_MAX: usize = 4000;

impl State {
    pub fn online(&self) -> bool {
        self.a2s.is_some() || self.rcon_ok
    }
    pub fn event(&mut self, msg: impl Into<String>) {
        let line = format!("[{}] {}", chrono::Local::now().format("%H:%M:%S"), msg.into());
        self.events.push_back(line);
        while self.events.len() > 300 {
            self.events.pop_front();
        }
    }
}

pub fn parse_stats(out: &str) -> Option<EngineStats> {
    let mut lines = out.lines();
    while let Some(l) = lines.next() {
        if l.trim_start().starts_with("CPU") && l.contains("FPS") {
            let v: Vec<f32> = lines.next()?.split_whitespace().filter_map(|x| x.parse().ok()).collect();
            if v.len() >= 7 {
                return Some(EngineStats {
                    cpu: v[0],
                    in_kbs: v[1],
                    out_kbs: v[2],
                    uptime_min: v[3],
                    users: v[4] as i32,
                    fps: v[5],
                    players: v[6] as i32,
                });
            }
        }
    }
    None
}

pub fn parse_dash(out: &str) -> (Option<Dash>, Vec<Player>) {
    let mut dash = None;
    let mut players = Vec::new();
    for l in out.lines() {
        if let Some(j) = l.find("XPMDASH_P:") {
            if let Ok(p) = serde_json::from_str::<Player>(&l[j + 10..]) {
                players.push(p);
            }
        } else if let Some(j) = l.find("XPMDASH:") {
            dash = serde_json::from_str::<Dash>(&l[j + 8..]).ok();
        }
    }
    players.sort_by(|a, b| b.frags.cmp(&a.frags).then(a.idx.cmp(&b.idx)));
    (dash, players)
}

pub fn parse_bots(out: &str) -> Option<BotStatus> {
    let i = out.find("XPMBOTS:")?;
    let line = out[i + 8..].lines().next()?;
    serde_json::from_str(line).ok()
}
