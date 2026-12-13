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

## Phase 3 - Steady 60 fps at 64 v 64 ✅ done
Done: tick rate unlock, CPU pinning to performance cores (+22 %), XPMod bot aim-trace fix (+21 %), console spam
removed, and a 16x larger line-of-sight cache with more hash chains (+10-15 %; bots ask "can I see that?"
about 600,000 times a second at 64 v 64).

Stability: 30-minute 64 v 64 runs without a crash. Fixed on the way: a data race in the game's bone cache that
the bigger cache exposed (the speculative cache refresh runs on several threads; each bone-cache lookup now
holds that entity's own bone lock), and an entity leak from surplus infected bots that briefly join the
survivor team and drop a medkit and pills when they are kicked (~17 entities a minute until the server ran
out). The autopilot also removes special infected that have been stuck for 20 seconds.

The last fix: an entity-saving hook had removed bots' viewmodels, and without one a bot's weapon silently
never fires. Earlier numbers measured survivors that could not shoot, so special infected piled up and slowed
the server. Bots now keep one viewmodel (one entity each).

Result, three 30-minute 64 v 64 runs with every bot fighting: median 59.8, 59.6 and 60.0 of 60 ticks per
second, lowest sample 57.4, about 150 special-infected kills a minute, no crashes.

## Phase 4 - 255 players in one lobby 🟡 in progress
Fill to 255 with real bots and humans, keep 60 fps. Needs Phase 3's per-tick budget, more entity headroom,
and real-client testing at scale.

Where it stands: 126 v 126 survival (252 bots) fills and runs without a crash at a median of 50 of 60 ticks per
second over a 20-minute game (29 before the second round of fixes below, 39 before the third). 64 v 64 still holds 60.

Done so far:
- Entity headroom: with 126 survivors every bot carried a medkit and pills, and the server ran out of
  entities. Above 64 survivors the autopilot now removes those two items from bots (humans keep theirs),
  leaving about 275 free entities.
- Vision: bots no longer run line-of-sight checks against their own teammates.
- Bone cache budget raised from 128 KB to 32 MB. The small shared pool could evict a cache one thread had
  just built while another thread was using it.
- Line-of-sight cache limit raised to 262k entries (it was full at 252 bots).
- Multi-core line of sight (`xpm64_qc_defer`, now on by default at 3): cache misses are computed by the
  worker threads instead of the main thread. Measured by switching it on and off inside one running game,
  it is worth 3-4 ticks per second.

Second round, each measured the same way (one setting flipped back and forth in a running 126 v 126 game):
- Nav-area bookkeeping is queued and spread across ticks instead of run for every player every tick
  (`xpm64_activeset_per_tick`): about +5 ticks per second.
- Director script values are looked up once per tick instead of about 16,000 times a second
  (`xpm64_scriptvalue_cache`): about +5.
- Bots reuse a teammate line-of-sight answer for about a second (`xpm64_friend_los_ms`): about +5.
- "Can the other team see this player" is reused for half a second (`xpm64_teamvis_cache_ms`): about +2.5.
- Line-of-sight cache entries are kept four times longer before being thrown away and rebuilt
  (`xpm64_qc_keep`), and the cache defaults to 262k entries: about +1.5.
- Danger checks are remembered within a tick (`xpm64_danger_memo`): about +1.
- Player user-id lookups go straight to the player's own slot instead of walking the client list.

The gains overlap, so they do not add up: the whole round moved the median from 29 to 39. Every setting has
a stock value that turns it off.

Tried and left at stock because it did not pay off: throttling the Charger's target scan, skipping the
main-loop sleep, checking teammate sightings less often, and ranking threats less often.

Third round (found with a sampling profiler built into the plugin, each change measured in a running game):
- Bot threat lists grow as a round ages: a bot re-adds every special infected that is pinning a teammate on
  every update, so its list reaches about 300 entries and ranking it took a quarter of the frame 25 minutes
  into a round (24-28 ticks per second). A faster comparison that gives the game's own answer
  (`xpm64_threat_fast`) brings that to 3 % of the frame: 37-43 in the same game.
- A 370 ms frozen frame every 5 seconds came from the bot manager plugin (ABM), whose 5-second timer did
  cubic work in the number of survivors. Fixed in `abm.sp`; the worst frame is now 60-200 ms.
- The line-of-sight cache refresh was close to serial because a weak hash piled its entries into a few of
  its 8 parallel work items. The hash now spreads them evenly, and the refresh runs every 2nd frame
  (`xpm64_qc_update_every`): about +4 ticks per second with the same bot hit rate.
- "Can any survivor see this infected?" is answered from the nav mesh when no survivor's area can see the
  infected's area (`xpm64_teamvis_pvs`): about +1 tick per second. This one is not bit-identical to stock.

Tried and left at stock because it did not pay off: more worker threads (`-threads 7` and `15` are slower
than the engine's default 3), CPU affinity, a nearest-first victim scan for special infected.

What limits it: what is left of each frame is player simulation for 252 bots (about 42 %), bot thinking
(19 %), the line-of-sight cache (7 %) and SourceMod plugins (6 %), all on one thread. No single remaining
item is worth more than a few percent, so reaching 60 at 252 bots needs several more of them or that loop
restructured. A mild sag remains late in a round (about 46 in the last five minutes of a 20-minute game). One
21-second freeze was seen once in round two and has not been reproduced; its cause is unknown.

## Phase 5 - Versus beyond 32 per team ⬜
The team-swap code between versus rounds still collects each team into 32-entry lists. Survival and co-op
aren't affected.

## Phase 6 - 144-tick experiments, one-click releases ⬜
Higher tick rates (the unlock already supports up to 200), signed release builds of the plugin and dashboard,
and support for more server setups.

Want to help with a phase? Say so in [Discussions](https://github.com/xpbeats00-sudo/Left255Dead/discussions) or
on [Discord](https://discord.gg/pnkCAGHFgH).
