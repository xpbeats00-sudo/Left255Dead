# Testing guide

You do not need to write code to help. A test run on your hardware, or a clear bug report, is the most useful
thing a new contributor can send.

## 1. Run a standard test

1. Install with `installer\Install-Left255Dead.bat` (see [INSTALL.md](INSTALL.md)).
2. Start the server from the XPM Dashboard, or run `start_left255dead.bat`.
3. Wait until the bots are in. The console prints a line like this every 15 seconds:

   ```
   [XPM64] STATUS clients=128 spec=0 surv=64(alive 64) inf=64(alive 63) unassigned=0 edicts_free=591 fps=60.0 ticks=60.0/60 worst_frame_ms=49
   ```

4. Let it run for at least 10 minutes.
5. Post the result with the **Test results** issue template: your CPU and RAM, the settings below, and five or
   six STATUS lines spread over the run.

How to read a STATUS line:

| Field | Meaning |
|---|---|
| `clients` | Players and bots connected |
| `surv` / `inf` | Team sizes, with how many are alive |
| `edicts_free` | Free entity slots out of 2048. Below 100 the server is close to closing |
| `ticks=59.9/60` | Game ticks per second, and the target. This is the number that matters |
| `worst_frame_ms` | Longest single frame since the last line |

## 2. Settings worth trying

| What | Where |
|---|---|
| Bots per team | `abm_minplayers` and `abm_teamlimit` in `cfg\sourcemod\abm.cfg` |
| Special infected limit | `survival_max_specials` and the `survival_max_<class>` cvars in `cfg\sourcemod\left255dead.cfg` |
| Slots | `+sv_setmax` and `+sv_maxplayers` in `start_left255dead.bat` (teams plus a few spare, 255 at most) |
| Tick rate | `-xpm_tickrate 60` in `start_left255dead.bat` (31 to 200) |
| Mode and map | `+mp_gamemode` and `+map` in `start_left255dead.bat` |

Combinations nobody has measured yet are listed in [KNOWN_ISSUES.md](KNOWN_ISSUES.md). Scavenge and several
human players at once are at the top of that list.

## 3. Play it yourself

Double-click `client\Join-Left255Dead.bat`, or press **Join with my game** on the dashboard's Settings page.
Read [CLIENT.md](CLIENT.md) first: it starts your game with VAC off.

Things to look for: damage and incapacitation, special infected attacks on you, the scoreboard, voice and
chat, the HUD timer, picking up items, reviving, and anything that looks different from a normal 8-player game.

## 4. Report a bug

Use the **Bug / crash report** template and include:

- What you did, what you expected, what happened.
- Slots, bots per team, mode, map, tick rate, CPU.
- The last 50 lines of `left4dead2\console.log`, and any line that starts with `[XPM64] REFUSED` or contains
  `BYTE MISMATCH`.
- For a server that closed: the entry from Windows Event Viewer (Windows Logs, Application, `srcds.exe`) and
  the dump from `%LOCALAPPDATA%\CrashDumps` if there is one.
- For something you saw in the game: a screenshot (F5 in game writes to `left4dead2\screenshots`) and which
  team you were on.

Remove IP addresses, passwords and Steam IDs before you post logs.

## 5. Profile a slow server

The patch plugin has a sampler built in. In the server console (or the dashboard's console box):

```
xpm64_prof_start
```

wait 30 to 60 seconds with the fight going, then:

```
xpm64_prof_stop profile.bin
```

`profile.bin` is written next to `srcds.exe`. Attach it to a Test results issue along with the STATUS lines
from the same minute.
