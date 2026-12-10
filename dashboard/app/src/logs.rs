//! Tails the server's log files: the engine log (left4dead2/logs/L*.log) and SourceMod's
//! error log (addons/sourcemod/logs/errors_*.log). Lines are classified for the Logs page.
use std::fs::File;
use std::io::{Read, Seek, SeekFrom};
use std::path::{Path, PathBuf};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Level {
    Info,
    Warn,
    Error,
}

#[derive(Clone, Debug)]
pub struct LogLine {
    pub source: &'static str,
    pub level: Level,
    pub text: String,
}

struct Tail {
    source: &'static str,
    dir: PathBuf,
    prefix: &'static str,
    current: Option<PathBuf>,
    pos: u64,
}

impl Tail {
    fn newest(&self) -> Option<PathBuf> {
        let rd = std::fs::read_dir(&self.dir).ok()?;
        rd.filter_map(|e| e.ok())
            .filter(|e| {
                let n = e.file_name().to_string_lossy().to_lowercase();
                n.starts_with(self.prefix) && n.ends_with(".log")
            })
            .max_by_key(|e| e.metadata().and_then(|m| m.modified()).ok())
            .map(|e| e.path())
    }

    fn poll(&mut self, out: &mut Vec<LogLine>, first: bool) {
        let Some(newest) = self.newest() else { return };
        if self.current.as_ref() != Some(&newest) {
            self.pos = 0;
            self.current = Some(newest.clone());
        }
        let Ok(mut f) = File::open(&newest) else { return };
        let len = f.metadata().map(|m| m.len()).unwrap_or(0);
        if len < self.pos {
            self.pos = 0;
        }
        // On first read only show the last 16 KB.
        if first && len > 16_384 {
            self.pos = len - 16_384;
        }
        if f.seek(SeekFrom::Start(self.pos)).is_err() {
            return;
        }
        let mut buf = Vec::new();
        if f.read_to_end(&mut buf).is_err() {
            return;
        }
        // Only consume complete lines.
        let Some(last_nl) = buf.iter().rposition(|&c| c == b'\n') else { return };
        self.pos += (last_nl + 1) as u64;
        for line in String::from_utf8_lossy(&buf[..=last_nl]).lines() {
            let t = line.trim_end();
            if t.is_empty() {
                continue;
            }
            out.push(LogLine { source: self.source, level: classify(self.source, t), text: t.to_string() });
        }
    }
}

pub fn classify(source: &str, t: &str) -> Level {
    let l = t.to_lowercase();
    if source == "sm-errors"
        || l.contains("exception")
        || l.contains("error")
        || l.contains("failed")
        || l.contains("crash")
        || l.contains("unable to")
    {
        Level::Error
    } else if l.contains("warn")
        || l.contains("kicked")
        || l.contains("disconnected")
        || l.contains("timed out")
        || l.contains("unknown command")
        || l.contains("tank")
    {
        Level::Warn
    } else {
        Level::Info
    }
}

pub struct LogTailer {
    tails: Vec<Tail>,
    first: bool,
}

impl LogTailer {
    pub fn new(game_dir: &Path) -> Self {
        LogTailer {
            tails: vec![
                Tail { source: "engine", dir: game_dir.join("logs"), prefix: "l", current: None, pos: 0 },
                Tail { source: "sm-errors", dir: game_dir.join(r"addons\sourcemod\logs"), prefix: "errors_", current: None, pos: 0 },
                Tail { source: "sourcemod", dir: game_dir.join(r"addons\sourcemod\logs"), prefix: "l2", current: None, pos: 0 },
            ],
            first: true,
        }
    }

    pub fn poll(&mut self) -> Vec<LogLine> {
        let mut out = Vec::new();
        let first = self.first;
        for t in &mut self.tails {
            t.poll(&mut out, first);
        }
        self.first = false;
        out
    }
}
