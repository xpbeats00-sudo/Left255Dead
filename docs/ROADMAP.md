# Left 255 Dead roadmap

<img src="../assets/svg/roadmap.svg" alt="Roadmap" width="100%">

## Phase 0 - Engine limits mapped ✅
Every 32-player assumption between the engine, the game DLL and SourceMod: the 255-entry client table,
33-entry per-player arrays, the 32-entry `userinfo` string table, the 2,048-entity budget.

## Phase 1 - 64 players, client + server ✅
Server patches plus the client patch: a real game client joins and plays on a 64-slot server.

## Phase 2 - 64 v 64 survival, stable ✅
128 real bots fighting for 15+ minutes. Fixed along the way: award trackers writing past 32-entry arrays,
the bot manager filling a whole team in one frame (entity exhaustion), and a damage hook that crashed under load.

## Phase 3 - Steady 60 fps at 64 v 64 🟡 in progress
Done: tick rate unlock, CPU pinning to performance cores (+22 %), XPMod bot aim-trace fix (+21 %), console spam
removed. Now at ~50 of 60 ticks per second. Remaining cost is the game's own bot movement and AI; plugins are
about 1 % of server time.

## Phase 4 - 255 players in one lobby ⬜
Fill to 255 with real bots and humans, keep 60 fps. Needs Phase 3's per-tick budget, more entity headroom,
and real-client testing at scale.

## Phase 5 - Versus beyond 32 per team ⬜
The team-swap code between versus rounds still collects each team into 32-entry lists. Survival and co-op
aren't affected.

## Phase 6 - 144-tick experiments, one-click releases ⬜
Higher tick rates (the unlock already supports up to 200), signed release builds of the plugin and dashboard,
and support for more server setups.

Want to help with a phase? Say so in [Discussions](https://github.com/xpbeats00-sudo/XPM-8/discussions) or
on [Discord](https://discord.gg/pnkCAGHFgH).
