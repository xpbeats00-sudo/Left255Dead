//! Gap/flaw detection. Each rule looks at live data, history, logs or config files and
//! reports what it found, with the evidence behind it.
use crate::config::Settings;
use crate::logs::Level;
use crate::model::State;

#[derive(Clone, Copy, Debug, PartialEq, Eq, PartialOrd, Ord)]
pub enum Severity {
    Critical,
    Warning,
    Info,
    Ok,
}

#[derive(Clone, Debug)]
pub struct Finding {
    pub severity: Severity,
    pub area: &'static str,
    pub title: String,
    pub evidence: String,
    pub fix: String,
}

fn f(severity: Severity, area: &'static str, title: impl Into<String>, evidence: impl Into<String>, fix: impl Into<String>) -> Finding {
    Finding { severity, area, title: title.into(), evidence: evidence.into(), fix: fix.into() }
}

fn read_cfg_value(path: &std::path::Path, key: &str) -> Option<String> {
    let txt = std::fs::read_to_string(path).ok()?;
    txt.lines().find_map(|l| {
        let l = l.trim();
        if l.starts_with("//") {
            return None;
        }
        let mut parts = l.splitn(2, char::is_whitespace);
        if parts.next()? == key { Some(parts.next()?.trim().trim_matches('"').to_string()) } else { None }
    })
}

pub fn evaluate(st: &State, s: &Settings) -> Vec<Finding> {
    let mut out = Vec::new();
    let game = s.game_dir();

    // ---------- connectivity
    if st.host.srcds_pid.is_none() {
        out.push(f(Severity::Info, "Server", "Server process not running", format!("No srcds.exe under {}", s.server_dir), "Start it from Server Control."));
    } else if st.a2s.is_none() {
        out.push(f(Severity::Critical, "Network", "Server not answering queries (A2S)", crate::config::redact_ipv4(&format!("{} · {}", s.addr_display(), st.a2s_error)), "Check the port/IP in Settings and Windows Firewall rules for srcds.exe."));
    }
    if st.host.srcds_pid.is_some() && !st.rcon_ok {
        out.push(f(Severity::Warning, "RCON", "RCON not connected", st.rcon_error.clone(), "Check rcon_password in cfg/server.cfg and that the server finished loading."));
    }
    if !st.dash_error.is_empty() {
        out.push(f(Severity::Warning, "Telemetry", "Dashboard plugin missing", st.dash_error.clone(), "Copy xpm_dashboard.smx into addons/sourcemod/plugins and run `sm plugins load xpm_dashboard`."));
    }

    // ---------- performance
    let recent: Vec<_> = st.history.iter().rev().take(30).collect();
    let tick = st.dash.as_ref().map(|d| d.tickrate).unwrap_or(30.0).max(1.0);
    if !recent.is_empty() {
        let below = recent.iter().filter(|x| x.fps > 0.0 && x.fps < tick).count();
        let pct = below * 100 / recent.len();
        if pct >= 20 {
            out.push(f(Severity::Critical, "Performance", format!("Server falling behind tick rate ({pct}% of recent samples)"),
                format!("{below}/{} samples had server FPS below the {tick:.0} tick rate", recent.len()),
                "Reduce bots/commons, set abm_loglevel 0, use a High performance power plan. See PERFORMANCE-PROFILE.md."));
        }
        let peak_core = recent.iter().map(|x| x.srcds_core_pct).fold(0.0, f32::max);
        if peak_core >= 80.0 {
            out.push(f(Severity::Warning, "Performance", "Server near single-core saturation",
                format!("srcds.exe peaked at {peak_core:.0}% of one core (the simulation runs on one thread)"),
                "Fewer AI entities per server, or split players across more server instances."));
        }
    }
    if let Some(w) = st.worst_fps {
        if w < 20.0 {
            out.push(f(Severity::Warning, "Performance", "Frame-time spikes recorded this session",
                format!("Worst server FPS {w:.1} (frame {:.0} ms)", st.worst_frame_ms), "Check the Statistics page around the spike: players, commons and entities at that moment."));
        }
    }

    // ---------- engine limits
    if let Some(d) = &st.dash {
        let max_ent = if d.max_entities > 0 { d.max_entities } else { 2048 };
        let pct = d.entities * 100 / max_ent.max(1);
        if pct >= 85 {
            out.push(f(Severity::Critical, "Engine limit", "Entity count close to the 2048 limit", format!("{} / {max_ent} entities ({pct}%)", d.entities), "Lower common-infected limits; the engine crashes or refuses spawns at the limit."));
        } else if pct >= 60 {
            out.push(f(Severity::Warning, "Engine limit", "High entity usage", format!("{} / {max_ent} entities ({pct}%), peak this session {}", d.entities, st.peak_entities), "Watch this as player/bot counts grow."));
        }
        if d.maxclients > 32 {
            out.push(f(Severity::Info, "Engine limit", format!("maxclients is {} (above 32)", d.maxclients),
                "More than 32 slots needs the Left 255 Dead patch plugin on the server; human players above 32 also need the client patch.",
                "Check the console for \"[L255D] Left 255 Dead patch plugin loaded\" and see docs/CLIENT.md."));
        } else if d.maxclients > 31 {
            out.push(f(Severity::Warning, "Engine limit", "maxclients is 32", "L4DToolZ recommends 31 or fewer since The Last Stand update", "Use sv_setmax 31."));
        }
        if d.humans + d.bots >= d.maxclients - 1 && d.maxclients > 0 {
            out.push(f(Severity::Warning, "Capacity", "Client slots almost full", format!("{} of {} slots used (bots count too)", d.humans + d.bots, d.maxclients), "New special infected or players may fail to spawn/join."));
        }
    }
    if st.host.srcds_mem_mb > 1500.0 {
        out.push(f(Severity::Warning, "Memory", "srcds.exe memory near 32-bit limit", format!("{:.0} MB used; srcds.exe is not large-address-aware (2 GB max)", st.host.srcds_mem_mb), "Restart between long sessions; reduce addons."));
    }

    // ---------- players / network
    for p in st.players.iter().filter(|p| !p.bot) {
        if p.ping_ms > 150.0 || p.loss_pct > 2.0 {
            out.push(f(Severity::Warning, "Network", format!("Poor connection: {}", p.name), format!("ping {:.0} ms, loss {:.1}%", p.ping_ms, p.loss_pct), "Check Wi-Fi vs wired LAN and server rate settings."));
        }
    }

    // ---------- config checks
    let abm = game.join(r"cfg\sourcemod\abm.cfg");
    if let Some(v) = read_cfg_value(&abm, "abm_loglevel") {
        if v.trim() != "0" {
            out.push(f(Severity::Warning, "Config", format!("ABM debug logging is on (abm_loglevel {v})"), "Measured: up to 44% of samples under 30 FPS while bots spawn with logging on", "Set abm_loglevel \"0\" in cfg/sourcemod/abm.cfg."));
        }
    }
    let rate = read_cfg_value(&game.join(r"cfg\server.cfg"), "sm_cvar");
    if rate.is_some() {
        let first_map_failure = st.logs.iter().any(|l| l.text.contains("Unknown command \"sm_cvar\""));
        if first_map_failure {
            out.push(f(Severity::Warning, "Config", "server.cfg sm_cvar lines fail on the first map", "Log shows Unknown command \"sm_cvar\" (SourceMod not loaded yet when server.cfg runs)", "Move those lines to cfg/sourcemod/sourcemod.cfg, which runs after SourceMod loads."));
        }
    }
    if !st.host.power_plan.is_empty() && !st.host.power_plan.to_lowercase().contains("high") && !st.host.power_plan.to_lowercase().contains("ultimate") {
        out.push(f(Severity::Info, "Host", format!("Windows power plan: {}", st.host.power_plan), "The server is single-core-bound; Balanced lets that core clock down", "Switch to High performance while hosting."));
    }

    // ---------- logs
    let mut seen = std::collections::HashSet::new();
    for l in st.logs.iter().rev().take(2000) {
        let t = &l.text;
        let rule: Option<(Severity, &str, &str)> = if t.contains("Unable to obtain your Steam Auth ID") || t.contains("GetClientAuthId failed") {
            Some((Severity::Critical, "Players kicked: Steam ID not validated", "Run with sv_lan 0 so Steam can validate IDs (XPMod requires it)."))
        } else if t.contains("[SM] Exception reported") || t.contains("Blaming:") {
            Some((Severity::Warning, "Plugin exceptions in SourceMod error log", "Open the Logs page filtered to sm-errors; the 'Blaming' line names the plugin."))
        } else if t.contains("Failed to load plugin") {
            Some((Severity::Warning, "A plugin failed to load", "See the exact reason in the log line."))
        } else if t.contains("SQL Error") || t.contains("Could not connect to database") {
            Some((Severity::Warning, "Database errors from plugins", "Check the Database page and MariaDB_XPM service."))
        } else if t.contains("Host_Error") {
            Some((Severity::Critical, "Engine Host_Error", "The engine hit a fatal error; check the line and map."))
        } else if t.contains("CreateFakeClient failed") || t.contains("Server is full") {
            Some((Severity::Warning, "Ran out of client slots", "Bots and special infected share slots with players."))
        } else {
            None
        };
        if let Some((sev, title, fix)) = rule {
            if seen.insert(title) {
                out.push(f(sev, "Logs", title, t.chars().take(220).collect::<String>(), fix));
            }
        }
        let _ = l.level == Level::Error;
    }

    // ---------- crashes
    if let Some(c) = st.crashes.first() {
        out.push(f(Severity::Critical, "Crash", format!("{} srcds crash record(s) in the Windows event log", st.crashes.len()), format!("Latest {}: {}", c.when, c.detail), "See the Diagnostics crash table; repeated module/offset = same bug."));
    }

    if out.iter().all(|x| x.severity >= Severity::Info) && st.online() {
        out.push(f(Severity::Ok, "Summary", "No critical issues detected right now", "Live checks passed", ""));
    }
    out.sort_by_key(|x| x.severity);
    out
}
