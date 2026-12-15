<div align="center">

<img src="assets/banner.webp" alt="Left 255 Dead" width="100%">

<img src="assets/svg/hero-strip.svg" alt="LEFT 255 DEAD" width="100%">

**An open source project to get Left 4 Dead 2 to 255 players in one server, at a minimum of 60 fps.**

[![Build](https://img.shields.io/github/actions/workflow/status/xpbeats00-sudo/Left255Dead/build.yml?branch=main&style=for-the-badge&label=build&labelColor=121214&color=c3141c)](https://github.com/xpbeats00-sudo/Left255Dead/actions)
[![Release](https://img.shields.io/github/v/release/xpbeats00-sudo/Left255Dead?include_prereleases&style=for-the-badge&labelColor=121214&color=c3141c)](https://github.com/xpbeats00-sudo/Left255Dead/releases)
[![Downloads](https://img.shields.io/github/downloads/xpbeats00-sudo/Left255Dead/total?style=for-the-badge&label=downloads&labelColor=121214&color=c3141c)](https://github.com/xpbeats00-sudo/Left255Dead/releases)
[![Platform](https://img.shields.io/badge/platform-Windows%20%7C%20L4D2%20dedicated-c3141c?style=for-the-badge&labelColor=121214)](#-quick-start)
[![License](https://img.shields.io/badge/license-GPL--3.0-c3141c?style=for-the-badge&labelColor=121214)](LICENSE)
[![Discord](https://img.shields.io/badge/discord-join-c3141c?style=for-the-badge&logo=discord&logoColor=e9e4dc&labelColor=121214)](https://discord.gg/pnkCAGHFgH)

</div>

<img src="assets/svg/divider.svg" width="100%">

> *The city fell in a night. The safe rooms filled. Then the radio said the evacuation would take everyone -*
> *two hundred and fifty-five survivors, one convoy, one way out.*
>
> Left 4 Dead 2 was built for eight players. The engine says thirty-two. **Left 255 Dead** takes it to the
> engine's absolute ceiling - 255 player slots in a single dedicated server - and keeps it playable.

## ⚠ Status - honest numbers

**This is a demo release.** It runs, it is playable in survival, and it has bugs: see
[known issues](docs/KNOWN_ISSUES.md). It is public now so more people can run it, break it and send fixes.

Everything below is measured on a real server, not promised. The tick figures were taken with survivors unable
to die (`god 1`), so every bot fights for the whole run:

<img src="assets/svg/stats.svg" alt="Measured progress" width="100%">

| | Today |
|---|---|
| Player slots patched | **255** (engine, game and SourceMod limits) |
| Stable real-bot load | **64 v 64 survival** (128 bots, all fighting), three 30-minute runs, no crashes |
| 60 fps at 64 v 64 | **Done**: median **59.6-60.0 of 60** ticks per second over three 30-minute runs, ~150 special-infected kills a minute |
| 255 players in one lobby | **Done**: **126 v 126** (252 bots) runs stable at a median of **50 of 60** ticks per second over 20 minutes |
| 126 v 126 at 144 tick | In progress: median **135 of 144** ticks per second (64 v 64 holds 144) - see the [roadmap](#-roadmap) |

<img src="assets/svg/divider.svg" width="100%">

## 🩸 What's inside

| Part | What it does |
|---|---|
| **Patch plugin** (`patcher/`) | A server plugin that lifts the 32-player limits in the engine, the game and SourceMod: client tables, per-player arrays, string tables, entity budget and the crashes that appear above 32 players. Also unlocks the tick rate (`-xpm_tickrate 60`), pins the server to fast CPU cores and adds bot performance options. |
| **Installer** (`installer/`) | One double-click. Installs the L4D2 dedicated server through SteamCMD if you don't have one, adds Metamod:Source, SourceMod, L4DToolZ and Left4DHooks at tested versions, then patches everything for 255 slots. |
| **XPM Dashboard** (`dashboard/`) | A native Windows control panel: start/stop the server with a hidden console, live console with commands, players and bots, live tick rate, map manager with map art, diagnostics, telemetry CSV. Never shows your IP address. |
| **XPMod** (`XPMod-master/`) | The RPG survivor/infected talent mod the server runs, by Chris Pringle & Ezekiel Keener, with performance fixes for big bot counts. |
| **Bots & autopilot** | AnyBotManager (bot teams of any size, filled safely at scale) and the autopilot plugin that lets all-bot teams start events, survive and reach the saferoom on their own. |
| **Client patch** (`client/`) | Lets your game client join servers with more than 32 slots, with a one-click join script. **Only for `-insecure` / LAN play** - see [docs/CLIENT.md](docs/CLIENT.md). |
| **Entity guard** (`server/plugins/`) | Keeps the server alive when a big fight uses up the engine's 2048 entity slots. |

## 🖥 XPM Dashboard

<table>
<tr>
<td><img src="assets/screenshots/dashboard.png" alt="Dashboard"></td>
<td><img src="assets/screenshots/players-252.png" alt="252 players"></td>
</tr>
<tr>
<td align="center"><sub>Live server overview: 126 v 126 at 144 tick</sub></td>
<td align="center"><sub>Players page with 126 survivors and 115 infected in</sub></td>
</tr>
<tr>
<td><img src="assets/screenshots/server-console.png" alt="Server console"></td>
<td><img src="assets/screenshots/map-manager.png" alt="Map manager"></td>
</tr>
<tr>
<td align="center"><sub>Live server console, no black window</sub></td>
<td align="center"><sub>Map manager with campaign art</sub></td>
</tr>
</table>

<img src="assets/svg/divider.svg" width="100%">

## ⬇ Download

**[Download the newest release](https://github.com/xpbeats00-sudo/Left255Dead/releases)** - no build tools needed.

| File | For |
|---|---|
| `Left255Dead-vX.Y.Z-windows.zip` | Everything: installer, prebuilt patch plugin, XPM Dashboard, client patch with join script, plugins and docs. Unzip, then double-click `installer\\Install-Left255Dead.bat`. |
| `left255dead-plugin-vX.Y.Z.zip` | Just the patch plugin, for servers that already run Metamod, SourceMod and L4DToolZ. Unzip into `left4dead2\\` |
| `XPM-Dashboard-vX.Y.Z.exe` | The dashboard on its own. |

![Total downloads](https://img.shields.io/github/downloads/xpbeats00-sudo/Left255Dead/total?style=flat-square&label=total%20downloads&color=c3141c) ![Latest release downloads](https://img.shields.io/github/downloads/xpbeats00-sudo/Left255Dead/latest/total?style=flat-square&label=latest%20release&color=c3141c)

## 🚀 Quick start

Windows 10/11, about 15 GB free. No build tools needed with the release zip.

### Run your own server

1. Download and unzip the newest zip from the [releases page](https://github.com/xpbeats00-sudo/Left255Dead/releases).
2. Double-click `installer\Install-Left255Dead.bat` and give it a folder. If there is no server there, it
   downloads Valve's free dedicated server with SteamCMD, then installs and patches everything.
3. Open `dashboard\XPM-Dashboard.exe`, set **Settings → Server folder**, press **Start Server**.

The default is 64 v 64 survival on `c2m1_highway` at 60 ticks. Full walkthrough and troubleshooting:
[docs/INSTALL.md](docs/INSTALL.md).

### Join it

Double-click `client\Join-Left255Dead.bat`, or press **Join with my game** in the dashboard. It starts your
own game with VAC off (`-insecure`), loads the client patch and connects. Read [docs/CLIENT.md](docs/CLIENT.md)
first. Your own Workshop add-ons work.

### Help out

| | |
|---|---|
| Run a test and post your numbers | [docs/TESTING.md](docs/TESTING.md) |
| See what is broken | [docs/KNOWN_ISSUES.md](docs/KNOWN_ISSUES.md) |
| Send a fix | [CONTRIBUTING.md](CONTRIBUTING.md) |

### Build from source

Needs Git, [Visual Studio 2022 Build Tools](https://visualstudio.microsoft.com/visual-cpp-build-tools/)
(C++ workload) and [Rust](https://rustup.rs).

```powershell
git clone https://github.com/xpbeats00-sudo/Left255Dead
cd Left255Dead
.\installer\Install-Left255Dead.bat
cd dashboard\app
cargo build --release
```

<img src="assets/svg/divider.svg" width="100%">

## 🗺 Roadmap

<img src="assets/svg/roadmap.svg" alt="Roadmap" width="100%">

Details and what each phase involves: [docs/ROADMAP.md](docs/ROADMAP.md).

## 🧟 Community

- **Discord:** [discord.gg/pnkCAGHFgH](https://discord.gg/pnkCAGHFgH) - server invite code `pnkCAGHFgH`
- **Discussions:** [GitHub Discussions](https://github.com/xpbeats00-sudo/Left255Dead/discussions) for ideas, test results and help
- **Contributing:** read [CONTRIBUTING.md](CONTRIBUTING.md) - profiling data, crash dumps and test runs are as valuable as code
- **Bugs:** [open an issue](https://github.com/xpbeats00-sudo/Left255Dead/issues/new/choose)

## 📜 Credits & license

Left 255 Dead is licensed under the [GNU GPL v3](LICENSE).

- **XPMod** - Chris Pringle & Ezekiel Keener (GPL-3.0)
- **AnyBotManager** - Victor "NgBUCKWANGS" Gonzalez (GPL-3.0)
- **L4DToolZ** - [lakwsh](https://github.com/lakwsh/l4dtoolz), downloaded by the installer from its official releases
- **Left4DHooks** - [SilvDev](https://github.com/SilvDev/Left4DHooks), downloaded by the installer
- **Metamod:Source / SourceMod / hl2sdk** - [AlliedModders](https://www.alliedmods.net)

*Left 255 Dead is a fan project. It is not affiliated with, endorsed by or sponsored by Valve Corporation.
Left 4 Dead, the Left 4 Dead logo and the survivor characters are trademarks and copyrighted material of Valve
Corporation. No game files are distributed in this repository - the installer downloads the dedicated server from
Valve through SteamCMD.*
