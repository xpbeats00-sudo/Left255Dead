//! A2S_INFO UDP query (what the server browser sees).
use anyhow::{bail, Result};
use std::net::UdpSocket;
use std::time::{Duration, Instant};

#[derive(Clone, Debug, Default)]
pub struct A2sInfo {
    pub name: String,
    pub map: String,
    pub folder: String,
    pub game: String,
    pub players: u8,
    pub max_players: u8,
    pub bots: u8,
    pub vac: bool,
    pub version: String,
    pub ping_ms: f32,
}

fn cstr(b: &[u8], o: &mut usize) -> String {
    let start = *o;
    while *o < b.len() && b[*o] != 0 {
        *o += 1;
    }
    let s = String::from_utf8_lossy(&b[start..*o]).into_owned();
    *o += 1;
    s
}

pub fn query(addr: &str) -> Result<A2sInfo> {
    let sock = UdpSocket::bind("0.0.0.0:0")?;
    sock.set_read_timeout(Some(Duration::from_millis(1500)))?;
    let mut req = b"\xFF\xFF\xFF\xFFTSource Engine Query\0".to_vec();
    let t0 = Instant::now();
    sock.send_to(&req, addr)?;
    let mut buf = [0u8; 1400];
    let (mut n, _) = sock.recv_from(&mut buf)?;
    if n >= 9 && buf[4] == 0x41 {
        // Challenge: resend with the 4-byte challenge appended.
        req.extend_from_slice(&buf[5..9]);
        sock.send_to(&req, addr)?;
        n = sock.recv_from(&mut buf)?.0;
    }
    let ping_ms = t0.elapsed().as_secs_f32() * 1000.0;
    let b = &buf[..n];
    if n < 6 || b[4] != 0x49 {
        bail!("unexpected A2S reply");
    }
    let mut o = 6;
    let name = cstr(b, &mut o);
    let map = cstr(b, &mut o);
    let folder = cstr(b, &mut o);
    let game = cstr(b, &mut o);
    o += 2; // app id
    let players = *b.get(o).unwrap_or(&0);
    let max_players = *b.get(o + 1).unwrap_or(&0);
    let bots = *b.get(o + 2).unwrap_or(&0);
    let vac = *b.get(o + 6).unwrap_or(&0) == 1;
    o += 7;
    let version = cstr(b, &mut o);
    Ok(A2sInfo { name, map, folder, game, players, max_players, bots, vac, version, ping_ms })
}
