# Contributing to Left 255 Dead

Thanks for helping get 255 survivors into one server. This is a demo release: it runs, it has bugs, and the
fastest way to find them is more people running it on more hardware.

## Start here

| I want to... | Do this |
|---|---|
| Run a server and report numbers | [docs/TESTING.md](docs/TESTING.md), then the **Test results** issue template |
| Report a bug or a crash | [docs/KNOWN_ISSUES.md](docs/KNOWN_ISSUES.md) to see if it is known, then the **Bug / crash report** template |
| Fix something | Pick an entry in [docs/KNOWN_ISSUES.md](docs/KNOWN_ISSUES.md) or an issue labelled `good first issue` |
| Suggest something | The **Idea / feature request** template, or [Discussions](https://github.com/xpbeats00-sudo/Left255Dead/discussions) |

Test runs, crash dumps and profiles are as valuable as code.

## Where things are

| Folder | What | Language |
|---|---|---|
| `patcher/` | The server patch plugin `left255dead.dll`: slot limits, crash fixes, tick rate, bot performance | C++ (32-bit) |
| `installer/`, `tools/` | Server installer and the SourceMod patch script | PowerShell |
| `dashboard/app/` | XPM Dashboard | Rust (egui) |
| `dashboard/plugin/`, `server/plugins/` | Dashboard, autopilot and entity guard plugins | SourcePawn |
| `client/` | Client patch and the join script | C++, PowerShell |
| `AnyBotManager/`, `XPMod-master/` | Bot manager and the XPMod talent mod, with fixes for big bot counts | SourcePawn |
| `docs/` | Install, client, testing, known issues, roadmap | Markdown |

## Building

- **Patch plugin:** `patcher\build.ps1`. Needs Visual Studio 2022 Build Tools with the C++ workload. Fetches
  AlliedModders' hl2sdk on first run.
- **Dashboard:** `cd dashboard\app`, then `cargo build --release`. Needs [Rust](https://rustup.rs).
- **Client patch:** `client\build.ps1`.
- **Plugins:** the installer compiles them with SourceMod's `spcomp` and `MAXPLAYERS 256`. A plugin built
  with the stock include fails to load on a server with more than 101 slots.
- **Release packages:** `tools\package_release.ps1 -Version v0.2.0-demo` writes the zips to `dist\`.

## Ground rules

- **No Valve files in the repo.** No game binaries, no leaked code, no extracted assets beyond fair-use art.
- **Every binary patch checks the exact original bytes** before writing and refuses otherwise. Keep it that way.
- **Measure.** A performance change needs a before and after: median ticks per second with all bots in.
  Whole games differ by about 6 % from run to run, so switch the option back and forth inside one game
  (30 seconds each, several rounds) instead of comparing two separate games. Do not measure under a debugger.
- **Say how it was measured.** If survivors could not die (`god 1`), say so.
- **No secrets or personal data** in commits, screenshots or logs: no RCON passwords, IP addresses, Steam IDs
  or account names.

## Pull requests

Fork, branch from `main`, keep each pull request to one change, and fill in the template: what it changes and
how you tested it. The build workflow compiles the patch plugin and the dashboard on every pull request. By
contributing you agree your code is released under the GPL-3.0.

Chat: [Discord](https://discord.gg/pnkCAGHFgH) (invite code `pnkCAGHFgH`).
