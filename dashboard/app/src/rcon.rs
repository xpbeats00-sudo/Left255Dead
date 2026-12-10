//! Source RCON client (TCP). Handles multi-packet replies with an empty-command sentinel.
use anyhow::{bail, Context, Result};
use std::io::{Read, Write};
use std::net::{TcpStream, ToSocketAddrs};
use std::time::Duration;

const AUTH: i32 = 3;
const EXEC: i32 = 2;
const AUTH_RESPONSE: i32 = 2;

pub struct Rcon {
    stream: TcpStream,
    next_id: i32,
}

impl Rcon {
    pub fn connect(addr: &str, password: &str) -> Result<Self> {
        let sa = addr
            .to_socket_addrs()?
            .next()
            .context("RCON address did not resolve")?;
        let stream = TcpStream::connect_timeout(&sa, Duration::from_secs(3))
            .with_context(|| format!("RCON connect to {addr}"))?;
        stream.set_read_timeout(Some(Duration::from_secs(4)))?;
        stream.set_write_timeout(Some(Duration::from_secs(4)))?;
        let mut r = Rcon { stream, next_id: 100 };
        r.send(1, AUTH, password)?;
        loop {
            let (id, ty, _) = r.recv()?;
            if ty == AUTH_RESPONSE {
                if id == -1 {
                    bail!("RCON password rejected");
                }
                break;
            }
        }
        Ok(r)
    }

    fn send(&mut self, id: i32, ty: i32, body: &str) -> Result<()> {
        let mut pkt = Vec::with_capacity(body.len() + 14);
        let len = (body.len() + 10) as i32;
        pkt.extend_from_slice(&len.to_le_bytes());
        pkt.extend_from_slice(&id.to_le_bytes());
        pkt.extend_from_slice(&ty.to_le_bytes());
        pkt.extend_from_slice(body.as_bytes());
        pkt.extend_from_slice(&[0, 0]);
        self.stream.write_all(&pkt)?;
        Ok(())
    }

    fn recv(&mut self) -> Result<(i32, i32, String)> {
        let mut len = [0u8; 4];
        self.stream.read_exact(&mut len)?;
        let n = i32::from_le_bytes(len);
        if !(10..=1_048_576).contains(&n) {
            bail!("bad RCON packet length {n}");
        }
        let mut buf = vec![0u8; n as usize];
        self.stream.read_exact(&mut buf)?;
        let id = i32::from_le_bytes(buf[0..4].try_into().unwrap());
        let ty = i32::from_le_bytes(buf[4..8].try_into().unwrap());
        let body = String::from_utf8_lossy(&buf[8..buf.len().saturating_sub(2)]).into_owned();
        Ok((id, ty, body))
    }

    /// Run a command and return its full output. A second, empty RESPONSE_VALUE packet is sent
    /// as a sentinel: the server answers it only after the real reply is complete.
    pub fn exec(&mut self, cmd: &str) -> Result<String> {
        self.next_id = self.next_id.wrapping_add(2).max(100);
        let id = self.next_id;
        let sentinel = id + 1;
        self.send(id, EXEC, cmd)?;
        self.send(sentinel, 0, "")?;
        let mut out = String::new();
        loop {
            let (rid, _, body) = self.recv()?;
            if rid == sentinel {
                // Source echoes the sentinel, sometimes followed by a 0x00000100 packet; drain it.
                self.stream.set_read_timeout(Some(Duration::from_millis(30)))?;
                let _ = self.recv();
                self.stream.set_read_timeout(Some(Duration::from_secs(4)))?;
                break;
            }
            if rid == id {
                out.push_str(&body);
            }
        }
        Ok(out)
    }
}
