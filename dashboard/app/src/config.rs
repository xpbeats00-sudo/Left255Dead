//! Settings (saved to %APPDATA%\XPM-Dashboard\settings.json) plus values read from the
//! server's own config files, so passwords are never duplicated into the app's settings.
use anyhow::{Context, Result};
use regex::Regex;
use serde::{Deserialize, Serialize};
use std::path::{Path, PathBuf};

#[derive(Clone, Debug, Serialize, Deserialize)]
#[serde(default)]
pub struct Settings {
    /// Folder containing srcds.exe (e.g. C:\Left255Dead\server).
    pub server_dir: String,
    /// Launcher batch file relative to server_dir.
    pub launcher: String,
    /// Address for RCON and A2S. Empty = first LAN IPv4 of this PC.
    pub host: String,
    pub port: u16,
    /// Seconds between telemetry polls.
    pub poll_secs: f32,
    /// Folder with the icon VPKs.
    pub icon_dir: String,
    /// Write telemetry CSV under %APPDATA%\XPM-Dashboard\history.
    pub record_history: bool,
    /// Folder of .mp4 files played as the animated background (empty = none).
    pub wallpaper_dir: String,
    /// Start srcds with a hidden console and show its live output in the dashboard
    /// (Advanced page) instead of Valve's console window.
    pub headless_console: bool,
}

impl Default for Settings {
    fn default() -> Self {
        Settings {
            server_dir: r"C:\Left255Dead\server".into(),
            launcher: "start_left255dead.bat".into(),
            host: String::new(),
            port: 27015,
            poll_secs: 2.0,
            icon_dir: String::new(),   // optional: folder with your own art / VPK icon packs
            record_history: true,
            wallpaper_dir: String::new(),   // optional: folder of .mp4 background loops
            headless_console: true,
        }
    }
}

pub fn app_dir() -> PathBuf {
    let d = dirs::config_dir().unwrap_or_else(|| PathBuf::from(".")).join("XPM-Dashboard");
    let _ = std::fs::create_dir_all(&d);
    d
}

/// Settings file: %APPDATA%\XPM-Dashboard\settings.json, or the file named by XPM_DASH_SETTINGS
/// (lets a second instance, e.g. for a test server, keep its own settings).
pub fn settings_path() -> PathBuf {
    std::env::var_os("XPM_DASH_SETTINGS").map(PathBuf::from).unwrap_or_else(|| app_dir().join("settings.json"))
}

/// Telemetry CSV folder: next to the settings file, so an XPM_DASH_SETTINGS instance keeps its own history.
pub fn history_dir() -> PathBuf {
    settings_path().parent().map(|p| p.join("history")).unwrap_or_else(|| app_dir().join("history"))
}

impl Settings {
    pub fn load() -> Self {
        std::fs::read_to_string(settings_path())
            .ok()
            .and_then(|s| serde_json::from_str(&s).ok())
            .unwrap_or_default()
    }
    pub fn save(&self) -> Result<()> {
        std::fs::write(settings_path(), serde_json::to_string_pretty(self)?)?;
        Ok(())
    }
    pub fn game_dir(&self) -> PathBuf {
        Path::new(&self.server_dir).join("left4dead2")
    }
    /// What the UI shows instead of the address: never an IP.
    pub fn addr_display(&self) -> String {
        format!("Local server · port {}", self.port)
    }
    pub fn addr(&self) -> String {
        let host = if self.host.trim().is_empty() { lan_ipv4().unwrap_or_else(|| "127.0.0.1".into()) } else { self.host.trim().to_string() };
        format!("{host}:{}", self.port)
    }
}

/// First private IPv4 the OS would use for LAN traffic (srcds binds 0.0.0.0, but answers on LAN IPs).
pub fn lan_ipv4() -> Option<String> {
    let s = std::net::UdpSocket::bind("0.0.0.0:0").ok()?;
    s.connect("192.168.0.1:9").ok()?;
    let ip = s.local_addr().ok()?.ip().to_string();
    if ip.starts_with("0.") { None } else { Some(ip) }
}

/// rcon_password from cfg/server.cfg.
pub fn rcon_password(s: &Settings) -> Result<String> {
    let cfg = std::fs::read_to_string(s.game_dir().join("cfg").join("server.cfg")).context("read server.cfg")?;
    let re = Regex::new(r#"(?m)^\s*rcon_password\s+"([^"]*)""#).unwrap();
    Ok(re.captures(&cfg).context("rcon_password not set in server.cfg")?[1].to_string())
}

#[derive(Clone, Debug, Default)]
pub struct DbConfig {
    pub host: String,
    pub port: u16,
    pub database: String,
    pub user: String,
    pub pass: String,
}

/// The "xpmod" entry of addons/sourcemod/configs/databases.cfg.
pub fn db_config(s: &Settings) -> Result<DbConfig> {
    let path = s.game_dir().join(r"addons\sourcemod\configs\databases.cfg");
    let txt = std::fs::read_to_string(&path).with_context(|| format!("read {}", path.display()))?;
    let start = txt.find("\"xpmod\"").context("no \"xpmod\" entry in databases.cfg")?;
    let block = &txt[start..];
    let block = &block[..block.find('}').unwrap_or(block.len())];
    let get = |k: &str| -> String {
        let re = Regex::new(&format!(r#""{k}"\s+"([^"]*)""#)).unwrap();
        re.captures(block).map(|c| c[1].to_string()).unwrap_or_default()
    };
    Ok(DbConfig {
        host: get("host"),
        port: get("port").parse().unwrap_or(3306),
        database: get("database"),
        user: get("user"),
        pass: get("pass"),
    })
}


/// Masks every IPv4 address in text shown on screen (logs, console, errors): "192.168.1.5:27015" -> "•.•.•.•:27015".
pub fn redact_ipv4(s: &str) -> String {
    static RE: std::sync::OnceLock<Regex> = std::sync::OnceLock::new();
    RE.get_or_init(|| Regex::new(r"\b(?:\d{1,3}\.){3}\d{1,3}\b").unwrap()).replace_all(s, "•.•.•.•").into_owned()
}
