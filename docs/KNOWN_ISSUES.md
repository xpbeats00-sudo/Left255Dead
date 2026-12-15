# Known issues

This is a demo release. Everything here has been seen on the project's own test server (Windows, i7-14650HX).
If you can reproduce one, or you have a fix, say so on the matching issue or open a new one with the
[bug report template](https://github.com/xpbeats00-sudo/Left255Dead/issues/new/choose).

## What has been tested, and what has not

| | State |
|---|---|
| Survival, 64 v 64 bots, 60 tick | Tested most. Holds 60 ticks per second. |
| Survival, 126 v 126 bots, 60 tick | Runs, median about 55 of 60 ticks per second. |
| Survival, 126 v 126 bots, 144 tick | Runs, median about 135 of 144. |
| Scavenge | **Never tested** at more than 32 players. |
| Versus | Crashes at the team swap with more than 32 per team. |
| Campaign / co-op | Only short runs. |
| Human players | One human at a time has joined. Several humans above slot 32 have never been tested together. |
| Linux servers | Not supported. Every patch is for the Windows server files. |

The tick figures were measured with the `god` cvar on, so no survivor dies and every bot keeps fighting for the
whole run. A normal game, where survivors die and the round restarts, is lighter.

## Open bugs

### Server

- **The server sometimes closes by itself.** No error line, no crash window. Seen three times in long 126 v 126
  games, twice at about 26 minutes into a 144-tick round. Not reproduced under a debugger yet.
  If it happens to you, look in Windows Event Viewer (Windows Logs, Application, source "Application Error",
  `srcds.exe`) and in `%LOCALAPPDATA%\CrashDumps`, and attach what you find.
- **AnyBotManager logs errors while a human is connecting.** `Client N is not in game` in
  `addons\sourcemod\logs\errors_*.log`, 25 to 33 lines per join. The join still works. An obvious fix (skip
  clients that are not in game yet) made the server close on every human join, so it was reverted.
- **Joining can fail with "Reliable snapshot overflow".** Seen once in four joins of a running 64 v 64 game.
  Connecting again worked.
- **Entity slots run out in big fights.** The engine has 2048 entity slots. With 64 v 64 and survivors able to
  die, dead and burning common infected pile up faster than they are cleaned up. The entity guard plugin
  (`l255d_entityguard`) removes dead ones first and, when slots are nearly gone, refuses new ones and removes
  living ones. Without it the server closed after 4 minutes. With it, a 23-minute 64 v 64 game stayed up and
  never went below 153 free slots. It has not been tested at 126 v 126 with survivors able to die.

### Game client

- **Special infected reported invisible while pinning a survivor.** Reported once by a player. On the server
  the attacker's state is normal, and spectator screenshots showed the attacker drawn. Not reproduced. If you
  see it, a screenshot plus which team you were on helps most.
- **The survival timer on the HUD stayed at 00:00.00** for a spectating player while the round was running.
- **Player names above slot 32** are not cached by the game client's scoreboard code. The client patch stops
  the crash this caused; names may be missing in some HUD panels.
- **"Scene too complex" console spam** in the game client in very large fights.

## Limits that are not bugs

- More than 32 slots needs the [client patch](CLIENT.md), which only works with `-insecure`. Such a game
  cannot join VAC-secured servers.
- The SourceMod patches only apply to SourceMod 1.12.0.7264. The installer installs that build.
- After Valve updates the dedicated server, patches may be refused ("BYTE MISMATCH, skipped" in the console).
  That is the safety check working. Open an issue with the lines.
