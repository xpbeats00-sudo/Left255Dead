//! Start / stop / restart the server process.
use crate::config::Settings;
use anyhow::{bail, Context, Result};
use std::os::windows::process::CommandExt;
use std::path::Path;

const CREATE_NEW_CONSOLE: u32 = 0x0000_0010;
const CREATE_NO_WINDOW: u32 = 0x0800_0000;

/// A console tool (powercfg, wevtutil, taskkill) run without flashing a cmd window.
/// The app is a GUI-subsystem exe, so every console child would otherwise get its own window.
pub fn quiet(program: &str) -> std::process::Command {
    let mut c = std::process::Command::new(program);
    c.creation_flags(CREATE_NO_WINDOW);
    c
}

/// Starts the server: with `headless_console` (default) srcds gets a hidden console and its output
/// is streamed into the dashboard; otherwise the launcher .bat runs in a visible window.
pub fn start(s: &Settings) -> Result<()> {
    if s.headless_console { start_headless(s) } else { start_visible(s) }
}

/// Reads the launcher .bat so it stays the single source of server settings: runs its
/// `net start <service>` steps and port wait quietly, then launches its srcds.exe line with
/// -condebug (console output -> left4dead2/console.log) in a hidden console. srcds -console needs a
/// real console to poll for typed input (a redirected one fails with "CTextConsoleWin32::GetLine"),
/// so the console exists but its window is never shown; commands go through RCON instead.
fn start_headless(s: &Settings) -> Result<()> {
    let dir = Path::new(&s.server_dir);
    let bat = dir.join(&s.launcher);
    let txt = std::fs::read_to_string(&bat).with_context(|| format!("read {}", bat.display()))?;

    for svc in txt.lines().filter_map(|l| l.trim().strip_prefix("net start ").map(|x| x.trim().to_string())) {
        let running = quiet("sc").args(["query", &svc]).output().map(|o| String::from_utf8_lossy(&o.stdout).contains("RUNNING")).unwrap_or(false);
        if !running {
            let _ = quiet("net").args(["start", &svc]).status();
        }
    }
    if let Some(port) = regex::Regex::new(r"Connect\('127\.0\.0\.1',\s*(\d+)\)").unwrap().captures(&txt).and_then(|c| c[1].parse::<u16>().ok()) {
        let addr = std::net::SocketAddr::from(([127, 0, 0, 1], port));
        for _ in 0..20 {
            if std::net::TcpStream::connect_timeout(&addr, std::time::Duration::from_secs(1)).is_ok() {
                break;
            }
            std::thread::sleep(std::time::Duration::from_secs(1));
        }
    }

    let line = txt.lines().find(|l| l.to_lowercase().contains("srcds.exe")).context("no srcds.exe line in the launcher")?;
    let at = line.to_lowercase().find("srcds.exe").unwrap() + "srcds.exe".len();
    let dirs = format!("{}\\", dir.display());
    let mut args = line[at..].trim_start_matches('"').trim().replace("%~dp0", &dirs);
    if !args.to_lowercase().contains("-condebug") {
        args.push_str(" -condebug");
    }
    spawn_hidden_console(&dir.join("srcds.exe"), &args, dir)
}

fn spawn_hidden_console(exe: &Path, args: &str, cwd: &Path) -> Result<()> {
    use windows::Win32::Foundation::CloseHandle;
    use windows::Win32::System::Threading::{CreateProcessW, CREATE_NEW_CONSOLE, PROCESS_INFORMATION, STARTF_USESHOWWINDOW, STARTUPINFOW};
    use windows::core::{PCWSTR, PWSTR};
    let wide = |s: &str| -> Vec<u16> { s.encode_utf16().chain(std::iter::once(0)).collect() };
    let mut cmdline = wide(&format!("\"{}\" {}", exe.display(), args));
    let cwd_w = wide(&cwd.display().to_string());
    let si = STARTUPINFOW { cb: std::mem::size_of::<STARTUPINFOW>() as u32, dwFlags: STARTF_USESHOWWINDOW, wShowWindow: 0 /* SW_HIDE */, ..Default::default() };
    let mut pi = PROCESS_INFORMATION::default();
    unsafe {
        CreateProcessW(PCWSTR::null(), Some(PWSTR(cmdline.as_mut_ptr())), None, None, false, CREATE_NEW_CONSOLE, None, PCWSTR(cwd_w.as_ptr()), &si, &mut pi)
            .with_context(|| format!("start {}", exe.display()))?;
        let _ = CloseHandle(pi.hThread);
        let _ = CloseHandle(pi.hProcess);
    }
    hide_windows_of(pi.dwProcessId);
    Ok(())
}

/// srcds shows its console window itself during startup (ignoring SW_HIDE), so keep hiding any
/// visible top-level window the process owns for the first minute.
fn hide_windows_of(pid: u32) {
    use windows::Win32::Foundation::{HWND, LPARAM};
    use windows::Win32::UI::WindowsAndMessaging::{EnumWindows, GetWindowThreadProcessId, IsWindowVisible, ShowWindow, SW_HIDE};
    unsafe extern "system" fn cb(h: HWND, l: LPARAM) -> windows::core::BOOL {
        let mut owner = 0u32;
        unsafe {
            GetWindowThreadProcessId(h, Some(&mut owner));
            if owner == l.0 as u32 && IsWindowVisible(h).as_bool() {
                let _ = ShowWindow(h, SW_HIDE);
            }
        }
        true.into()
    }
    std::thread::spawn(move || {
        for _ in 0..300 {
            std::thread::sleep(std::time::Duration::from_millis(200));
            unsafe { let _ = EnumWindows(Some(cb), LPARAM(pid as isize)); }
        }
    });
}

/// Runs the configured launcher .bat in its own console window (as if double-clicked).
fn start_visible(s: &Settings) -> Result<()> {
    let dir = Path::new(&s.server_dir);
    let bat = dir.join(&s.launcher);
    if !bat.exists() {
        bail!("launcher not found: {}", bat.display());
    }
    std::process::Command::new("cmd.exe")
        .arg("/c")
        .arg(&bat)
        .current_dir(dir)
        .creation_flags(CREATE_NEW_CONSOLE)
        .spawn()
        .with_context(|| format!("start {}", bat.display()))?;
    Ok(())
}

/// Hard stop when RCON `quit` didn't work.
pub fn kill(pid: u32) -> Result<()> {
    let st = quiet("taskkill").args(["/PID", &pid.to_string(), "/F"]).status()?;
    if !st.success() {
        bail!("taskkill failed for PID {pid}");
    }
    Ok(())
}

/// Official maps available to the server: maps/*.bsp inside pak01_dir.vpk plus loose maps.
pub fn list_maps(s: &Settings) -> Vec<String> {
    let mut maps = std::collections::BTreeSet::new();
    let game = s.game_dir();
    if let Ok(v) = crate::vpk::Vpk::open(&game.join("pak01_dir.vpk")) {
        for n in v.names() {
            if let Some(m) = n.strip_prefix("maps/").and_then(|x| x.strip_suffix(".bsp")) {
                if !m.contains('/') {
                    maps.insert(m.to_string());
                }
            }
        }
    }
    for d in ["left4dead2_dlc1", "left4dead2_dlc2", "left4dead2_dlc3", "update"] {
        if let Ok(v) = crate::vpk::Vpk::open(&Path::new(&s.server_dir).join(d).join("pak01_dir.vpk")) {
            for n in v.names() {
                if let Some(m) = n.strip_prefix("maps/").and_then(|x| x.strip_suffix(".bsp")) {
                    maps.insert(m.to_string());
                }
            }
        }
    }
    // Campaign maps ship as loose .bsp files spread over several game folders.
    for d in ["left4dead2", "left4dead2_dlc1", "left4dead2_dlc2", "left4dead2_dlc3", "left4dead2_lv", "update"] {
        if let Ok(rd) = std::fs::read_dir(Path::new(&s.server_dir).join(d).join("maps")) {
            for e in rd.flatten() {
                let n = e.file_name().to_string_lossy().to_string();
                if let Some(m) = n.strip_suffix(".bsp") {
                    maps.insert(m.to_string());
                }
            }
        }
    }
    let _ = &game;
    // Hide Valve's internal dev/test maps (no images, not playable content).
    const DEV: [&str; 8] = ["background", "credits", "test", "styleguide", "curling", "tutorial", "devtest", "zoo_"];
    maps.into_iter().filter(|m| !DEV.iter().any(|d| m.contains(d))).collect()
}


/// Finds installer\Install-Left255Dead.bat next to (or above) the dashboard exe and runs it in a console window
/// for the configured server folder. The installer installs the dedicated server if it is missing, then patches it.
pub fn run_installer(s: &Settings) -> Result<std::path::PathBuf> {
    let exe = std::env::current_exe()?;
    let bat = exe.ancestors().map(|d| d.join("installer").join("Install-Left255Dead.bat")).find(|p| p.exists())
        .context("installer\\Install-Left255Dead.bat not found next to the dashboard (run the dashboard from the Left 255 Dead repo)")?;
    std::process::Command::new("cmd.exe")
        .arg("/c")
        .arg(&bat)
        .arg("-ServerDir")
        .arg(&s.server_dir)
        .creation_flags(CREATE_NEW_CONSOLE)
        .spawn()
        .with_context(|| format!("start {}", bat.display()))?;
    Ok(bat)
}

/// Finds client\Join-Left255Dead.bat next to (or above) the dashboard exe and runs it in a console window.
/// It starts the player's own game with -insecure, loads the client patch and connects to this server's port.
pub fn join_game(s: &Settings) -> Result<std::path::PathBuf> {
    let exe = std::env::current_exe()?;
    let bat = exe.ancestors().map(|d| d.join("client").join("Join-Left255Dead.bat")).find(|p| p.exists())
        .context("client\\Join-Left255Dead.bat not found next to the dashboard (run the dashboard from the Left 255 Dead folder)")?;
    std::process::Command::new("cmd.exe")
        .arg("/c")
        .arg(&bat)
        .arg("-Port")
        .arg(s.port.to_string())
        .creation_flags(CREATE_NEW_CONSOLE)
        .spawn()
        .with_context(|| format!("start {}", bat.display()))?;
    Ok(bat)
}
