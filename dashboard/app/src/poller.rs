//! Background collector. Runs on its own thread so a slow or dead server never freezes the UI.
use crate::config::{self, Settings};
use crate::logs::LogTailer;
use crate::model::{self, CrashRecord, Gpu, Sample, State, HISTORY_MAX, LOG_MAX};
use crate::{a2s, rcon::Rcon};
use parking_lot::{Mutex, RwLock};
use std::io::Write;
use std::path::Path;
use std::sync::Arc;
use std::time::{Duration, Instant};
use sysinfo::{Disks, ProcessesToUpdate, System};

pub struct Shared {
    pub state: Mutex<State>,
    pub settings: RwLock<Settings>,
    /// Commands queued by the UI, run on the poller's RCON connection.
    pub rcon_queue: Mutex<Vec<(String, bool)>>,
    pub console: Mutex<Vec<String>>,
}

/// Most console lines kept in memory for the console page.
pub const CONSOLE_MAX: usize = 5000;

pub fn push_console(shared: &Shared, lines: impl IntoIterator<Item = String>) {
    let mut c = shared.console.lock();
    c.extend(lines);
    let n = c.len();
    if n > CONSOLE_MAX {
        c.drain(..n - CONSOLE_MAX);
    }
}

/// Streams left4dead2/console.log (written by srcds -condebug) into the console page every 250 ms.
/// Starts at the current end of the file, so only output from now on is shown.
fn spawn_console_tail(shared: Arc<Shared>, ctx: eframe::egui::Context) {
    use std::io::{Read, Seek, SeekFrom};
    std::thread::Builder::new()
        .name("xpm-console".into())
        .spawn(move || {
            let mut path = std::path::PathBuf::new();
            let mut pos: Option<u64> = None;
            let mut partial = String::new();
            loop {
                std::thread::sleep(Duration::from_millis(250));
                let p = shared.settings.read().game_dir().join("console.log");
                if p != path {
                    path = p;
                    pos = None;
                    partial.clear();
                }
                let Ok(mut f) = std::fs::File::open(&path) else { continue };
                let len = f.metadata().map(|m| m.len()).unwrap_or(0);
                let start = match pos {
                    None => len,
                    Some(x) if x <= len => x,
                    _ => 0, // file was truncated / recreated
                };
                pos = Some(start);
                if len <= start {
                    continue;
                }
                let take = (len - start).min(512 * 1024);
                let mut buf = vec![0u8; take as usize];
                if f.seek(SeekFrom::Start(start)).is_err() || f.read_exact(&mut buf).is_err() {
                    continue;
                }
                pos = Some(start + take);
                partial.push_str(&String::from_utf8_lossy(&buf));
                let mut lines: Vec<String> = partial.split('\n').map(|l| l.trim_end_matches('\r').to_string()).collect();
                partial = lines.pop().unwrap_or_default(); // keep an unfinished last line for the next read
                if !lines.is_empty() {
                    push_console(&shared, lines);
                    ctx.request_repaint();
                }
            }
        })
        .expect("spawn console tail");
}

pub fn spawn(shared: Arc<Shared>, ctx: eframe::egui::Context) {
    spawn_console_tail(shared.clone(), ctx.clone());
    std::thread::Builder::new()
        .name("xpm-poller".into())
        .spawn(move || run(shared, ctx))
        .expect("spawn poller");
}

struct HostProbe {
    sys: System,
    nvml: Option<nvml_wrapper::Nvml>,
    nvml_err: String,
    last_plan: Instant,
    plan: String,
}

impl HostProbe {
    fn new() -> Self {
        let sys = System::new_all().unwrap_or_else(|_| System::new().expect("sysinfo"));
        let (nvml, nvml_err) = match nvml_wrapper::Nvml::init() {
            Ok(n) => (Some(n), String::new()),
            Err(e) => (None, format!("NVML unavailable: {e}")),
        };
        HostProbe { sys, nvml, nvml_err, last_plan: Instant::now() - Duration::from_secs(3600), plan: String::new() }
    }

    fn sample(&mut self, server_dir: &str, h: &mut model::Host) {
        self.sys.refresh_cpu_usage();
        self.sys.refresh_memory();
        self.sys.refresh_processes(ProcessesToUpdate::All, true);
        let cpus = self.sys.cpus();
        h.cores = cpus.len();
        h.cpu_name = cpus.first().map(|c| c.brand().trim().to_string()).unwrap_or_default();
        h.per_core = cpus.iter().map(|c| c.usage()).collect();
        h.cpu_pct = self.sys.global_cpu_usage();
        h.ram_used_mb = self.sys.used_memory() as f32 / 1_048_576.0;
        h.ram_total_mb = self.sys.total_memory() as f32 / 1_048_576.0;

        // Disk holding the server.
        if let Ok(disks) = Disks::new_with_refreshed_list() {
            let drive = server_dir.chars().next().unwrap_or('C').to_ascii_uppercase();
            for d in disks.iter() {
                if d.mount_point().to_string_lossy().to_ascii_uppercase().starts_with(drive) {
                    h.disk_total_gb = d.total_space() as f32 / 1e9;
                    h.disk_used_gb = (d.total_space() - d.available_space()) as f32 / 1e9;
                }
            }
        }

        // srcds.exe belonging to this server folder.
        let want = Path::new(server_dir).join("srcds.exe").to_string_lossy().to_lowercase();
        h.srcds_pid = None;
        for (pid, p) in self.sys.processes() {
            if p.exe().map(|e| e.to_string_lossy().to_lowercase() == want).unwrap_or(false) {
                h.srcds_pid = Some(pid.as_u32());
                // sysinfo reports percent of one core summed over threads.
                h.srcds_core_pct = p.cpu_usage();
                h.srcds_mem_mb = p.memory() as f32 / 1_048_576.0;
            }
        }
        if h.srcds_pid.is_none() {
            h.srcds_core_pct = 0.0;
            h.srcds_mem_mb = 0.0;
        }

        // GPU (NVIDIA via NVML).
        h.gpu = None;
        h.gpu_error = self.nvml_err.clone();
        if let Some(n) = &self.nvml {
            match n.device_by_index(0) {
                Ok(d) => {
                    let mut g = Gpu { name: d.name().unwrap_or_default(), ..Default::default() };
                    if let Ok(u) = d.utilization_rates() {
                        g.util_pct = u.gpu as f32;
                    }
                    if let Ok(m) = d.memory_info() {
                        g.mem_used_mb = m.used as f32 / 1_048_576.0;
                        g.mem_total_mb = m.total as f32 / 1_048_576.0;
                    }
                    if let Ok(t) = d.temperature(nvml_wrapper::enum_wrappers::device::TemperatureSensor::Gpu) {
                        g.temp_c = t as f32;
                    }
                    h.gpu = Some(g);
                }
                Err(e) => h.gpu_error = format!("GPU 0: {e}"),
            }
        }

        if self.last_plan.elapsed() > Duration::from_secs(60) {
            self.last_plan = Instant::now();
            self.plan = crate::control::quiet("powercfg")
                .arg("/getactivescheme")
                .output()
                .ok()
                .and_then(|o| {
                    let s = String::from_utf8_lossy(&o.stdout).to_string();
                    s.split('(').nth(1).map(|x| x.trim_end().trim_end_matches(')').to_string())
                })
                .unwrap_or_default();
        }
        h.power_plan = self.plan.clone();
    }
}

/// Latest srcds crash records from the Windows Application log (Event ID 1000).
pub fn query_crashes() -> Vec<CrashRecord> {
    let out = crate::control::quiet("wevtutil")
        .args(["qe", "Application", "/q:*[System[(EventID=1000)]]", "/c:30", "/rd:true", "/f:text"])
        .output();
    let Ok(out) = out else { return vec![] };
    let txt = String::from_utf8_lossy(&out.stdout);
    let mut v = Vec::new();
    for ev in txt.split("Event[").skip(1) {
        if !ev.to_lowercase().contains("srcds.exe") {
            continue;
        }
        let when = ev.lines().find(|l| l.trim_start().starts_with("Date:")).map(|l| l.trim().trim_start_matches("Date:").trim().to_string()).unwrap_or_default();
        let grab = |k: &str| ev.lines().find(|l| l.contains(k)).map(|l| l.split(':').skip(1).collect::<Vec<_>>().join(":").trim().to_string()).unwrap_or_default();
        let detail = format!(
            "module {} · exception {} · offset {} · path {}",
            grab("Faulting module name"),
            grab("Exception code"),
            grab("Fault offset"),
            grab("Faulting application path")
        );
        v.push(CrashRecord { when, detail });
    }
    v
}

fn run(shared: Arc<Shared>, ctx: eframe::egui::Context) {
    let mut probe = HostProbe::new();
    let mut rcon: Option<Rcon> = None;
    let mut tailer: Option<(String, LogTailer)> = None;
    let mut last_pid: Option<u32> = None;
    let mut last_crash_check = Instant::now() - Duration::from_secs(3600);
    let t0 = Instant::now();
    let mut csv: Option<(String, std::fs::File)> = None;

    loop {
        let settings = shared.settings.read().clone();
        let started = Instant::now();

        // --- host
        let mut host = shared.state.lock().host.clone();
        probe.sample(&settings.server_dir, &mut host);

        // --- A2S
        let addr = settings.addr();
        let (a2s, a2s_error) = match a2s::query(&addr) {
            Ok(i) => (Some(i), String::new()),
            Err(e) => (None, e.to_string()),
        };

        // --- RCON
        let mut rcon_error = String::new();
        let mut stats = None;
        let mut dash = None;
        let mut players = Vec::new();
        let mut dash_error = String::new();
        let mut bots = None;
        let mut console_out = Vec::new();
        if a2s.is_some() || host.srcds_pid.is_some() {
            if rcon.is_none() {
                match config::rcon_password(&settings).and_then(|pw| Rcon::connect(&addr, &pw)) {
                    Ok(r) => rcon = Some(r),
                    Err(e) => rcon_error = e.to_string(),
                }
            }
            if let Some(r) = rcon.as_mut() {
                let queued: Vec<(String, bool)> = std::mem::take(&mut *shared.rcon_queue.lock());
                let mut failed = false;
                for (cmd, echo) in queued {
                    match r.exec(&cmd) {
                        Ok(o) => {
                            if echo {
                                console_out.push(format!("] {cmd}"));
                                console_out.extend(o.lines().map(|l| l.to_string()));
                            }
                        }
                        Err(e) => {
                            console_out.push(format!("] {cmd}  -> error: {e}"));
                            failed = true;
                        }
                    }
                }
                match r.exec("stats") {
                    Ok(o) => stats = model::parse_stats(&o),
                    Err(e) => {
                        rcon_error = e.to_string();
                        failed = true;
                    }
                }
                if !failed {
                    match r.exec("xpm_dash all") {   // "all": per-player lines even above 64 clients (the Players page needs every bot)
                        Ok(o) if o.contains("XPMDASH:") => (dash, players) = model::parse_dash(&o),
                        Ok(o) if o.to_lowercase().contains("unknown command") => {
                            dash_error = "xpm_dashboard plugin not loaded on the server (Unknown command \"xpm_dash\")".into()
                        }
                        Ok(_) => dash_error = "xpm_dash returned no data".into(),
                        Err(e) => {
                            rcon_error = e.to_string();
                            failed = true;
                        }
                    }
                }
                if !failed {
                    if let Ok(o) = r.exec("xpm_bots_status") {
                        bots = model::parse_bots(&o);
                    }
                }
                // The engine's "stats" FPS column does not track real simulation speed under load (it read a flat
                // 10.0 while the server ran ~45 ticks/s). Prefer the plugin's own measurement when it has one.
                if let (Some(s), Some(d)) = (stats.as_mut(), dash.as_ref()) {
                    if d.tps > 0.0 {
                        s.fps = d.tps;
                    }
                }
                if failed {
                    rcon = None;
                }
            }
        } else {
            rcon = None;
        }

        // --- logs
        let game_dir = settings.game_dir().to_string_lossy().to_string();
        if tailer.as_ref().map(|(d, _)| d != &game_dir).unwrap_or(true) {
            tailer = Some((game_dir.clone(), LogTailer::new(&settings.game_dir())));
        }
        let new_logs = tailer.as_mut().map(|(_, t)| t.poll()).unwrap_or_default();

        // --- crash records (every 30 s, and immediately when srcds vanishes)
        let vanished = last_pid.is_some() && host.srcds_pid.is_none();
        let crashes = if vanished || last_crash_check.elapsed() > Duration::from_secs(30) {
            last_crash_check = Instant::now();
            Some(query_crashes())
        } else {
            None
        };

        // --- commit
        {
            let mut st = shared.state.lock();
            if vanished {
                let expected = st.expected_running;
                st.event(if expected { "srcds.exe exited unexpectedly (possible crash)" } else { "srcds.exe stopped" });
            }
            if last_pid.is_none() && host.srcds_pid.is_some() {
                st.event(format!("srcds.exe running (PID {})", host.srcds_pid.unwrap()));
            }
            st.host = host.clone();
            st.a2s = a2s.clone();
            st.a2s_error = a2s_error;
            st.rcon_ok = rcon.is_some() && rcon_error.is_empty();
            st.rcon_error = rcon_error;
            st.stats = stats.clone();
            st.dash_error = dash_error;
            st.bots = bots;
            if dash.is_some() || !st.rcon_ok {
                st.dash = dash.clone();
                st.players = players;
            }
            if let Some(c) = crashes {
                st.crashes = c;
            }
            for l in new_logs {
                st.logs.push_back(l);
            }
            while st.logs.len() > LOG_MAX {
                st.logs.pop_front();
            }

            if st.online() {
                let fps = stats.as_ref().map(|s| s.fps).unwrap_or(0.0);
                let d = st.dash.clone().unwrap_or_default();
                let humans: Vec<&model::Player> = st.players.iter().filter(|p| !p.bot).collect();
                let avg_ping = if humans.is_empty() { 0.0 } else { humans.iter().map(|p| p.ping_ms).sum::<f32>() / humans.len() as f32 };
                let s = Sample {
                    t: t0.elapsed().as_secs_f64(),
                    fps,
                    frame_ms: if fps > 0.0 { 1000.0 / fps } else { 0.0 },
                    srcds_core_pct: host.srcds_core_pct,
                    engine_cpu: stats.as_ref().map(|s| s.cpu).unwrap_or(0.0),
                    host_cpu: host.cpu_pct,
                    gpu: host.gpu.as_ref().map(|g| g.util_pct).unwrap_or(0.0),
                    ram_pct: if host.ram_total_mb > 0.0 { host.ram_used_mb / host.ram_total_mb * 100.0 } else { 0.0 },
                    disk_pct: if host.disk_total_gb > 0.0 { host.disk_used_gb / host.disk_total_gb * 100.0 } else { 0.0 },
                    srcds_mem_mb: host.srcds_mem_mb,
                    players: d.humans + d.bots,
                    humans: d.humans,
                    bots: d.bots,
                    commons: d.commons,
                    si: d.si_alive,
                    entities: d.entities,
                    in_kbs: stats.as_ref().map(|s| s.in_kbs).unwrap_or(0.0),
                    out_kbs: stats.as_ref().map(|s| s.out_kbs).unwrap_or(0.0),
                    avg_ping,
                };
                if fps > 0.0 {
                    st.worst_fps = Some(st.worst_fps.map_or(fps, |w| w.min(fps)));
                    st.worst_frame_ms = st.worst_frame_ms.max(s.frame_ms);
                }
                st.peak_entities = st.peak_entities.max(d.entities);
                st.peak_commons = st.peak_commons.max(d.commons);
                st.peak_core_pct = st.peak_core_pct.max(host.srcds_core_pct);
                st.peak_mem_mb = st.peak_mem_mb.max(host.srcds_mem_mb);
                if settings.record_history {
                    write_csv(&mut csv, &s, &d.map);
                }
                st.history.push_back(s);
                while st.history.len() > HISTORY_MAX {
                    st.history.pop_front();
                }
            }
            st.last_poll = chrono::Local::now().format("%H:%M:%S").to_string();
        }
        if !console_out.is_empty() {
            push_console(&shared, console_out);
        }
        last_pid = host.srcds_pid;
        ctx.request_repaint();

        let wait = Duration::from_secs_f32(settings.poll_secs.clamp(0.5, 30.0));
        let spent = started.elapsed();
        // Wake early if the UI queued a command.
        let deadline = Instant::now() + wait.saturating_sub(spent);
        while Instant::now() < deadline {
            if !shared.rcon_queue.lock().is_empty() {
                break;
            }
            std::thread::sleep(Duration::from_millis(100));
        }
    }
}

fn write_csv(csv: &mut Option<(String, std::fs::File)>, s: &Sample, map: &str) {
    let day = chrono::Local::now().format("%Y-%m-%d").to_string();
    if csv.as_ref().map(|(d, _)| d != &day).unwrap_or(true) {
        let dir = config::history_dir();
        let _ = std::fs::create_dir_all(&dir);
        let path = dir.join(format!("telemetry-{day}.csv"));
        let new = !path.exists();
        if let Ok(mut f) = std::fs::OpenOptions::new().create(true).append(true).open(&path) {
            if new {
                let _ = writeln!(f, "time,map,fps,frame_ms,srcds_core_pct,engine_cpu,host_cpu,gpu,ram_pct,srcds_mem_mb,players,humans,bots,commons,si,entities,in_kbs,out_kbs,avg_ping");
            }
            *csv = Some((day, f));
        }
    }
    if let Some((_, f)) = csv.as_mut() {
        let _ = writeln!(
            f,
            "{},{},{:.1},{:.1},{:.1},{:.1},{:.1},{:.1},{:.1},{:.0},{},{},{},{},{},{},{:.1},{:.1},{:.0}",
            chrono::Local::now().format("%H:%M:%S"),
            map,
            s.fps,
            s.frame_ms,
            s.srcds_core_pct,
            s.engine_cpu,
            s.host_cpu,
            s.gpu,
            s.ram_pct,
            s.srcds_mem_mb,
            s.players,
            s.humans,
            s.bots,
            s.commons,
            s.si,
            s.entities,
            s.in_kbs,
            s.out_kbs,
            s.avg_ping
        );
    }
}
