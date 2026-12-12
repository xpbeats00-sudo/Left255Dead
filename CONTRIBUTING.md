# Contributing to Left 255 Dead

Thanks for helping get 255 survivors into one server.

## Ways to help
- **Test runs.** Run a big bot game, then post the `[XPM64] STATUS` lines (clients, entities, ticks/s) and your
  CPU model in [Discussions](https://github.com/xpbeats00-sudo/Left255Dead/discussions). Numbers from different
  hardware are gold.
- **Crash reports.** Attach the crash dump or the server console tail and what you were doing. Use the
  bug-report issue template.
- **Code.** Patches (`patcher/`), installer, dashboard, plugins, docs.

## Ground rules
- **No Valve files in the repo** - no game binaries, no leaked code, no extracted assets beyond fair-use art.
- **Every binary patch checks the exact original bytes** before writing and refuses otherwise. Keep it that way.
- **Measure.** Performance changes need a before/after (median ticks/s with all bots in, 6+ minute runs).
- **No secrets or personal data** in commits, screenshots or logs: no RCON passwords, IP addresses or account names.

## Building
- Patch plugin: `patcher\build.ps1` (Visual Studio 2022 Build Tools, C++; fetches AlliedModders' hl2sdk on first run)
- Dashboard: `cd dashboard\app && cargo build --release`
- Plugins: compiled by the installer with SourceMod's `spcomp` and `MAXPLAYERS 256`

## Pull requests
Branch from `main`, keep PRs focused, describe how you tested. By contributing you agree your code is released
under the GPL-3.0.

Chat: [Discord](https://discord.gg/pnkCAGHFgH) (invite code `pnkCAGHFgH`).
