//! XPM database page: read-only queries against xpmod_db using the server's own databases.cfg.
use crate::config::{self, Settings};
use anyhow::Result;
use mysql::prelude::Queryable;

#[derive(Clone, Debug, Default)]
pub struct DbReport {
    pub ok: bool,
    pub error: String,
    pub server_version: String,
    pub endpoint: String,
    pub event_scheduler: String,
    pub tables: Vec<(String, String, u64)>, // name, type, rows
    pub top_players: Vec<Vec<String>>,
    pub top_columns: Vec<String>,
    pub recent_bans: Vec<Vec<String>>,
    pub ban_columns: Vec<String>,
    pub users: u64,
    pub fetched_at: String,
}

fn rows_to_strings(rows: Vec<mysql::Row>) -> (Vec<String>, Vec<Vec<String>>) {
    let cols = rows
        .first()
        .map(|r| r.columns_ref().iter().map(|c| c.name_str().to_string()).collect())
        .unwrap_or_default();
    let data = rows
        .into_iter()
        .map(|r| {
            (0..r.len())
                .map(|i| match r.as_ref(i) {
                    Some(mysql::Value::NULL) | None => String::new(),
                    Some(mysql::Value::Bytes(b)) => String::from_utf8_lossy(b).into_owned(),
                    Some(v) => v.as_sql(true).trim_matches('\'').to_string(),
                })
                .collect()
        })
        .collect();
    (cols, data)
}

pub fn fetch(s: &Settings) -> DbReport {
    let mut rep = DbReport { fetched_at: chrono::Local::now().format("%H:%M:%S").to_string(), ..Default::default() };
    if let Err(e) = fetch_inner(s, &mut rep) {
        rep.ok = false;
        rep.error = format!("{e:#}");
    }
    rep
}

fn fetch_inner(s: &Settings, rep: &mut DbReport) -> Result<()> {
    let c = config::db_config(s)?;
    rep.endpoint = format!("{}@{}:{}/{}", c.user, c.host, c.port, c.database);
    let opts = mysql::OptsBuilder::new()
        .ip_or_hostname(Some(c.host.clone()))
        .tcp_port(c.port)
        .user(Some(c.user.clone()))
        .pass(Some(c.pass.clone()))
        .db_name(Some(c.database.clone()))
        .tcp_connect_timeout(Some(std::time::Duration::from_secs(3)));
    let mut conn = mysql::Conn::new(opts)?;
    rep.server_version = conn.query_first::<String, _>("SELECT VERSION()")?.unwrap_or_default();
    rep.event_scheduler = conn.query_first::<String, _>("SELECT @@event_scheduler")?.unwrap_or_default();
    rep.tables = conn.exec_map(
        "SELECT TABLE_NAME, TABLE_TYPE, COALESCE(TABLE_ROWS,0) FROM information_schema.TABLES WHERE TABLE_SCHEMA = ? ORDER BY TABLE_TYPE, TABLE_NAME",
        (c.database.clone(),),
        |(n, t, r): (String, String, u64)| (n, t, r),
    )?;
    rep.users = conn.query_first::<u64, _>("SELECT COUNT(*) FROM users")?.unwrap_or(0);
    // Named columns only: the users table also holds a per-player auth token, never shown here.
    let top: Vec<mysql::Row> = conn.query(
        "SELECT user_id, user_name, steam_id, xp, prestige_points, first_login, last_login FROM users ORDER BY xp DESC LIMIT 25",
    )?;
    (rep.top_columns, rep.top_players) = rows_to_strings(top);
    let bans: Vec<mysql::Row> = conn.query("SELECT * FROM bans ORDER BY 1 DESC LIMIT 25")?;
    (rep.ban_columns, rep.recent_bans) = rows_to_strings(bans);
    rep.ok = true;
    Ok(())
}
