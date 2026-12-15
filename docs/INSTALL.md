# Installing Left 255 Dead

Everything runs on Windows 10/11 with a Left 4 Dead 2 **dedicated server** (Valve app 222860).
You don't need to own anything extra: the dedicated server is free through SteamCMD.

You need about 15 GB free. Windows will ask to allow `srcds.exe` through the firewall the first time it starts.

## 1. Get Left 255 Dead

**Release zip (no build tools needed):** download `Left255Dead-vX.Y.Z-windows.zip` from the
[releases page](https://github.com/xpbeats00-sudo/Left255Dead/releases), unzip it anywhere, and go to step 2.
The patch plugin, the dashboard and the client patch are prebuilt inside.

**From source** (needs Git, [Visual Studio 2022 Build Tools](https://visualstudio.microsoft.com/visual-cpp-build-tools/)
with the C++ workload, and [Rust](https://rustup.rs) for the dashboard):

```powershell
git clone https://github.com/xpbeats00-sudo/Left255Dead
cd Left255Dead
```

## 2. Run the installer

Double-click `installer\Install-Left255Dead.bat`, or:

```powershell
.\installer\Install-Left255Dead.ps1 -ServerDir C:\Left255Dead\server -Slots 132
```

What it does, step by step (safe to run again at any time - it skips what's already done):

| Step | What happens | Source |
|---|---|---|
| 1 | Uses your server folder, or installs the L4D2 dedicated server with SteamCMD (~10 GB) | Valve |
| 2 | Metamod:Source **1.12.0-dev+1231**, SourceMod **1.12.0.7264** | alliedmods.net |
| 3 | L4DToolZ (latest release) - slot unlock | github.com/lakwsh/l4dtoolz |
| 4 | Builds and installs `left255dead.dll` + `left255dead.vdf` | this repo |
| 5 | Patches SourceMod for more than 101 slots (verifies every byte, keeps `.orig` backups) | this repo |
| 6 | Compiles Left4DHooks, AnyBotManager, XPMod, the dashboard plugin, the autopilot and the entity guard with `MAXPLAYERS 256` | this repo + SilvDev |
| 7 | Writes `server.cfg` (random RCON password), `cfg/sourcemod/left255dead.cfg`, `start_left255dead.bat`, and allows players' own Workshop add-ons in every mode | this repo |

The SourceMod patches only apply to the pinned SourceMod build. If you already run a different build, the
patch script refuses to touch it and tells you so - install the pinned build or stay at 101 slots or fewer.

**Offline re-patch** (after a server update, no downloads): `Install-Left255Dead.ps1 -ServerDir <dir> -SkipDownloads`

## 3. Start the server

Run `start_left255dead.bat` in the server folder, or use the XPM Dashboard (below). The default launcher runs
survival on `c2m1_highway` with 132 slots at 60 ticks. Change `+sv_setmax`, `+sv_maxplayers`, `+map` and
`+mp_gamemode` there.

Check it worked - the server console should show:

```
[L255D] sv_setmax: 32-client cap lifted
[L255D] Left 255 Dead patch plugin loaded
[XPM64] applied: server: award templates disabled ...
```

## 4. XPM Dashboard

From the release zip, run `dashboard\XPM-Dashboard.exe`. From source:

```powershell
cd dashboard\app
cargo build --release
.\target\release\xpm-dashboard.exe
```

Settings -> Server folder = your server folder, Launcher = `start_left255dead.bat`, Port = 27015.
The Settings page also has **Install / patch server** (runs the installer for that folder) and
**Join with my game**.
**Hidden server console** (on by default) runs srcds without its black window and streams its output to the
Advanced page. The dashboard never displays IP addresses or your Windows account name.

## 5. Join it

Double-click `client\Join-Left255Dead.bat`. It starts your own game with VAC off, loads the client patch and
connects. Read [CLIENT.md](CLIENT.md) first. Friends on your network use the same script with your PC's
address; friends over the internet need port 27015 (UDP) forwarded to the server PC.

## If something goes wrong

| Symptom | Likely cause |
|---|---|
| `BYTE MISMATCH, skipped` or `REFUSED` in the console | Valve updated the server, or SourceMod is not the pinned build. Open an issue with the lines |
| A plugin fails to load with "index 102, limit 102" | It was compiled with the stock include. Re-run the installer |
| The game says the server has too many players, or crashes on join | The client patch is not loaded. Use the join script |
| The game says add-ons are disabled on this server | `sv_consistency 0` is missing from `server.cfg`. Re-run the installer |
| The server closes with no message | See [KNOWN_ISSUES.md](KNOWN_ISSUES.md) for what to collect |

## Useful server options

| Option | Default | Meaning |
|---|---|---|
| `-xpm_tickrate N` | off (30) | Server tick rate, 31-200 |
| `-xpm_nocpu` | off | Don't pin srcds to the fast CPU cores / raise priority |
| `xpm64_vision_scan_mult` | 0.5 | Bot vision rescan interval (0.5 = stock) |
| `xpm64_status_interval` | 15 | Seconds between `[XPM64] STATUS` lines (clients, entities, ticks/s) |
| `abm_minplayers` | in `cfg/sourcemod/abm.cfg` | Bots per team |
| `l255d_entityguard` | 1 | Removes dead, then burning, then excess common infected when entity slots run low (0 = off) |
| `god` | 0 | 1 = survivors take no damage. Handy for benchmarks, wrong for playing |

## Uninstall

Delete `addons\left255dead.dll` and `addons\left255dead.vdf`, and run
`tools\patch_sourcemod.ps1 -ServerDir <dir> -Restore` to put the original SourceMod files back.
