# Client patch (more than 32 slots)

The stock game client refuses servers with more than 32 slots and crashes on player slots above 32.
`client/` contains a small patch that is injected into **your own** running `left4dead2.exe` and fixes those
checks in memory.

> ## ⚠ Read this first
> Injecting code into the game client is **only safe with `-insecure`** (VAC disabled) on servers you run
> yourself or LAN games. **Never** use it while connected to VAC-secured servers: anti-cheat can treat it as a
> cheat and **VAC-ban your Steam account permanently.** Bots don't need it; only human players above slot 32 do.

## Build

Open a "x86 Native Tools Command Prompt for VS 2022" in `client/`:

```bat
cl /O2 /LD xpm64_client.cpp user32.lib
cl /O2 xpm64_inject.cpp
```

## Use

1. Start Left 4 Dead 2 with the launch option `-insecure`.
2. Run `xpm64_inject.exe` while the game is at the main menu.
3. Connect to your Left 255 Dead server.

The patch log goes to `%TEMP%\left255dead_client.log`.
