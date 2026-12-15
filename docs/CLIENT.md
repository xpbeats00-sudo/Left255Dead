# Joining with your own game (more than 32 slots)

The stock game client refuses servers with more than 32 slots and crashes on player slots above 32.
`client/` contains a small patch that is loaded into **your own** running `left4dead2.exe` and fixes those
checks in memory. Your Steam files on disk are not changed.

> ## ⚠ Read this first
> Loading code into the game client is **only safe with `-insecure`** (VAC disabled), on servers you or your
> friends run. **Never** use it while connected to VAC-secured servers: anti-cheat can treat it as a cheat and
> **VAC-ban your Steam account permanently.** The join script always starts the game with `-insecure` and
> refuses to run if the game is already open. Bots do not need the patch; only human players do.

## The easy way

1. Close Left 4 Dead 2 if it is open.
2. Double-click `client\Join-Left255Dead.bat`, or press **Join with my game** on the XPM Dashboard's Settings page.
3. Type the server address, or press Enter to use the suggested one (this PC's network address and the
   server's port). For a server on the same PC, use the PC's network address, not `127.0.0.1`.
4. Confirm. The game starts, the patch loads, and it connects.

From a command line:

```powershell
.\client\Join-Left255Dead.ps1 -Address 192.168.1.50:27015 -Yes
```

`-Windowed` starts the game in a 1280x720 borderless window.

The release zip includes the two patch files prebuilt. From a source checkout the script builds them the
first time (Visual Studio 2022 Build Tools, C++), or run `client\build.ps1` yourself.

## By hand

1. Start Left 4 Dead 2 with the launch option `-insecure`.
2. Run `xpm64_inject.exe <full path to xpm64_client.dll>` while the game is at the main menu.
3. Open the console and type `connect <address>`.

## What the patch changes

| Where | Change |
|---|---|
| Engine | Accepts a server that reports more than 32 slots |
| Survival / goal timer HUD | Fixes a buffer overrun that crashed the game on join |
| Player name cache | Slots above 32 no longer stop the game with a fatal error |
| Movement cache | Turns off a 32-player cache that was overwritten by players in slots above 32 |

Each change checks the original bytes first and is skipped if they differ, for example after a game update.
The log is `%TEMP%\left255dead_client.log`. Things that still look wrong in the client are listed in
[KNOWN_ISSUES.md](KNOWN_ISSUES.md).

## Workshop add-ons and custom content

The installer sets `sv_consistency 0` and allows custom content in every mode, so your own Workshop add-ons
and local mods work on a Left 255 Dead server.
