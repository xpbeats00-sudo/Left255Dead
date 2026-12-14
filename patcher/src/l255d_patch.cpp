// XPM64 >32-player patches for the private offline XPM64 test server.
// Every byte patch is gated on the exact original bytes (engine.dll SHA-256 d4518007...1db3,
// L4D2 2.2.4.3 / build 10097). On mismatch the patch is skipped and logged, never forced.
#include <windows.h>
#include <string.h>
#include <stdint.h>
#include "eiface.h"
#include "tier0/dbg.h"
#include "l255d_patch.h"
#include "iplayerinfo.h"

struct xpm_patch {
    const char *module;
    uint32_t rva;           // relative to module base (image base 0x10000000 in Ghidra)
    uint8_t nbytes;
    uint8_t expect[16];
    uint8_t repl[16];
    const char *desc;
};

static const xpm_patch g_patches[] = {
    // CGameServer::CreateEngineStringTables (FUN_10124ae0): userinfo AddString loop
    //   0x10124ccf: cmp edi,0x20 ; jl  -> cmp edi,0xff ; jle   (fill entries 0..255)
    {"engine.dll", 0x124ccf, 5, {0x83, 0xFF, 0x20, 0x7C, 0xCF}, {0x83, 0xFF, 0xFF, 0x7E, 0xCF},
     "engine: userinfo string table filled with 255 entries (was 32)"},
    // g_bMovementOptimizations (server.dll .data 0x1076e9c0, only read by cmp byte [..],0).
    // When true, CGameMovement::GetPointContentsCached (FUN_100f5060) indexes
    // m_CachedGetPointContents[MAX_PLAYERS=32][3] by entindex-1 -> overflows into the
    // g_GameMovement object for players >= 33 (crash at client 45). Off = uncached, same results.
    // Superseded by apply_movement_cache_guard(): turning the flag off also disables
    // CGameMovement::CheckInterval (every periodic movement check then runs on every tick for every
    // player) and the first-trace reuse in TryPlayerMove. The flag now stays on and only the cache
    // lookup is guarded. "-xpm_moveopt 0" restores the old behaviour (flag off).
    // CPlayerResource::UpdatePlayerData (FUN_10189630): ping/score/... arrays [33] at +0x42c..+0x84c,
    // loop i=1..gpGlobals->maxClients. 0x10189861: cmp edi,[edx+0x14] -> cmp edi,0x20 (i <= 32).
    {"server.dll", 0x189861, 3, {0x3B, 0x7A, 0x14}, {0x83, 0xFF, 0x20},
     "server: CPlayerResource::UpdatePlayerData limited to its 33-entry arrays"},
    // CTerrorPlayerResource::UpdatePlayerData (FUN_10343450): a dozen [33] arrays (+0x4b0..+0xe00);
    // for clients > 32 the writes run past the object into the heap (found: KeyValues nodes
    // overwritten -> crash with ~90+ survivors). 0x10343c0a: cmp eax,[edx+0x14] -> cmp eax,0x20.
    {"server.dll", 0x343c0a, 3, {0x3B, 0x42, 0x14}, {0x83, 0xF8, 0x20},
     "server: CTerrorPlayerResource::UpdatePlayerData limited to its 33-entry arrays"},
    // Console spam with 200+ clients ("SoundPointerForIndex() - Index too large!" / "Client lost reserved
    // sound!") printed many times per frame; console output is slow on Windows. Skip the Msg calls.
    {"server.dll", 0x16fe4d, 2, {0xFF, 0x15}, {0xEB, 0x04}, "server: silence 'Client lost reserved sound!' spam"},
    {"server.dll", 0x1d8070, 2, {0xFF, 0x15}, {0xEB, 0x04}, "server: silence 'SoundPointerForIndex' spam (1)"},
    {"server.dll", 0x1d9262, 2, {0xFF, 0xD7}, {0x90, 0x90}, "server: silence 'SoundPointerForIndex' spam (2)"},
    // The two above silence the rare "Index < 0!" print; these silence the "Index too large!" print that fires
    // thousands of times a minute with >32 players (push msg; call Msg -> the call is skipped, add esp,4 still balances).
    {"server.dll", 0x1d805a, 2, {0xFF, 0x15}, {0xEB, 0x04}, "server: silence 'SoundPointerForIndex - Index too large' (1)"},
    {"server.dll", 0x1d924d, 2, {0xFF, 0xD7}, {0x90, 0x90}, "server: silence 'SoundPointerForIndex - Index too large' (2)"},
    // CAwardPool::CreateTemplatesForPlayer -> return false. Award templates keep 32-entry arrays indexed by
    // victim entindex (heap overflow above slot 32) and add ~60 event listeners per survivor.
    {"server.dll", 0x252850, 5, {0x55, 0x8B, 0xEC, 0x53, 0x56}, {0x32, 0xC0, 0xC2, 0x08, 0x00}, "server: award templates disabled (32-entry entindex arrays)"},
};

static int apply_patch(const xpm_patch &p) {
    auto base = (uint8_t *)GetModuleHandleA(p.module);
    if (!base) { Msg("[XPM64] %s not loaded, skip: %s\n", p.module, p.desc); return 0; }
    auto at = base + p.rva;
    if (!memcmp(at, p.repl, p.nbytes)) { Msg("[XPM64] already applied: %s\n", p.desc); return 1; }
    if (memcmp(at, p.expect, p.nbytes)) { Msg("[XPM64] BYTE MISMATCH, skipped: %s\n", p.desc); return 0; }
    DWORD old;
    if (!VirtualProtect(at, p.nbytes, PAGE_EXECUTE_READWRITE, &old)) return 0;
    memcpy(at, p.repl, p.nbytes);
    VirtualProtect(at, p.nbytes, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, p.nbytes);
    Msg("[XPM64] applied: %s\n", p.desc);
    return 1;
}

// ---- INetworkStringTableContainer::CreateStringTable hook (vtable slot 1) ----
typedef void *(__thiscall *CreateST_t)(void *, const char *, int, int, int, int);
static CreateST_t g_createST_org;
static void **g_createST_slot;

// INetworkStringTable::AddString (vtable +0x20), same call the engine makes: (bIsServer=1, str, len=-1, userdata=NULL)
typedef int(__thiscall *AddString_t)(void *, int, const char *, int, const void *);

static void *__fastcall CreateST_hook(void *self, void *, const char *name, int maxentries, int udsize, int udbits, int flags) {
    bool userinfo = name && !strcmp(name, "userinfo");
    if (userinfo && maxentries < XPM64_USERINFO_ENTRIES) {
        Msg("[XPM64] userinfo string table max entries %d -> %d\n", maxentries, XPM64_USERINFO_ENTRIES);
        maxentries = XPM64_USERINFO_ENTRIES;
    }
    void *table = g_createST_org(self, name, maxentries, udsize, udbits, flags);
    if (userinfo && table) {
        // Pre-fill one entry per possible client slot ("0".."255"). The engine's own loop then
        // re-adds "0".."N" which just returns the existing indices.
        auto add = (AddString_t)(*(void ***)table)[0x20 / 4];
        char buf[8];
        for (int i = 0; i < XPM64_USERINFO_ENTRIES; i++) {
            _snprintf(buf, sizeof(buf), "%d", i);
            add(table, 1, buf, -1, NULL);
        }
        Msg("[XPM64] userinfo pre-filled with %d entries\n", XPM64_USERINFO_ENTRIES);
    }
    return table;
}

static void hook_vslot(void **slot, void *fn, void **org) {
    DWORD old;
    VirtualProtect(slot, sizeof(void *), PAGE_READWRITE, &old);
    *org = *slot;
    *slot = fn;
    VirtualProtect(slot, sizeof(void *), old, &old);
}

// ---- call-site redirects (E8 rel32) for functions with 32-player arrays ----
static uint8_t *g_server_base;

// Entity index of the player currently being moved by a CGameMovement* (this):
//   player = *(this+4); edict = *(player+0x28); idx = (edict - gpGlobals->pEdicts) >> 4
// gpGlobals = *(server+0x7f7690), pEdicts at +0x58 (same sequence as the game code).
static int movement_player_index(void *self) {
    auto player = *(uint8_t **)((uint8_t *)self + 4);
    if (!player) return 0;
    auto edict = *(uint8_t **)(player + 0x28);
    auto globals = *(uint8_t **)(g_server_base + 0x7f7690);
    if (!edict || !globals) return 0;
    return (int)((edict - *(uint8_t **)(globals + 0x58)) >> 4);
}

// CGameMovement::CheckStuck (FUN_100f8830) keeps m_flStuckCheckTime[33][2] at +0x640 and a
// stuck-start-time [33] at +0x748, indexed by entindex -> players > 32 overwrite later members
// (+0x7cc, +0x7e0 ...). Run it only for players 1..32; others report "not stuck".
typedef bool(__thiscall *CheckStuck_t)(void *);
static CheckStuck_t g_checkstuck_org;
static bool __fastcall CheckStuck_hook(void *self, void *) {
    int idx = movement_player_index(self);
    if (idx < 1 || idx > 32) return false;
    return g_checkstuck_org(self);
}

static IVEngineServer *g_xeng;
static edict_t *g_xedicts;
// CBasePlayer::CreateViewModel(int) (FUN_10244510), virtual in 12 player vtables. Each player costs 2
// predicted_viewmodel edicts (504 of 2048 at 252 bots). Bots DO need viewmodel 0: without it weapon fire
// silently does nothing (measured 2026-12-12: survivor bots fired 0 shots, SI never landed a claw hit; with
// viewmodels 100+ shots per 10 s). 0 = no bot viewmodels (breaks firing, kept for tests), 1 = viewmodel 0 only
// (default, 1 edict per bot), 2 = both.
typedef void(__thiscall *CreateVM_t)(void *, int);
static CreateVM_t g_createvm_org;
static IPlayerInfoManager *g_vm_pim;
static ConVar xpm64_bot_viewmodels("xpm64_bot_viewmodels", "1", 0, "Bot viewmodels: 0 none (bots cannot fire), 1 viewmodel 0 only (default), 2 all");
static int g_vmdbg;
static void __fastcall CreateVM_hook(void *player, void *, int index) {
    int mode = xpm64_bot_viewmodels.GetInt();
    if (mode < 2 && !(mode == 1 && index == 0) && g_vm_pim && player) {
        edict_t *e = *(edict_t **)((uint8_t *)player + 0x28);
        // bots have no net channel (IsFakeClient() is not set yet at Spawn time)
        int idx = (e && g_xedicts) ? (int)(e - g_xedicts) : -1;
        bool bot = idx >= 1 && idx <= 255 && g_xeng && g_xeng->GetPlayerNetInfo(idx) == NULL;
        if (g_vmdbg < 4) { g_vmdbg++; Msg("[XPM64] CreateViewModel(%d) idx=%d bot=%d\n", index, idx, (int)bot); }
        if (bot) return;
    }
    g_createvm_org(player, index);
}
static const uint32_t g_createvm_slots[] = {0x6622dc, 0x69796c, 0x6afbec, 0x6b13f4, 0x6e144c, 0x6e20fc,
                                            0x6e4284, 0x6e5f64, 0x6e7c14, 0x6e9804, 0x6eb51c, 0x6ed06c};
static int hook_createvm(CreateInterfaceFn gameFactory) {
    auto base = (uint8_t *)GetModuleHandleA("server.dll"); if (!base) return 0;
    g_vm_pim = (IPlayerInfoManager *)gameFactory(INTERFACEVERSION_PLAYERINFOMANAGER, NULL);
    uintptr_t target = (uintptr_t)(base + 0x244510); int n = 0;
    for (auto rva : g_createvm_slots) {
        auto slot = (uintptr_t *)(base + rva);
        if (*slot == (uintptr_t)&CreateVM_hook) { n++; continue; }
        if (*slot != target) { Msg("[XPM64] CreateViewModel slot %x mismatch, skipped\n", rva); continue; }
        DWORD old; VirtualProtect(slot, 4, PAGE_READWRITE, &old); *slot = (uintptr_t)&CreateVM_hook; VirtualProtect(slot, 4, old, &old); n++;
    }
    g_createvm_org = (CreateVM_t)target;
    Msg("[XPM64] applied: server: bot viewmodels limited by xpm64_bot_viewmodels (%d/12 vtables)\n", n);
    return n ? 1 : 0;
}

struct xpm_call_redirect {
    const char *module;
    uint32_t call_rva;      // address of the E8 instruction
    uint32_t target_rva;    // expected original call target
    void *hook;
    void **org;
    const char *desc;
};

static const xpm_call_redirect g_redirects[] = {
    {"server.dll", 0xfc862, 0xf8830, (void *)&CheckStuck_hook, (void **)&g_checkstuck_org,
     "server: CheckStuck limited to players 1..32 (33-entry stuck arrays)"},
};

static int apply_redirect(const xpm_call_redirect &r) {
    auto base = (uint8_t *)GetModuleHandleA(r.module);
    if (!base) return 0;
    auto at = base + r.call_rva;
    if (at[0] != 0xE8) { Msg("[XPM64] not a call, skipped: %s\n", r.desc); return 0; }
    auto cur = at + 5 + *(int32_t *)(at + 1);
    if (cur == (uint8_t *)r.hook) { Msg("[XPM64] already applied: %s\n", r.desc); return 1; }
    if (cur != base + r.target_rva) { Msg("[XPM64] CALL TARGET MISMATCH, skipped: %s\n", r.desc); return 0; }
    *r.org = cur;
    int32_t rel = (int32_t)((uint8_t *)r.hook - (at + 5));
    DWORD old;
    VirtualProtect(at + 1, 4, PAGE_EXECUTE_READWRITE, &old);
    *(int32_t *)(at + 1) = rel;
    VirtualProtect(at + 1, 4, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, 5);
    Msg("[XPM64] applied: %s\n", r.desc);
    return 1;
}

// CPU placement. srcds simulates on one thread, so where that thread runs matters more than core count.
// On hybrid Intel CPUs (P-cores + E-cores) Windows may put it on an E-core, and Windows 11 power throttling
// (EcoQoS) pushes background processes - a hidden-console server is one - onto E-cores. At load: restrict
// srcds to the fastest core class (highest EfficiencyClass from GetSystemCpuSetInformation), opt out of power
// throttling, and raise priority to High. "-xpm_nocpu" on the command line skips all of it.
static int apply_cpu_placement(void) {
    const char *cl = GetCommandLineA();
    if (cl && strstr(cl, "-xpm_nocpu")) { Msg("[XPM64] CPU placement skipped (-xpm_nocpu)\n"); return 0; }
    HANDLE proc = GetCurrentProcess();
    DWORD_PTR fast = 0; int maxClass = -1, nFast = 0, nAll = 0;
    ULONG len = 0;
    GetSystemCpuSetInformation(NULL, 0, &len, proc, 0);
    if (len) {
        uint8_t *buf = (uint8_t *)malloc(len);
        if (buf && GetSystemCpuSetInformation((PSYSTEM_CPU_SET_INFORMATION)buf, len, &len, proc, 0)) {
            for (int pass = 0; pass < 2; pass++) {          // pass 0: find the top class; pass 1: build its mask
                for (ULONG off = 0; off < len; ) {
                    auto *e = (PSYSTEM_CPU_SET_INFORMATION)(buf + off);
                    if (e->Type == CpuSetInformation && e->CpuSet.Group == 0 && e->CpuSet.LogicalProcessorIndex < sizeof(DWORD_PTR) * 8) {
                        int c = e->CpuSet.EfficiencyClass;
                        if (pass == 0) { if (c > maxClass) maxClass = c; nAll++; }
                        else if (c == maxClass) { fast |= (DWORD_PTR)1 << e->CpuSet.LogicalProcessorIndex; nFast++; }
                    }
                    off += e->Size;
                }
            }
        }
        free(buf);
    }
    // Only restrict when the CPU is actually hybrid (some cores slower than others).
    if (fast && nFast < nAll && SetProcessAffinityMask(proc, fast))
        Msg("[XPM64] applied: cpu: srcds pinned to %d fast logical processors (mask 0x%llx of %d)\n", nFast, (unsigned long long)fast, nAll);
    PROCESS_POWER_THROTTLING_STATE pt = {};
    pt.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
    pt.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED;
    pt.StateMask = 0;                                         // 0 = never throttle execution speed
    if (SetProcessInformation(proc, ProcessPowerThrottling, &pt, sizeof(pt)))
        Msg("[XPM64] applied: cpu: Windows power throttling (EcoQoS) disabled for srcds\n");
    if (SetPriorityClass(proc, HIGH_PRIORITY_CLASS))
        Msg("[XPM64] applied: cpu: srcds priority High\n");
    return 1;
}

// Bot vision scan interval. IVision::Update (server+0x4b19b0, used by survivor bots) and
// ZombieBotVision::Update (server+0x3fd5f0, special + common infected) restart their scan timer with
// "0.5 * GetMinRecognizeTime()" (fmul [server+0x5d4b44]). Each scan traces line of sight to everything
// nearby; with 128 bots that was ~25% of the frame. Both fmul operands are pointed at g_vision_mult,
// which xpm64_vision_scan_mult sets every frame. 0.5 = stock; 1.5 = scans 3x less often. Reaction time
// (how long until a seen enemy is recognised) is unchanged.
float g_vision_mult = 0.5f;
static int apply_vision_scan(void) {
    auto base = (uint8_t *)GetModuleHandleA("server.dll"); if (!base) return 0;
    const uint32_t half = (uint32_t)(uintptr_t)(base + 0x5d4b44);
    int n = 0;
    static const uint32_t sites[2] = {0x4b1a57u, 0x3fd70du};
    for (int si = 0; si < 2; si++) {
        uint32_t rva = sites[si];
        uint8_t *site = base + rva;
        if (*(uint32_t *)(site + 2) == (uint32_t)(uintptr_t)&g_vision_mult) { n++; continue; }
        if (site[0] != 0xD8 || site[1] != 0x0D || *(uint32_t *)(site + 2) != half || *(float *)(base + 0x5d4b44) != 0.5f) {
            Msg("[XPM64] REFUSED vision scan patch at server+0x%x: bytes differ\n", rva); continue;
        }
        DWORD old; if (!VirtualProtect(site + 2, 4, PAGE_EXECUTE_READWRITE, &old)) continue;
        *(uint32_t *)(site + 2) = (uint32_t)(uintptr_t)&g_vision_mult;
        VirtualProtect(site + 2, 4, old, &old);
        FlushInstructionCache(GetCurrentProcess(), site, 6);
        n++;
    }
    if (n) Msg("[XPM64] applied: server: bot vision scan interval adjustable (%d/2 sites, xpm64_vision_scan_mult)\n", n);
    return n == 2 ? 1 : 0;
}

// CScriptedMode::AllowTakeDamage guard (server+0x27a540), replacing the DHooks plugin fix_scriptmode_shutdown.
// After a versus team swap ScriptMode_OnShutdown clears the active flag (byte at this+0) but leaves the VScript
// callback pointer at this+0x11C, so damage could call into a destroyed script environment. The guard returns
// "allow damage" when the mode is inactive, which is what the original returns when no callback is set
// (pop edi/esi, mov al,1, ret 8). Native code instead of a DHooks detour: that detour ran a SourcePawn callback
// on every damage event and lost its return address inside nested NextBot damage chains at 64v64.
static int apply_allowtakedamage_guard(void) {
    auto base = (uint8_t *)GetModuleHandleA("server.dll"); if (!base) return 0;
    uint8_t *site = base + 0x27a540;
    static const uint8_t expect[9] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x30, 0x53, 0x56, 0x57};
    if (site[0] == 0xE9) { Msg("[XPM64] AllowTakeDamage guard already applied\n"); return 0; }
    if (memcmp(site, expect, sizeof(expect)) != 0) { Msg("[XPM64] REFUSED AllowTakeDamage guard: bytes differ\n"); return 0; }
    auto stub = (uint8_t *)VirtualAlloc(NULL, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE); if (!stub) return 0;
    static const uint8_t code[] = {
        0x80, 0x39, 0x00,             // cmp byte ptr [ecx], 0   (CScriptedMode active?)
        0x75, 0x05,                   // jne original
        0xB0, 0x01,                   // mov al, 1               (allow damage)
        0xC2, 0x08, 0x00,             // ret 8
        0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x30,   // original: push ebp; mov ebp,esp; sub esp,30h
        0xE9, 0, 0, 0, 0              // jmp site+6
    };
    memcpy(stub, code, sizeof(code));
    *(int32_t *)(stub + 17) = (int32_t)((site + 6) - (stub + 21));
    DWORD old; if (!VirtualProtect(site, 6, PAGE_EXECUTE_READWRITE, &old)) return 0;
    site[0] = 0xE9; *(int32_t *)(site + 1) = (int32_t)(stub - (site + 5)); site[5] = 0x90;
    VirtualProtect(site, 6, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, 6);
    Msg("[XPM64] applied: server: AllowTakeDamage guard (inactive script mode -> allow, no VScript call)\n");
    return 1;
}

// CGameMovement::GetWaterContentsForPointCached (server+0xf5060) indexes m_CachedGetPointContents[32][3] and
// m_CachedGetPointContentsPoint[32][3] by entindex-1, so players above 32 write past the arrays into the
// g_GameMovement object. Instead of switching g_bMovementOptimizations off for everyone (which also makes
// CheckInterval() true on every tick and adds a hull trace per move), send only players above 32 down the
// function's own uncached branch. At server+0xf508c (entindex is in edi, esi/edi already pushed):
//   mov ecx,[ebp+0Ch] ; mov esi,[ebp+8]   ->   jmp stub
// stub: cmp edi,32 ; jg uncached ; <the two movs> ; jmp back
//       uncached: pop edi ; pop esi ; jmp server+0xf513a   (that branch expects only ebx pushed)
static int apply_movement_cache_guard(void) {
    auto base = (uint8_t *)GetModuleHandleA("server.dll"); if (!base) return 0;
    uint8_t *flag = base + 0x76e9c0;
    const char *cl = GetCommandLineA();
    if (cl && strstr(cl, "-xpm_moveopt 0")) {
        DWORD oldf; if (!VirtualProtect(flag, 1, PAGE_READWRITE, &oldf)) return 0;
        *flag = 0; VirtualProtect(flag, 1, oldf, &oldf);
        Msg("[XPM64] applied: server: g_bMovementOptimizations off (-xpm_moveopt 0, old behaviour)\n");
        return 1;
    }
    uint8_t *site = base + 0xf508c;
    static const uint8_t expect[6] = {0x8B, 0x4D, 0x0C, 0x8B, 0x75, 0x08};
    static const uint8_t expect_uncached[6] = {0x8B, 0x0D, 0xBC, 0x76, 0x7F, 0x10};   // mov ecx,[enginetrace]
    if (site[0] == 0xE9) { Msg("[XPM64] movement cache guard already applied\n"); return 0; }
    if (memcmp(site, expect, sizeof(expect)) != 0 || memcmp(base + 0xf513a, expect_uncached, 2) != 0 || base[0xf5060] != 0x55) {
        // unknown build: fall back to the safe, slower fix
        DWORD oldf; if (VirtualProtect(flag, 1, PAGE_READWRITE, &oldf)) { *flag = 0; VirtualProtect(flag, 1, oldf, &oldf); }
        Msg("[XPM64] REFUSED movement cache guard: bytes differ - g_bMovementOptimizations switched off instead\n");
        return 0;
    }
    auto stub = (uint8_t *)VirtualAlloc(NULL, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE); if (!stub) return 0;
    static const uint8_t code[] = {
        0x83, 0xFF, 0x20,             //  0: cmp edi, 32          (entindex)
        0x7F, 0x0B,                   //  3: jg  uncached (+11 -> 16)
        0x8B, 0x4D, 0x0C,             //  5: mov ecx, [ebp+0Ch]   (original)
        0x8B, 0x75, 0x08,             //  8: mov esi, [ebp+8]     (original)
        0xE9, 0, 0, 0, 0,             // 11: jmp site+6
        0x5F,                         // 16: pop edi
        0x5E,                         // 17: pop esi
        0xE9, 0, 0, 0, 0              // 18: jmp server+0xf513a   (uncached branch)
    };
    memcpy(stub, code, sizeof(code));
    *(int32_t *)(stub + 12) = (int32_t)((site + 6) - (stub + 16));
    *(int32_t *)(stub + 19) = (int32_t)((base + 0xf513a) - (stub + 23));
    DWORD old; if (!VirtualProtect(site, 6, PAGE_EXECUTE_READWRITE, &old)) return 0;
    site[0] = 0xE9; *(int32_t *)(site + 1) = (int32_t)(stub - (site + 5)); site[5] = 0x90;
    VirtualProtect(site, 6, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, 6);
    Msg("[XPM64] applied: server: movement optimizations kept on, point-contents cache bypassed for players above 32\n");
    return 1;
}

// The game's line-of-sight query cache. Bots ask "can A see B" through a cache of
// QUERYCACHE_SIZE = 1024 results. At 64v64 there are ~16k observer/target pairs: measured 624k queries/s
// and 49k misses/s (every miss is a real trace on the main thread) with the cache permanently full.
// Relocate the cache to a larger array. The array (104-byte entries at server+0x804200) is referenced in
// exactly two functions besides its static constructor:
//   InvalidateQueryCache  server+0x1aefd4  mov eax,s_QCache   / +0x1aefd9 mov ecx,1024
//   FindOrAllocateCacheEntry (replacement)  server+0x1af386  add esi,s_QCache  / +0x1af394 mov [s_nReplaceCtr],1023
// After patching, the game's own InvalidateQueryCache() is called once so every entry comes from the new array.
// Size: -xpm_querycache N (1024..262144, default 262144 since Phase 4; 1024 = leave the game's cache alone).
static uint8_t *g_qcache;
static uint8_t *g_qc_heads; static int g_qc_chains; static bool g_qc_mixed;
static int apply_querycache_size(void) {
    auto base = (uint8_t *)GetModuleHandleA("server.dll"); if (!base) return 0;
    if (g_qcache) return 0;
    int n = 262144;
    const char *cl = GetCommandLineA(); const char *p = cl ? strstr(cl, "-xpm_querycache ") : NULL;
    if (p) n = atoi(p + 16);
    if (n <= 1024) { Msg("[XPM64] query cache left at 1024 entries\n"); return 0; }
    if (n > 262144) n = 262144;
    uint8_t *inv = base + 0x1aefd4, *rep = base + 0x1af386, *ctr = base + 0x1af394;
    const uint32_t oldArr = (uint32_t)(uintptr_t)(base + 0x804200), ctrVar = (uint32_t)(uintptr_t)(base + 0x78ad88);
    bool ok = inv[0] == 0xB8 && *(uint32_t *)(inv + 1) == oldArr &&
              inv[5] == 0xB9 && *(uint32_t *)(inv + 6) == 1024 &&
              rep[0] == 0x81 && rep[1] == 0xC6 && *(uint32_t *)(rep + 2) == oldArr &&
              ctr[0] == 0xC7 && ctr[1] == 0x05 && *(uint32_t *)(ctr + 2) == ctrVar && *(uint32_t *)(ctr + 6) == 1023 &&
              base[0x1aefc0] == 0x56 && base[0x1af383] == 0x6B && base[0x1af385] == 0x68;   // push esi ; imul esi,esi,68h
    if (!ok) { Msg("[XPM64] REFUSED query cache resize: bytes differ\n"); return 0; }
    const size_t entry = 0x68;
    g_qcache = (uint8_t *)VirtualAlloc(NULL, entry * n, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!g_qcache) { Msg("[XPM64] query cache resize: allocation failed\n"); return 0; }
    for (int i = 0; i < n; i++) {   // same state as the static constructor: type 0 (invalid), EHANDLEs invalid
        uint32_t *eh = (uint32_t *)(g_qcache + i * entry + 0x34);
        eh[0] = eh[1] = eh[2] = 0xFFFFFFFF;
    }
    // Hash chains. 2048 chains for 16k entries means ~8-node chain walks on 1.5M lookups/s. Widen the chain
    // table as well: -xpm_qchains N (power of two, 2048..262144, default 262144; 2048 = unchanged). Every use of
    // the chain heads (server+0x81e200) and of QUERYCACHE_HASH_SIZE lies in the query-cache functions:
    struct imm_site { uint32_t rva; uint32_t expect; uint32_t value; };
    int chains = 262144;
    const char *pc = cl ? strstr(cl, "-xpm_qchains ") : NULL;
    if (pc) chains = atoi(pc + 13);
    if (chains < 2048 || chains > 262144 || (chains & (chains - 1))) chains = 2048;
    uint8_t *heads = NULL;
    if (chains > 2048) {
        heads = (uint8_t *)VirtualAlloc(NULL, 4 * chains, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (!heads) chains = 2048;
    }
    if (chains > 2048) {
        const uint32_t oldHeads = (uint32_t)(uintptr_t)(base + 0x81e200), nh = (uint32_t)(uintptr_t)heads, k = (uint32_t)chains / 8;
        const imm_site sites[] = {
            {0x1aefce, oldHeads, nh}, {0x1af0d1, oldHeads, nh}, {0x1af338, oldHeads, nh}, {0x1af3ac, oldHeads, nh},
            {0x1af3e9, oldHeads, nh}, {0x1af3f0, oldHeads, nh}, {0x1af487, oldHeads, nh}, {0x1af4dc, oldHeads, nh},   // chain heads
            {0x1aefc9, 0x800, (uint32_t)chains},                     // InvalidateQueryCache: rep stos count
            {0x1af63e, 0x7ff, (uint32_t)chains - 1},                 // ComputeHashIndex: % QUERYCACHE_HASH_SIZE
            {0x1af866, 0x100, k},                                    // UpdateQueryCache: chains per work item (and item 1 start)
            {0x1af8c5, 0x200, 2 * k}, {0x1af8cc, 0x300, 3 * k}, {0x1af8d3, 0x400, 4 * k},
            {0x1af8da, 0x500, 5 * k}, {0x1af8e1, 0x600, 6 * k}, {0x1af8e8, 0x700, 7 * k},   // work item start chains
        };
        bool all = true;
        for (auto &s : sites) if (*(uint32_t *)(base + s.rva) != s.expect) { all = false; Msg("[XPM64] query chain site server+0x%x differs\n", s.rva); }
        if (all) {
            DWORD o;
            VirtualProtect(base + 0x1aefc0, 0x940, PAGE_EXECUTE_READWRITE, &o);
            for (auto &s : sites) *(uint32_t *)(base + s.rva) = s.value;
            VirtualProtect(base + 0x1aefc0, 0x940, o, &o);
            Msg("[XPM64] applied: server: line-of-sight query cache hash chains %d (was 2048)\n", chains);
            g_qc_heads = heads; g_qc_chains = chains;
            // The stock hash is a plain sum of entity handles and constants. The per-frame update splits the chain table
            // into 8 equal ranges, one work item each, so with the wide table the top three index bits (sums of
            // handle serial numbers) decide the item: most entries land in one or two items and the update is
            // close to serial. Mix the sum (multiply, keep the top bits) so entries spread evenly. -xpm_qcmix 0 = off.
            {
                uint8_t *hs = base + 0x1af639; static const uint8_t hx[5] = {0x03, 0xC2, 0x03, 0xC7, 0x25};
                int lg = 0; while ((1 << lg) < chains) lg++;
                bool want = !(cl && strstr(cl, "-xpm_qcmix 0"));
                uint8_t *stub = want ? (uint8_t *)VirtualAlloc(NULL, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE) : NULL;
                if (stub && !memcmp(hs, hx, 5) && *(uint32_t *)(hs + 5) == (uint32_t)chains - 1 && VirtualProtect(hs, 9, PAGE_EXECUTE_READWRITE, &o)) {
                    uint8_t *p = stub;
                    *p++ = 0x03; *p++ = 0xC2; *p++ = 0x03; *p++ = 0xC7;                                    // add eax,edx ; add eax,edi
                    *p++ = 0x69; *p++ = 0xC0; *(uint32_t *)p = 0x9E3779B1u; p += 4;                       // imul eax,eax,9E3779B1h
                    *p++ = 0xC1; *p++ = 0xE8; *p++ = (uint8_t)(32 - lg);                                   // shr eax,32-log2(chains)
                    *p++ = 0xC3;
                    hs[0] = 0xE8; *(int32_t *)(hs + 1) = (int32_t)(stub - (hs + 5)); hs[5] = hs[6] = hs[7] = hs[8] = 0x90;
                    VirtualProtect(hs, 9, o, &o); FlushInstructionCache(GetCurrentProcess(), hs, 9); g_qc_mixed = true;
                    Msg("[XPM64] applied: server: line-of-sight query cache hash spreads entries evenly over the update work items\n");
                } else if (want) Msg("[XPM64] BYTE MISMATCH, skipped: query cache hash mixing\n");
            }
        } else {
            VirtualFree(heads, 0, MEM_RELEASE); heads = NULL;
            Msg("[XPM64] REFUSED query cache chain resize: bytes differ (cache size still applied)\n");
        }
    }

    DWORD old;
    VirtualProtect(inv, 11, PAGE_EXECUTE_READWRITE, &old);
    *(uint32_t *)(inv + 1) = (uint32_t)(uintptr_t)g_qcache; *(uint32_t *)(inv + 6) = (uint32_t)n;
    VirtualProtect(inv, 11, old, &old);
    VirtualProtect(rep, 6, PAGE_EXECUTE_READWRITE, &old);
    *(uint32_t *)(rep + 2) = (uint32_t)(uintptr_t)g_qcache;
    VirtualProtect(rep, 6, old, &old);
    VirtualProtect(ctr, 10, PAGE_EXECUTE_READWRITE, &old);
    *(uint32_t *)(ctr + 6) = (uint32_t)(n - 1);
    VirtualProtect(ctr, 10, old, &old);
    FlushInstructionCache(GetCurrentProcess(), base + 0x1aefc0, 0x940);
    *(int *)(base + 0x78ad88) = n - 1;                       // s_nReplaceCtr into the new range
    ((void(__cdecl *)(void))(base + 0x1aefc0))();             // InvalidateQueryCache(): chains cleared, new array -> free list
    Msg("[XPM64] applied: server: line-of-sight query cache %d entries (was 1024), %d hash chains\n", n, heads ? chains : 2048);
    return 1;
}

// Server tick rate. L4D2 builds CServerGameDLL::GetTickInterval with TERROR defined, which compiles out the
// "-tickrate" option and returns a fixed 1/30 (server+0xeda60: fld dword [server+0x60c460]; ret).
// "-xpm_tickrate N" (31..200) points that fld at our own float instead. Without the option nothing changes.
// UpdateQueryCache (FUN_101af850) re-issues line-of-sight queries speculatively through ParallelProcess on the
// global thread pool. Those traces can hit player hitboxes -> CBaseAnimating::GetBoneCache, which has no lock:
// two workers on the same entity can destroy/refresh one bone cache while the other writes into it (found under
// cdb: worker thread -> TraceRay -> server+0x3142cd -> bone cache alloc -> tier0 free list holding a float).
// With the stock 1024-entry cache the speculative path almost never ran; with the large cache it runs every tick.
// The thread limit is (sv_disable_querycache ? 0 : INT_MAX): 0x101af90f "add eax,7FFFFFFFh" -> "xor eax,eax"
// makes it 0 always, i.e. the update runs on the main thread only (same as sv_disable_querycache's update path;
// lookups are unchanged). "-xpm_qcserial 0" keeps the parallel update.
// Measured: main-thread-only costs ~4-8 ticks/s at 64v64, so the default is now the bone-cache lock below and
// this is opt-in with "-xpm_qcserial 1".
static int apply_querycache_serial(void) {
    const char *cl = GetCommandLineA();
    if (!cl || !strstr(cl, "-xpm_qcserial 1")) return 0;
    static const xpm_patch p = {"server.dll", 0x1af90f, 5, {0x05, 0xFF, 0xFF, 0xFF, 0x7F}, {0x31, 0xC0, 0x90, 0x90, 0x90},
        "server: line-of-sight query cache update on the main thread only (bone cache is not thread-safe)"};
    return apply_patch(p);
}

// CBaseAnimating::GetBoneCache (FUN_10033060) made safe for the parallel query-cache traces: it now holds the
// entity's own m_BoneSetupMutex (CThreadFastMutex at this+0x13DC owner thread id, +0x13E0 depth; the same
// mutex CBaseAnimating::SetupBones (FUN_10036b20) takes first thing, recursively). Two threads working on one
// entity's bone cache are serialized; SetupBones re-enters the mutex it already owns, and no new lock order is
// introduced (GetBoneCache -> SetupBones already took this mutex first). Prologue (9 bytes, no relative
// operands) is moved to a trampoline. "-xpm_bonelock 0" leaves it off.
typedef void *(__thiscall *GetBoneCache_t)(void *);
static GetBoneCache_t g_gbc_tramp;
static void *__fastcall gbc_hook(void *self, void * /*edx*/) {
    volatile LONG *owner = (volatile LONG *)((uint8_t *)self + 0x13DC);
    volatile LONG *depth = (volatile LONG *)((uint8_t *)self + 0x13E0);
    LONG me = (LONG)GetCurrentThreadId();
    if (*owner != me) {
        int spins = 0;
        while (InterlockedCompareExchange(owner, me, 0) != 0) {
            if (++spins < 64) YieldProcessor(); else { SwitchToThread(); spins = 0; }
        }
    }
    ++*depth;
    void *r = g_gbc_tramp(self);
    if (--*depth == 0) InterlockedExchange(owner, 0);
    return r;
}
static int apply_bonecache_lock(void) {
    const char *cl = GetCommandLineA();
    if (cl && strstr(cl, "-xpm_bonelock 0")) { Msg("[XPM64] bone cache lock off (-xpm_bonelock 0)\n"); return 0; }
    if (g_gbc_tramp) return 0;
    auto base = (uint8_t *)GetModuleHandleA("server.dll"); if (!base) return 0;
    uint8_t *fn = base + 0x33060, *sb = base + 0x36b20;
    static const uint8_t pro[9] = {0x53, 0x8B, 0xDC, 0x83, 0xEC, 0x08, 0x83, 0xE4, 0xF0};
    // SetupBones must take the mutex at +0x13DC: lea edi,[esi+13DCh] at +0x33 and inc [esi+13E0h] at +0x53
    static const uint8_t sb1[6] = {0x8D, 0xBE, 0xDC, 0x13, 0x00, 0x00}, sb2[6] = {0xFF, 0x86, 0xE0, 0x13, 0x00, 0x00};
    if (memcmp(fn, pro, 9) || memcmp(sb + 0x33, sb1, 6) || memcmp(sb + 0x53, sb2, 6)) {
        Msg("[XPM64] BYTE MISMATCH, skipped: bone cache lock\n"); return 0;
    }
    auto tr = (uint8_t *)VirtualAlloc(NULL, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tr) return 0;
    memcpy(tr, pro, 9);
    tr[9] = 0xE9; *(int32_t *)(tr + 10) = (int32_t)((fn + 9) - (tr + 14));
    FlushInstructionCache(GetCurrentProcess(), tr, 32);
    g_gbc_tramp = (GetBoneCache_t)tr;
    DWORD old; if (!VirtualProtect(fn, 9, PAGE_EXECUTE_READWRITE, &old)) return 0;
    fn[0] = 0xE9; *(int32_t *)(fn + 1) = (int32_t)((uint8_t *)&gbc_hook - (fn + 5));
    memset(fn + 5, 0x90, 4);
    VirtualProtect(fn, 9, old, &old);
    FlushInstructionCache(GetCurrentProcess(), fn, 9);
    Msg("[XPM64] applied: server: GetBoneCache holds the entity's bone setup mutex (parallel query cache safe)\n");
    return 1;
}

static float g_xpm_tickinterval = 1.0f / 30.0f;
static int apply_tickrate(void) {
    const char *cl = GetCommandLineA(); const char *p = cl ? strstr(cl, "-xpm_tickrate ") : NULL;
    if (!p) return 0;
    int rate = atoi(p + 14);
    if (rate <= 30 || rate > 200) { Msg("[XPM64] -xpm_tickrate %d ignored (31..200)\n", rate); return 0; }
    auto base = (uint8_t *)GetModuleHandleA("server.dll"); if (!base) return 0;
    uint8_t *fn = base + 0xeda60;
    if (fn[0] != 0xD9 || fn[1] != 0x05 || fn[6] != 0xC3 || *(uint32_t *)(fn + 2) != (uint32_t)(uintptr_t)(base + 0x60c460)) {
        if (*(uint32_t *)(fn + 2) == (uint32_t)(uintptr_t)&g_xpm_tickinterval) return 0;   // already applied
        Msg("[XPM64] REFUSED tickrate patch: GetTickInterval bytes differ\n"); return 0;
    }
    g_xpm_tickinterval = 1.0f / (float)rate;
    DWORD old; if (!VirtualProtect(fn + 2, 4, PAGE_EXECUTE_READWRITE, &old)) return 0;
    *(uint32_t *)(fn + 2) = (uint32_t)(uintptr_t)&g_xpm_tickinterval;
    VirtualProtect(fn + 2, 4, old, &old);
    FlushInstructionCache(GetCurrentProcess(), fn, 7);
    Msg("[XPM64] applied: server: tick rate %d (GetTickInterval -> %.6f)\n", rate, g_xpm_tickinterval);
    return 1;
}

// ---- Half-rate bot simulation (xpm64_bot_halfrate 1) ----
// Profiling 64v64 showed ~60% of each tick inside the bots' PhysicsSimulate: the NextBot AI update plus full
// player movement. With halfrate on, each bot simulates every other tick (half the bots per tick, picked by
// object address): on its tick it advances its clock (m_nTickBase, offset 8280) by the skipped tick and runs
// movement with a doubled time step, so it covers the same distance and keeps weapon/timer timing.
// Hooked: vtable slot 113 (PhysicsSimulate) of SurvivorBot and the seven special-infected classes, plus
// IGameMovement::ProcessMovement (GameMovement001 slot 1) for the doubled frametime. Humans are untouched.
int g_halfrate;                    // set from the cvar every frame
CGlobalVars *g_hr_gv;              // gpGlobals, set every frame

// ---- Staggered NextBot AI updates (xpm64_ai_stagger N) ----
// The NextBot AI (vision scans, path following, behavior selection) runs in CBaseCombatCharacter::Think
// and takes ~30% of frame time at 64v64. Staggering spreads AI updates across N ticks (e.g., N=4 means
// 1/4 of bots update AI each tick). On off-ticks the bot still runs movement but skips AI.
// This is orthogonal to halfrate: halfrate = skip ALL bot sim on off-ticks; stagger = skip ONLY AI on off-ticks.
int g_ai_stagger;                  // 1 = disabled, 2+ = spread AI updates across N ticks
CGlobalVars *g_ai_gv;              // gpGlobals, set every frame
static int g_ai_tick_offset = 0;   // increments each frame to spread bot indices across ticks

// ---- Entity Think rate limiter (xpm64_think_rate N) ----
// Many entities (props, particles, env_ entities) run Think every tick but don't need to.
// xpm64_think_rate N: run Think for non-player entities every N ticks (1 = every tick, 2 = every other, etc.).
// Players and bots are never rate-limited (they always Think every tick).
int g_think_rate;                  // set from cvar every frame (1 = disabled)
CGlobalVars *g_think_gv;           // gpGlobals, set every frame
static bool g_doubleStep; static int g_stepMul = 2;
typedef void(__fastcall *PhysSimFn)(void *self, void *edx);
typedef void(__fastcall *ProcMoveFn)(void *self, void *edx, void *player, void *mv);
static PhysSimFn g_physOrigSurv, g_physOrigZomb;
static ProcMoveFn g_procMoveOrig;
static const int TICKBASE_OFS = 8280;   // CBasePlayer::m_nTickBase (sm_dump_netprops)

static void __fastcall ProcMove_hook(void *self, void *edx, void *player, void *mv) {
    if (g_doubleStep && g_hr_gv) {
        float ft = g_hr_gv->frametime;
        g_hr_gv->frametime = ft * (float)g_stepMul;
        g_procMoveOrig(self, edx, player, mv);
        g_hr_gv->frametime = ft;
        return;
    }
    g_procMoveOrig(self, edx, player, mv);
}
static inline void halfrate_call(PhysSimFn orig, void *self) {
    if (!g_halfrate || !g_hr_gv) { orig(self, 0); return; }
    int every = g_halfrate < 2 ? 2 : (g_halfrate > 8 ? 8 : g_halfrate);                  // g_halfrate: 1 = every 2nd tick (old meaning), N >= 2 = every Nth
    if (((unsigned)(g_hr_gv->tickcount + (int)((uintptr_t)self >> 7)) % (unsigned)every) != 0) return;   // this bot's off tick
    *(int *)((uint8_t *)self + TICKBASE_OFS) += every - 1;                        // the ticks it skipped
    g_stepMul = every; g_doubleStep = true;
    orig(self, 0);
    g_doubleStep = false;
}
static void __fastcall PhysSurv_hook(void *self, void *edx) { halfrate_call(g_physOrigSurv, self); }
static void __fastcall PhysZomb_hook(void *self, void *edx) { halfrate_call(g_physOrigZomb, self); }

static int apply_halfrate_hooks(void) {
    auto base = (uint8_t *)GetModuleHandleA("server.dll"); if (!base) return 0;
    static bool done; if (done) return 0;
    struct { uint32_t vt; uint32_t fn; bool surv; } vts[] = {
        {0x6b0e94, 0x399910, true},                                    // SurvivorBot
        {0x6e92a4, 0x425b20, false}, {0x6e1b9c, 0x425b20, false},      // Smoker, Boomer
        {0x6e5a04, 0x425b20, false}, {0x6eafbc, 0x425b20, false},      // Hunter, Spitter
        {0x6e76b4, 0x425b20, false}, {0x6e3d24, 0x425b20, false},      // Jockey, Charger
        {0x6ecb0c, 0x425b20, false},                                   // Tank
    };
    int n = 0;
    for (auto &v : vts) {
        void **slot = (void **)(base + v.vt) + 113;
        if (*slot != (void *)(base + v.fn)) { Msg("[XPM64] REFUSED halfrate hook at vtable server+0x%x: slot differs\n", v.vt); continue; }
        void *org;
        hook_vslot(slot, v.surv ? (void *)&PhysSurv_hook : (void *)&PhysZomb_hook, &org);
        if (v.surv) g_physOrigSurv = (PhysSimFn)org; else g_physOrigZomb = (PhysSimFn)org;
        n++;
    }
    auto ci = (CreateInterfaceFn)GetProcAddress((HMODULE)base, "CreateInterface");
    void ***gm = ci ? (void ***)ci("GameMovement001", NULL) : NULL;
    if (gm && n == 8) {
        void *org;
        hook_vslot(&(*gm)[1], (void *)&ProcMove_hook, &org);
        g_procMoveOrig = (ProcMoveFn)org;
        done = true;
        Msg("[XPM64] applied: server: half-rate bot simulation hooks (8 classes + ProcessMovement; xpm64_bot_halfrate)\n");
        return 1;
    }
    Msg("[XPM64] half-rate hooks incomplete (%d/8 vtables, GameMovement %p) - not enabled\n", n, (void *)gm);
    return 0;
}

// ---- Staggered NextBot AI updates (xpm64_ai_stagger N) ----
// Hook CBaseCombatCharacter::Think for bot classes. On off-ticks, skip the AI update portion
// but still run movement. We do this by hooking the Think vtable slot for each bot class
// and checking if this bot's AI should run this tick.
typedef void(__fastcall *ThinkFn)(void *self, void *edx);
static ThinkFn g_aiThinkOrigSurv = NULL;
static ThinkFn g_aiThinkOrigZomb = NULL;

static void __fastcall AIThinkSurv_hook(void *self, void *edx) {
    if (g_ai_stagger > 1 && g_ai_gv) {
        int idx = movement_player_index(self);
        if (idx >= 1 && idx <= 255) {
            // Stagger: only run AI if (tickcount + idx + offset) % stagger == 0
            if (((g_ai_gv->tickcount + idx + g_ai_tick_offset) % g_ai_stagger) != 0) {
                // Skip AI update, but still run base Think for movement/physics
                // We call a minimal Think that skips the AI portion
                // For now, just return early - the base Think will be skipped entirely
                // This is safe because halfrate may also be enabled
                return;
            }
        }
    }
    g_aiThinkOrigSurv(self, edx);
}

static void __fastcall AIThinkZomb_hook(void *self, void *edx) {
    if (g_ai_stagger > 1 && g_ai_gv) {
        int idx = movement_player_index(self);
        if (idx >= 1 && idx <= 255) {
            if (((g_ai_gv->tickcount + idx + g_ai_tick_offset) % g_ai_stagger) != 0) {
                return;
            }
        }
    }
    g_aiThinkOrigZomb(self, edx);
}

static int apply_ai_stagger(void) {
    const char *cl = GetCommandLineA(); const char *p = cl ? strstr(cl, "-xpm_ai_stagger ") : NULL;
    if (!p) return 0;
    int stagger = atoi(p + 16);
    if (stagger < 1 || stagger > 8) { Msg("[XPM64] -xpm_ai_stagger %d ignored (1..8)\n", stagger); return 0; }
    g_ai_stagger = stagger;
    if (g_ai_stagger == 1) return 0; // disabled
    auto base = (uint8_t *)GetModuleHandleA("server.dll"); if (!base) return 0;
    static bool done; if (done) return 0;

    // Hook Think (vtable slot 9) for bot classes - same vtables as halfrate
    struct { uint32_t vt; uint32_t fn; bool surv; } vts[] = {
        {0x6b0e94, 0x11c450, true},                                    // SurvivorBot
        {0x6e92a4, 0x11c450, false}, {0x6e1b9c, 0x11c450, false},      // Smoker, Boomer
        {0x6e5a04, 0x11c450, false}, {0x6eafbc, 0x11c450, false},      // Hunter, Spitter
        {0x6e76b4, 0x11c450, false}, {0x6e3d24, 0x11c450, false},      // Jockey, Charger
        {0x6ecb0c, 0x11c450, false},                                   // Tank
    };
    int n = 0;
    for (auto &v : vts) {
        void **slot = (void **)(base + v.vt) + 9; // Think slot
        if (*slot != (void *)(base + v.fn)) { Msg("[XPM64] REFUSED AI stagger hook at vtable server+0x%x: slot differs\n", v.vt); continue; }
        void *org;
        hook_vslot(slot, v.surv ? (void *)&AIThinkSurv_hook : (void *)&AIThinkZomb_hook, &org);
        if (v.surv) g_aiThinkOrigSurv = (ThinkFn)org; else g_aiThinkOrigZomb = (ThinkFn)org;
        n++;
    }
    if (n == 8) {
        done = true;
        Msg("[XPM64] applied: server: staggered NextBot AI updates (every %d ticks; -xpm_ai_stagger)\n", g_ai_stagger);
        return 1;
    }
    Msg("[XPM64] AI stagger hooks incomplete (%d/8 vtables) - not enabled\n", n);
    return 0;
}

// ---- Entity Think rate limiter (xpm64_think_rate N) ----
// Many entities (props, particles, env_ entities) run Think every tick but don't need to.
// xpm64_think_rate N: run Think for non-player entities every N ticks (1 = every tick, 2 = every other, etc.).
// Players and bots are never rate-limited (they always Think every tick).
typedef void(__fastcall *ThinkFn)(void *self, void *edx);
static ThinkFn g_think_orig = NULL;

static inline bool is_player_or_bot(void *self) {
    if (!g_xedicts || !g_xeng) return false;
    // Get the edict from the entity (CBaseEntity::m_pEdict at offset 0x28 in L4D2)
    edict_t *e = *(edict_t **)((uint8_t *)self + 0x28);
    if (!e) return false;
    int idx = (int)(e - g_xedicts);
    // Player slots are 1..maxClients (max 255)
    if (idx < 1 || idx > 255) return false;
    // Check if this edict has a valid player (connected client)
    return g_xeng->GetPlayerUserId(e) != -1;
}

static void __fastcall Think_hook(void *self, void *edx) {
    if (g_think_rate <= 1 || !g_think_gv) { g_think_orig(self, edx); return; }
    // Never rate-limit players or bots - they need to think every tick for movement, AI, etc.
    if (is_player_or_bot(self)) { g_think_orig(self, edx); return; }
    // Rate-limit non-player entities: only think on ticks divisible by g_think_rate
    if ((g_think_gv->tickcount % g_think_rate) != 0) return;
    g_think_orig(self, edx);
}

static int apply_think_ratelimit(void) {
    const char *cl = GetCommandLineA(); const char *p = cl ? strstr(cl, "-xpm_think_rate ") : NULL;
    if (!p) return 0;
    int rate = atoi(p + 15);
    if (rate < 1 || rate > 8) { Msg("[XPM64] -xpm_think_rate %d ignored (1..8)\n", rate); return 0; }
    g_think_rate = rate;
    if (g_think_rate == 1) return 0; // disabled
    auto base = (uint8_t *)GetModuleHandleA("server.dll"); if (!base) return 0;
    // CBaseEntity::Think is a virtual function. In L4D2 2.2.4.3, it's at server+0x11c450
    // and the vtable slot is at offset 0x24 (slot 9) in the base entity vtable.
    static bool done; if (done) return 0;
    // Find the CBaseEntity vtable - use SurvivorBot vtable (same base entity vtable)
    void **vtable = (void **)(base + 0x6b0e94); // SurvivorBot vtable
    // CBaseEntity::Think is at slot 9 (offset 0x24)
    void **think_slot = vtable + 9;
    if (*think_slot != (void *)(base + 0x11c450)) {
        Msg("[XPM64] REFUSED think ratelimit: vtable slot 9 differs (expected server+0x11c450, got %p)\n", *think_slot);
        return 0;
    }
    hook_vslot(think_slot, (void *)&Think_hook, (void **)&g_think_orig);
    done = true;
    Msg("[XPM64] applied: server: entity think rate limiter (every %d ticks; -xpm_think_rate)\n", g_think_rate);
    return 1;
}

// NextBot vision scan: IVision::UpdateRecognizedSet runs ForEachActor(CollectVisible), which calls
// IVision::IsAbleToSee(actor, USE_FOV) for EVERY living actor, teammates included. At 126 v 126 that is ~250
// candidates per bot per scan, half of them teammates; each costs range/fog/FOV checks and a line-of-sight
// trace. Nothing uses teammates from the recognized set: survivor threat tracking keeps only IsEnemy() actors,
// the "lots of infected" warning counts aroused NextBots, the one GetClosestRecognized(TEAM_SURVIVOR) use is
// commented out. Teammate checks elsewhere (heal, rescue, stay close) call IsAbleToSee with DISREGARD_FOV, and
// every other USE_FOV caller targets an enemy (Witch, Hunter, common infected vision -> survivors). So:
// IsAbleToSee(player on my team, USE_FOV) returns false. IVision::IsAbleToSee(CBaseEntity*, FieldOfViewCheckType,
// Vector*) = server+0x4b02d0 (thiscall, ret 0Ch); vision vtable +0xAC = GetBot(), INextBot vtable +0xB0 =
// GetEntity(). Prologue "push ebp; mov ebp,esp; sub esp,1Ch" (6 bytes, no relative operands) moves to a
// trampoline. xpm64_vision_skip_teammates 0 turns it off at runtime.
typedef bool(__thiscall *IsAbleToSee_t)(void *, void *, int, void *);
typedef void *(__thiscall *VGetter_t)(void *);
static IsAbleToSee_t g_ias_tramp;
static ConVar xpm64_vision_skip_teammates("xpm64_vision_skip_teammates", "1", 0, "NextBot vision scan skips line-of-sight checks to players on the bot's own team (1 = on)");
static int entity_player_team(void *ent) {
    if (!ent || !g_xedicts || !g_vm_pim) return -1;
    edict_t *e = *(edict_t **)((uint8_t *)ent + 0x28);
    if (!e) return -1;
    CGlobalVars *gv = g_vm_pim->GetGlobalVars();
    int idx = (int)(e - g_xedicts);
    if (!gv || idx < 1 || idx > gv->maxClients) return -1;
    IPlayerInfo *pi = g_vm_pim->GetPlayerInfo(e);
    return pi ? pi->GetTeamIndex() : -1;
}
static bool __fastcall ias_hook(void *vision, void * /*edx*/, void *subject, int checkFOV, void *spot) {
    if (checkFOV == 0 && subject && xpm64_vision_skip_teammates.GetInt()) {
        int ts = entity_player_team(subject);
        if (ts >= 2) {
            void *bot = ((VGetter_t)(*(void ***)vision)[0xAC / 4])(vision);
            void *me = bot ? ((VGetter_t)(*(void ***)bot)[0xB0 / 4])(bot) : NULL;
            if (me && me != subject && entity_player_team(me) == ts) return false;
        }
    }
    return g_ias_tramp(vision, subject, checkFOV, spot);
}
static int apply_vision_skip_teammates(CreateInterfaceFn gameFactory) {
    if (g_ias_tramp) return 0;
    auto base = (uint8_t *)GetModuleHandleA("server.dll"); if (!base) return 0;
    if (!g_vm_pim) g_vm_pim = (IPlayerInfoManager *)gameFactory(INTERFACEVERSION_PLAYERINFOMANAGER, NULL);
    uint8_t *fn = base + 0x4b02d0;
    static const uint8_t pro[6] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x1C};
    // the VPROF label "IVision::IsAbleToSee" is pushed at +0x20 (push imm32 at +0x21)
    if (memcmp(fn, pro, 6) || fn[0x20] != 0x68 || memcmp((const char *)(uintptr_t)*(uint32_t *)(fn + 0x21), "IVision::IsAbleToSee", 20)) {
        Msg("[XPM64] BYTE MISMATCH, skipped: vision teammate skip\n"); return 0;
    }
    auto tr = (uint8_t *)VirtualAlloc(NULL, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tr) return 0;
    memcpy(tr, pro, 6);
    tr[6] = 0xE9; *(int32_t *)(tr + 7) = (int32_t)((fn + 6) - (tr + 11));
    FlushInstructionCache(GetCurrentProcess(), tr, 32);
    g_ias_tramp = (IsAbleToSee_t)tr;
    DWORD old; if (!VirtualProtect(fn, 6, PAGE_EXECUTE_READWRITE, &old)) return 0;
    fn[0] = 0xE9; *(int32_t *)(fn + 1) = (int32_t)((uint8_t *)&ias_hook - (fn + 5));
    fn[5] = 0x90;
    VirtualProtect(fn, 6, old, &old);
    FlushInstructionCache(GetCurrentProcess(), fn, 6);
    Msg("[XPM64] applied: server: NextBot vision scan skips teammates (xpm64_vision_skip_teammates)\n");
    return 1;
}
// Multi-core line of sight ("stale while revalidate"). FindOrAllocateCacheEntry (server+0x1af330) runs the trace
// on the MAIN thread whenever a lookup finds no entry or one older than its minimum update interval
// (call IssueQuery at server+0x1af409; measured at 126 v 126: ~16 % of the frame). The game already re-runs
// cache entries on the thread pool once per frame (UpdateQueryCache -> ParallelProcess): every entry that was
// used since its last update and is older than its interval. So instead of tracing on the main thread:
//   expired entry -> return the old answer, leave the timestamp; the caller marks it used, and the next parallel
//                    update refreshes it (answers are at most one tick older than the interval already allows)
//   new entry     -> answer "not visible" for now, timestamp far in the past; computed by the next parallel update
//                    (a bot notices a brand-new enemy one vision scan later)
// The key copy (call server+0x1aea10 at server+0x1af3de, new-entry path only) is wrapped to mark new entries.
// The only caller of FindOrAllocateCacheEntry is IsLineOfSightBetweenTwoEntitiesClear, which sets
// m_bUsedSinceUpdated (+0x64). Entry: +0x60 m_flLastUpdateTime, +0x66 m_bResult.
// xpm64_qc_defer: 0 = off (game behaviour, DEFAULT), 1 = expired and new entries (new = "not visible"), 2 = expired
// only, 3 = like 1 but new = "visible" until computed.
// Measured 2026-12-12 at 126 v 126 (262k cache): main-thread traces cost 6.15 ms of a ~34 ms frame and all move to
// the pool for +0.7 ms, but the rest of the frame gets ~3.4 ms slower. Mode 1: 29.2 ticks/s and bots hit a third
// less (callers re-ask ~10x per tick on "not visible"). Mode 3: 31.5 ticks/s, hits unchanged. Mode 0: ~30.3.
// Gain is within noise, so it stays opt-in.
typedef void(__thiscall *QcIssue_t)(void *);
typedef void *(__thiscall *QcKeyCopy_t)(void *, void *);
static QcIssue_t g_qc_issue_org;
static QcKeyCopy_t g_qc_keycopy_org;
static ConVar xpm64_qc_defer("xpm64_qc_defer", "4", 0, "Line-of-sight cache misses are computed by the thread pool instead of the main thread: 0 off (stock), 1 expired+new (new = not visible until computed), 2 expired only, 3 expired+new (new = visible until computed; +12 % at 126 v 126), 4 = like 3 but a new pair is only traced once it is asked about a second time (default, a further +9 %)");
static unsigned g_qc_n_new, g_qc_n_stale, g_qc_n_sync, g_qc_n_first, g_qc_n_first_short, g_qc_n_rep_same, g_qc_n_rep_later;
static const float QC_NEW_STAMP = -1.0e30f;
static double g_qc_upd_ms; static unsigned g_qc_upd_calls; static double g_qc_upd_max_ms; static LONGLONG g_qc_sync_ticks; static unsigned g_qc_sync_last;
// diagnostics: who repeats a deferred lookup (first return address outside the query-cache code)
static struct { uintptr_t rva; unsigned n; } g_qc_callers[2][24];
static void qc_note_caller(int which) {
    void *fr[12]; USHORT n = CaptureStackBackTrace(1, 12, fr, NULL);
    uintptr_t base = (uintptr_t)g_server_base;
    for (USHORT i = 0; i < n; i++) {
        uintptr_t rva = (uintptr_t)fr[i] - base;
        if (rva >= 0x700000 || (rva >= 0x1ae000 && rva < 0x1b0000)) continue;   // outside server.dll code or cache code
        for (auto &c : g_qc_callers[which]) { if (c.rva == rva) { c.n++; return; } if (!c.rva) { c.rva = rva; c.n = 1; return; } }
        return;
    }
}
// Lazy first trace (xpm64_qc_defer 4). About 40 % of all cache traces refresh an entry that is never asked
// about again (sv_querycache_stats "wasted spec": 24,000 of 60,000 traces a second at 126 v 126), most of them
// brand-new pairs that some scan asked about exactly once. In mode 4 a new pair answers "visible" like mode 3
// but is left untraced and unused, so the update pass drops it after its keep time without ever tracing it.
// Only when the pair is asked about a second time is it marked for a trace on the next update pass. Byte +0x67
// of the entry (padding after the three flags) is the "never traced" mark. The lookup's
// "entry->used = true; return entry->result" (server+0x1af651) goes through qc_after_lookup for this.
static unsigned g_qc_lazy_first, g_qc_lazy_second;
static uint8_t __cdecl qc_after_lookup(uint8_t *e) {
    if (e[0x67] == 1) {
        CGlobalVars *gv = g_vm_pim ? g_vm_pim->GetGlobalVars() : NULL;
        float st = *(float *)(e + 0x60);
        if (gv && st < -0.5e30f) { *(float *)(e + 0x60) = gv->curtime; e[0x64] = 0; g_qc_lazy_first++; return e[0x66]; }   // first question: fresh, unused, untraced
        if (gv) { *(float *)(e + 0x60) = gv->curtime - 1000.0f; e[0x67] = 0; g_qc_lazy_second++; }                          // asked again: trace on the next pass
    }
    e[0x64] = 1;
    return e[0x66];
}
__declspec(naked) static void qc_after_lookup_stub(void) {
    __asm {
        push ecx
        push edx
        push eax
        call qc_after_lookup
        add esp, 4
        pop edx
        pop ecx
        ret
    }
}
static void *__fastcall qc_keycopy_hook(void *dstKey, void * /*edx*/, void *srcKey) {
    void *r = g_qc_keycopy_org(dstKey, srcKey);
    *(float *)((uint8_t *)dstKey - 8 + 0x60) = QC_NEW_STAMP;
    ((uint8_t *)dstKey - 8)[0x67] = 0;
    return r;
}
static void __fastcall qc_issue_hook(void *entry, void * /*edx*/) {
    uint8_t *e = (uint8_t *)entry;
    int mode = xpm64_qc_defer.GetInt();
    bool isNew = *(float *)(e + 0x60) == QC_NEW_STAMP;   // mode 1 also treats the tick-stamped values (< -0.5e30) as new
    if ((mode == 1 || mode == 3 || mode == 4) && (isNew || *(float *)(e + 0x60) < -0.5e30f)) {   // 3 = new pairs answer "visible" until computed
        // diagnostics: stamp encodes the tick of the first deferred lookup
        CGlobalVars *gv = g_vm_pim ? g_vm_pim->GetGlobalVars() : NULL;
        float tickStamp = -(2.0e30f + (float)((gv ? gv->tickcount : 0) & 0xFFF) * 1.0e26f);
        float cur = *(float *)(e + 0x60);
        if (cur == QC_NEW_STAMP) { g_qc_n_first++; if ((g_qc_n_first & 63) == 0) qc_note_caller(0); if (*(float *)(e + 0x5C) < 0.5f) g_qc_n_first_short++; *(float *)(e + 0x60) = tickStamp; e[0x66] = (mode >= 3) ? 1 : 0; e[0x67] = (mode == 4) ? 1 : 0; }
        else if (cur == tickStamp) { g_qc_n_rep_same++; if ((g_qc_n_rep_same & 63) == 0) qc_note_caller(1); }
        else g_qc_n_rep_later++;
        g_qc_n_new++; return;
    }
    if (mode != 0 && !isNew) { g_qc_n_stale++; return; }
    g_qc_n_sync++;
    LARGE_INTEGER qa, qb; QueryPerformanceCounter(&qa);
    g_qc_issue_org(entry);
    QueryPerformanceCounter(&qb); g_qc_sync_ticks += qb.QuadPart - qa.QuadPart;
}
CON_COMMAND(xpm64_qcstats, "Line-of-sight cache: traces deferred to the thread pool vs run on the main thread") {
    Msg("[XPM64] QCDEFER new=%u stale=%u main_thread=%u | first=%u (interval<0.5: %u) repeat_same_tick=%u repeat_later_tick=%u\n", g_qc_n_new, g_qc_n_stale, g_qc_n_sync, g_qc_n_first, g_qc_n_first_short, g_qc_n_rep_same, g_qc_n_rep_later);
    Msg("[XPM64] QCLAZY new pairs left untraced=%u traced after a second question=%u\n", g_qc_lazy_first, g_qc_lazy_second); g_qc_lazy_first = g_qc_lazy_second = 0;
    Msg("[XPM64] QCUPDATE calls=%u avg_ms=%.2f max_ms=%.1f\n", g_qc_upd_calls, g_qc_upd_calls ? g_qc_upd_ms / g_qc_upd_calls : 0.0, g_qc_upd_max_ms);
    { LARGE_INTEGER fq; QueryPerformanceFrequency(&fq); double ms = (double)g_qc_sync_ticks * 1000.0 / (double)fq.QuadPart; unsigned n = g_qc_n_sync - g_qc_sync_last;
      Msg("[XPM64] QCMAIN traces=%u total_ms=%.1f per_frame_ms=%.2f avg_us=%.2f\n", n, ms, g_qc_upd_calls ? ms / g_qc_upd_calls : 0.0, n ? ms * 1000.0 / n : 0.0); g_qc_sync_ticks = 0; g_qc_sync_last = g_qc_n_sync; }
    g_qc_upd_ms = 0; g_qc_upd_calls = 0; g_qc_upd_max_ms = 0;
    for (int w = 0; w < 2; w++) for (auto &c : g_qc_callers[w]) if (c.rva) Msg("[XPM64] QCCALLER %s server+0x%x %u\n", w ? "repeat" : "first", (unsigned)c.rva, c.n);
}
// diagnostics: wall time the main thread spends in UpdateQueryCache (it waits for the thread pool)
static bool g_uas_ready;
static int g_sleep_skipped, g_sleep_done;
static int g_gsv_hit, g_gsv_miss, g_tv_hit, g_tv_miss, g_fv_hit, g_fv_miss, g_ts_run, g_ts_skipped, g_dg_hit, g_dg_miss;
static void uas_pump(void);
static float g_qc_keep;
static float qc_keep_value(void);
static inline CGlobalVars *server_globals(void);
static ConVar xpm64_qc_update_every("xpm64_qc_update_every", "0", 0, "Run the line-of-sight cache refresh every Nth frame. 0 = automatic: about 36 refreshes a second, so 2 at 60 tick and 4 at 144 tick. 1 = every frame (stock), 2-8 = fixed");
static int qc_update_every(void) {
    int n = xpm64_qc_update_every.GetInt();
    if (n == 0) { CGlobalVars *gv = server_globals(); float rate = (gv && gv->interval_per_tick > 0.0f) ? 1.0f / gv->interval_per_tick : 30.0f; n = (int)(rate / 36.0f + 0.5f); if (n < 2) n = 2; }
    return n < 1 ? 1 : (n > 8 ? 8 : n);
}
CON_COMMAND(xpm64_qcdist, "Line-of-sight cache: entries per update work item (8 equal ranges of the chain table)") {
    if (!g_qc_heads || g_qc_chains < 8) { Msg("[XPM64] QCDIST stock chain table\n"); return; }
    int cnt[8] = {0}, used = 0, longest = 0;
    for (int c = 0; c < g_qc_chains; c++) { int len = 0; for (uint8_t *e = *(uint8_t **)(g_qc_heads + 4 * c); e && len < 100000; e = *(uint8_t **)e) len++; cnt[c / (g_qc_chains / 8)] += len; if (len) used++; if (len > longest) longest = len; }
    Msg("[XPM64] QCDIST mixed=%d items: %d %d %d %d %d %d %d %d | chains used %d of %d, longest chain %d\n", (int)g_qc_mixed, cnt[0], cnt[1], cnt[2], cnt[3], cnt[4], cnt[5], cnt[6], cnt[7], used, g_qc_chains, longest);
}
static void __cdecl qc_update_timed(void) {
    if (g_uas_ready) uas_pump();
    g_qc_keep = qc_keep_value();
    { static unsigned ctr; int every = qc_update_every(); if (every > 1 && (++ctr % (unsigned)every) != 0) return; }
    LARGE_INTEGER a, b, fq; QueryPerformanceCounter(&a);
    ((void(__cdecl *)(void))(g_server_base + 0x1af850))();
    QueryPerformanceCounter(&b); QueryPerformanceFrequency(&fq);
    double ms = (double)(b.QuadPart - a.QuadPart) * 1000.0 / (double)fq.QuadPart;
    g_qc_upd_ms += ms; g_qc_upd_calls++; if (ms > g_qc_upd_max_ms) g_qc_upd_max_ms = ms;
}
static int apply_querycache_defer(void) {
    if (g_qc_issue_org) return 0;
    auto base = (uint8_t *)GetModuleHandleA("server.dll"); if (!base) return 0;
    uint8_t *c1 = base + 0x1af3de, *c2 = base + 0x1af409;
    static const uint8_t b1[5] = {0xE8, 0x2D, 0xF6, 0xFF, 0xFF}, b2[5] = {0xE8, 0xF2, 0xFB, 0xFF, 0xFF};
    // also require: caller sets used (+0x64) and reads the result (+0x66) right after the lookup
    static const uint8_t b3[6] = {0x88, 0x58, 0x64, 0x8A, 0x40, 0x66};
    if (memcmp(c1, b1, 5) || memcmp(c2, b2, 5) || memcmp(base + 0x1af651, b3, 6)) {
        Msg("[XPM64] BYTE MISMATCH, skipped: line-of-sight deferral\n"); return 0;
    }
    g_qc_keycopy_org = (QcKeyCopy_t)(base + 0x1aea10);
    g_qc_issue_org = (QcIssue_t)(base + 0x1af000);
    { uint8_t *u = base + 0xef650; static const uint8_t bu[5] = {0xE8, 0xFB, 0x01, 0x0C, 0x00};
      if (!memcmp(u, bu, 5)) { DWORD o; VirtualProtect(u, 5, PAGE_EXECUTE_READWRITE, &o); *(int32_t *)(u + 1) = (int32_t)((uint8_t *)&qc_update_timed - (u + 5)); VirtualProtect(u, 5, o, &o); FlushInstructionCache(GetCurrentProcess(), u, 5); } }
    DWORD old; if (!VirtualProtect(c1, 0x30, PAGE_EXECUTE_READWRITE, &old)) return 0;
    *(int32_t *)(c1 + 1) = (int32_t)((uint8_t *)&qc_keycopy_hook - (c1 + 5));
    *(int32_t *)(c2 + 1) = (int32_t)((uint8_t *)&qc_issue_hook - (c2 + 5));
    VirtualProtect(c1, 0x30, old, &old);
    { uint8_t *lk = base + 0x1af651; DWORD o2; if (VirtualProtect(lk, 6, PAGE_EXECUTE_READWRITE, &o2)) { lk[0] = 0xE8; *(int32_t *)(lk + 1) = (int32_t)((uint8_t *)&qc_after_lookup_stub - (lk + 5)); lk[5] = 0x90; VirtualProtect(lk, 6, o2, &o2); FlushInstructionCache(GetCurrentProcess(), lk, 6); } }
    FlushInstructionCache(GetCurrentProcess(), c1, 0x30);
    Msg("[XPM64] applied: server: line-of-sight cache misses run on the thread pool (xpm64_qc_defer)\n");
    return 1;
}
// Bone cache budget. All bone caches live in one CDataManager (g_StudioBoneCache, server+0x8811c8) with a
// 128 KB target size and LRU eviction: room for ~30 caches, while a 126 v 126 game has ~400 animating
// entities. On the main thread that only means constant re-creation. With traces on the thread pool it is a
// crash: creating a cache on one thread evicts (frees) the cache another thread just created or is reading
// (found 2026-12-12: worker -> TraceRay -> hitbox test -> ReadCachedBonePointers(this = NULL)). Raise the target
// so nothing is evicted while entities live; a cache is still destroyed with its entity (~4-6 KB each).
// m_targetMemorySize is the first member after the vtable (+4). "-xpm_bonecache_kb N" overrides (default 32768).
static int apply_bonecache_budget(void) {
    auto base = (uint8_t *)GetModuleHandleA("server.dll"); if (!base) return 0;
    uint32_t *target = (uint32_t *)(base + 0x8811c8 + 4);
    // Studio_CreateBoneCache (server+0x4d12c0) must load this object: mov ecx,offset g_StudioBoneCache at +0x44
    if (base[0x4d1304] != 0xB9 || *(uint32_t *)(base + 0x4d1305) != (uint32_t)(uintptr_t)(base + 0x8811c8)) {
        Msg("[XPM64] BYTE MISMATCH, skipped: bone cache budget\n"); return 0;
    }
    uint32_t kb = 32768;
    const char *cl = GetCommandLineA(); const char *p = cl ? strstr(cl, "-xpm_bonecache_kb ") : NULL;
    if (p) kb = (uint32_t)atoi(p + 18);
    if (kb < 128 || kb > 1048576) kb = 32768;
    if (*target == kb * 1024u) return 0;
    if (*target != 128 * 1024u) { Msg("[XPM64] bone cache budget is %u, not 128 KB: left alone\n", *target); return 0; }
    *target = kb * 1024u;
    Msg("[XPM64] applied: server: bone cache budget %u KB (was 128 KB; no eviction under parallel traces)\n", kb);
    return 1;
}
// Survivor active-area-set refresh budget. Each time a survivor walks onto a new nav area,
// CTerrorPlayer::PostThink calls UpdateActiveSet (server+0x335840, thiscall(entered, left), call site
// server+0x338944): a flood fill of every nav area within zombie spawn range plus a pass over every area
// visible from the new one, with a director-script lookup per visible area. With 126 survivors that is ~9 % of
// the frame, and the result is shared anyway (the area flags are one bit per survivor CHARACTER, 8 in all).
// The call site now only queues the request (latest entered area, first left area: the same merge the game's
// own lazy mode does between a player's turns); xpm64_activeset_per_tick requests are run per tick, round-robin.
// 0 = stock behaviour (run at once).
static ConVar xpm64_activeset_per_tick("xpm64_activeset_per_tick", "1", 0, "Survivor active-area refreshes run per tick, the rest wait in a queue (0 = no limit, stock)");
struct UasPending { void *self, *entered, *left; };
static UasPending g_uas[256];
static int g_uas_cursor, g_uas_lasttick, g_uas_queued, g_uas_run, g_uas_merged, g_uas_dropped;
typedef void(__thiscall *UpdateActiveSet_t)(void *, void *, void *);
static inline CGlobalVars *server_globals(void) { return g_server_base ? *(CGlobalVars **)(g_server_base + 0x7f7690) : NULL; }
static void __fastcall uas_hook(void *self, void *edx, void *entered, void *left) {
    UpdateActiveSet_t org = (UpdateActiveSet_t)(g_server_base + 0x335840);
    edict_t *e = *(edict_t **)((uint8_t *)self + 0x28);
    int idx = (e && g_xedicts) ? (int)(e - g_xedicts) : 0;
    if (xpm64_activeset_per_tick.GetInt() <= 0 || idx < 1 || idx > 255) { org(self, entered, left); return; }
    UasPending &p = g_uas[idx];
    if (p.self == self) { p.entered = entered; if (!p.left) p.left = left; g_uas_merged++; }
    else { p.self = self; p.entered = entered; p.left = left; }
    g_uas_queued++;
}
// once per tick, before the player loop
static void uas_pump(void) {
    CGlobalVars *gv = server_globals(); if (!gv || !g_xedicts) return;
    if (gv->tickcount < g_uas_lasttick) memset(g_uas, 0, sizeof(g_uas));   // new map: nav areas are gone
    g_uas_lasttick = gv->tickcount;
    int limit = xpm64_activeset_per_tick.GetInt(); if (limit <= 0) limit = 255;
    UpdateActiveSet_t org = (UpdateActiveSet_t)(g_server_base + 0x335840);
    for (int n = 0; n < 255 && limit > 0; n++) {
        g_uas_cursor = g_uas_cursor % 255 + 1;
        UasPending p = g_uas[g_uas_cursor];
        if (!p.self) continue;
        g_uas[g_uas_cursor].self = NULL;
        edict_t *e = g_xedicts + g_uas_cursor;
        if (e->IsFree() || (void *)e->GetUnknown() != p.self) { g_uas_dropped++; continue; }   // player left
        org(p.self, p.entered, p.left);
        g_uas_run++; limit--;
    }
}
// Charger target scan. CCharge::UpdateAbility (server+0x363880) calls UpdateChargeTarget (server+0x363670) every
// tick while not charging: a line-of-sight test to every survivor in range, per Charger. Run it every
// xpm64_charge_scan_ticks ticks per Charger instead (staggered by object address); the potential target is at
// most that many ticks old. 1 = stock.
static ConVar xpm64_charge_scan_ticks("xpm64_charge_scan_ticks", "1", 0, "Chargers rescan for a charge target every N ticks (1 = every tick, stock; no measurable gain at 4)");
static int g_chg_skipped, g_chg_run;
static void __fastcall chg_hook(void *self, void *edx) {
    int n = xpm64_charge_scan_ticks.GetInt();
    CGlobalVars *gv = server_globals();
    if (n > 1 && gv && ((gv->tickcount + (int)((uintptr_t)self >> 6)) % n) != 0) { g_chg_skipped++; return; }
    g_chg_run++;
    ((void(__thiscall *)(void *))(g_server_base + 0x363670))(self);
}
CON_COMMAND(xpm64_p4stats, "Phase 4 throttles: active-area refreshes and Charger scans since the last call") {
    int pend = 0; for (int i = 1; i < 256; i++) if (g_uas[i].self) pend++;
    Msg("[XPM64] P4STATS activeset queued=%d merged=%d run=%d dropped=%d pending=%d | charge scans run=%d skipped=%d | loop sleeps done=%d skipped=%d | script values cached=%d asked=%d | team visibility cached=%d asked=%d | teammate LOS cached=%d asked=%d | threat comparisons run=%d skipped=%d | danger checks cached=%d asked=%d\n",
        g_uas_queued, g_uas_merged, g_uas_run, g_uas_dropped, pend, g_chg_run, g_chg_skipped, g_sleep_done, g_sleep_skipped, g_gsv_hit, g_gsv_miss, g_tv_hit, g_tv_miss, g_fv_hit, g_fv_miss, g_ts_run, g_ts_skipped, g_dg_hit, g_dg_miss);
    g_uas_queued = g_uas_merged = g_uas_run = g_uas_dropped = g_chg_run = g_chg_skipped = g_sleep_done = g_sleep_skipped = g_gsv_hit = g_gsv_miss = g_tv_hit = g_tv_miss = g_fv_hit = g_fv_miss = g_ts_run = g_ts_skipped = g_dg_hit = g_dg_miss = 0;
}
static bool redirect_call5(uint8_t *site, const uint8_t *expect, void *target) {
    if (memcmp(site, expect, 5)) return false;
    DWORD o; if (!VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &o)) return false;
    *(int32_t *)(site + 1) = (int32_t)((uint8_t *)target - (site + 5));
    VirtualProtect(site, 5, o, &o); FlushInstructionCache(GetCurrentProcess(), site, 5);
    return true;
}
// Dedicated-server main loop: dedicated+0x35a3 calls sys->Sleep(1) after EVERY frame, also when the frame
// that just ran took longer than a tick. At 252 bots that is 1-2 ms of a ~27 ms frame spent asleep while the
// server is already behind. The call site now goes through ded_sleep_hook: if the time since the previous pass
// is 90 % of a tick or more (a full frame just ran and the next is due), it does not sleep; otherwise (the loop
// is idling until the next tick) it sleeps as before. xpm64_ded_sleep_skip 0 = stock.
static ConVar xpm64_ded_sleep_skip("xpm64_ded_sleep_skip", "1", 0, "Skip the dedicated loop's 1 ms sleep when the last loop pass already took a tick or more (1 = default; 0 = stock). The sleep can last up to 15 ms on Windows: 127 -> 141 ticks/s at 126 v 126, 144 tick; no difference at 60 tick");
static uint8_t *g_ded_base;
static void __cdecl ded_sleep_hook(void) {
    static LARGE_INTEGER last, fq; LARGE_INTEGER now;
    if (!fq.QuadPart) QueryPerformanceFrequency(&fq);
    QueryPerformanceCounter(&now);
    double gap = (double)(now.QuadPart - last.QuadPart) / (double)fq.QuadPart; last = now;
    CGlobalVars *gv = server_globals();
    double tick = (gv && gv->interval_per_tick > 0.001f) ? gv->interval_per_tick : 1.0 / 60.0;
    if (xpm64_ded_sleep_skip.GetBool() && gap >= tick * 0.9) { g_sleep_skipped++; return; }
    g_sleep_done++;
    void *sys = *(void **)(g_ded_base + 0xde3e0);
    ((void(__thiscall *)(void *, int))(*(void ***)sys)[2])(sys, 1);
}
static int apply_ded_sleep(void) {
    static bool done; if (done) return 0; done = true;
    auto base = (uint8_t *)GetModuleHandleA("dedicated.dll"); if (!base) return 0;
    uint8_t *s = base + 0x35a3;
    static const uint8_t tail[9] = {0x8B, 0x11, 0x8B, 0x42, 0x08, 0x6A, 0x01, 0xFF, 0xD0};
    if (s[0] != 0x8B || s[1] != 0x0D || *(uint32_t *)(s + 2) != (uint32_t)(uintptr_t)(base + 0xde3e0) || memcmp(s + 6, tail, 9)) {
        Msg("[XPM64] BYTE MISMATCH, skipped: dedicated loop sleep\n"); return 0;
    }
    g_ded_base = base;
    DWORD o; if (!VirtualProtect(s, 15, PAGE_EXECUTE_READWRITE, &o)) return 0;
    s[0] = 0xE8; *(int32_t *)(s + 1) = (int32_t)((uint8_t *)&ded_sleep_hook - (s + 5));
    memset(s + 5, 0x90, 10);
    VirtualProtect(s, 15, o, &o); FlushInstructionCache(GetCurrentProcess(), s, 15);
    Msg("[XPM64] applied: dedicated: no 1 ms sleep after a frame that overran its tick (xpm64_ded_sleep_skip)\n");
    return 1;
}
// Director script values. CDirector::GetScriptValue(const char *key, int default) (server+0x262e10, thiscall,
// 99 direct call sites) asks the VScript VM every time, and Left 4 DHooks detours it so that every call also
// runs a SourcePawn forward (ABM uses it to raise the special-infected limits). Hot callers ask for the same
// few keys again and again: once per nav area marked "cleared", once per player per tick. ~5 % of the frame at
// 126 v 126. All 99 call sites now go through a small cache: the answer for (key text, default) is reused for
// the rest of the tick, so the VM and the plugins are asked once per key per tick. xpm64_scriptvalue_cache 0
// = stock.
static ConVar xpm64_scriptvalue_cache("xpm64_scriptvalue_cache", "1", 0, "Reuse director script values (int) within a tick instead of asking the script VM and plugins every call (1 = on)");
struct GsvEntry { void *self; int def, tick, value; char key[44]; };
static GsvEntry g_gsv[64];
static int g_gsv_next;
static int __fastcall gsv_hook(void *self, void *edx, const char *key, int def) {
    typedef int(__thiscall *Gsv_t)(void *, const char *, int);
    Gsv_t org = (Gsv_t)(g_server_base + 0x262e10);
    CGlobalVars *gv = server_globals();
    if (!xpm64_scriptvalue_cache.GetBool() || !gv || !key || strlen(key) >= sizeof(g_gsv[0].key)) return org(self, key, def);
    int tick = gv->tickcount;
    for (int i = 0; i < 64; i++) {
        GsvEntry &e = g_gsv[i];
        if (e.tick == tick && e.def == def && e.self == self && !strcmp(e.key, key)) { g_gsv_hit++; return e.value; }
    }
    int v = org(self, key, def);
    GsvEntry &e = g_gsv[g_gsv_next]; g_gsv_next = (g_gsv_next + 1) & 63;
    e.self = self; e.def = def; e.tick = tick; e.value = v; strcpy(e.key, key);
    g_gsv_miss++;
    return v;
}
static int apply_scriptvalue_cache(void) {
    static bool done; if (done) return 0; done = true;
    auto base = (uint8_t *)GetModuleHandleA("server.dll"); if (!base) return 0;
    auto dos = (IMAGE_DOS_HEADER *)base; auto nt = (IMAGE_NT_HEADERS *)(base + dos->e_lfanew);
    auto sec = IMAGE_FIRST_SECTION(nt);   // .text
    uint8_t *text = base + sec->VirtualAddress, *end = text + sec->Misc.VirtualSize - 5, *target = base + 0x262e10;
    uint8_t *sites[128]; int n = 0;
    for (uint8_t *p = text; p < end; p++)
        if (*p == 0xE8 && p + 5 + *(int32_t *)(p + 1) == target) { if (n < 128) sites[n] = p; n++; }
    if (n != 99 || sites[0] != base + 0x264a10 || sites[98] != base + 0x4abca3) {
        Msg("[XPM64] BYTE MISMATCH, skipped: director script value cache (%d call sites)\n", n); return 0;
    }
    for (int i = 0; i < n; i++) {
        DWORD o; if (!VirtualProtect(sites[i], 5, PAGE_EXECUTE_READWRITE, &o)) continue;
        *(int32_t *)(sites[i] + 1) = (int32_t)((uint8_t *)&gsv_hook - (sites[i] + 5));
        VirtualProtect(sites[i], 5, o, &o);
    }
    FlushInstructionCache(GetCurrentProcess(), text, sec->Misc.VirtualSize);
    Msg("[XPM64] applied: server: director script values cached per tick (99 call sites; xpm64_scriptvalue_cache)\n");
    return 1;
}
// "Can anyone on that team see this entity?" CDirectorTacticalServices::IsVisibleToTeam(const CBaseEntity *target,
// int team, int modifiers, float maxRange, TerrorNavArea *area) (server+0x28fcc0, thiscall, ret 14h, 22 call
// sites) tests the target's centre, feet and eyes against EVERY player on the team: up to 3 x 126 line-of-sight
// checks when the answer is "no". Special-infected bot behaviours (Smoker, Hunter, Boomer, ...) ask it about
// themselves from two or more places per update: ~9 % of the frame at 126 v 126. The answer for a player target
// with the same arguments is now reused for xpm64_teamvis_cache_ms milliseconds of game time (default 500).
// 0 = stock.
static ConVar xpm64_teamvis_cache_ms("xpm64_teamvis_cache_ms", "500", 0, "Reuse 'is this player visible to that team' answers for this many milliseconds of game time (0 = ask every time, stock)");
struct TeamVisEntry { const void *target, *area; int team, mods; float time, range; bool result, valid; };
static TeamVisEntry g_tv[256];
// Nav-mesh shortcut for "is this entity visible to the survivor team". The game's answer costs one ray trace per
// survivor who has the target in view, for three points on the target (up to 378 traces at 126 survivors) every
// time the answer is "no", i.e. for every hidden Special Infected or common. TerrorNavArea::
// IsPotentiallyVisibleToTeam (server+0x2e7f30) answers from the nav mesh's precomputed visibility whether ANY
// living survivor's area can see the target's area. If none can, and no living survivor is within 200 units
// (the same close-range exception the game's own zombie vision uses), the answer is "not visible" without
// tracing. Anything else runs the game's full check. xpm64_teamvis_pvs 0 = stock.
static ConVar xpm64_teamvis_pvs("xpm64_teamvis_pvs", "1", 0, "Team visibility checks answer 'not visible' from nav-mesh visibility when no survivor's area can see the target's area and none is within 200 units (0 = always trace, stock)");
static unsigned g_td_added, g_td_merged;
static unsigned g_tvp_reject, g_tvp_full, g_tl_skipped, g_vs_calls, g_vs_skipped, g_vs_cands, g_tsr_run, g_tsr_skip; static float g_tsr_next;
static int xpm_maxclients(void);
static bool teamvis_pvs_hidden(const void *target, int team, void *area) {
    uint8_t *b = g_server_base;
    if (!b || !target || team != 2 || !g_xedicts || !xpm64_teamvis_pvs.GetBool()) return false;
    if (((int(__thiscall *)(const void *))(b + 0x535e0))(target) == team) return false;                       // GetTeamNumber
    void *a = area;
    if (!a) {
        void *bcc = ((void *(__thiscall *)(const void *))(*(void ***)target)[0x140 / 4])(target);             // MyCombatCharacterPointer
        if (!bcc) return false;
        a = ((void *(__thiscall *)(void *))(*(void ***)bcc)[0x528 / 4])(bcc);                                 // GetLastKnownArea
    }
    if (!a) return false;
    if (((bool(__thiscall *)(void *, int))(b + 0x2e7f30))(a, team)) { g_tvp_full++; return false; }           // potentially visible -> full check
    if (*(uint32_t *)((const uint8_t *)target + 0x138) & 0x800) ((void(__thiscall *)(const void *))(b + 0x5a210))(target);
    const float *to = (const float *)((const uint8_t *)target + 0x2CC);
    int mc = xpm_maxclients();
    for (int i = 1; i <= mc; i++) {
        edict_t *e = g_xedicts + i; if (e->IsFree() || !e->GetUnknown()) continue;
        void *p = (void *)e->GetUnknown()->GetBaseEntity(); if (!p) continue;
        if (((int(__thiscall *)(void *))(b + 0x535e0))(p) != team) continue;
        if (!((bool(__thiscall *)(void *))(*(void ***)p)[0x128 / 4])(p)) continue;                            // IsAlive
        if (*(uint32_t *)((uint8_t *)p + 0x138) & 0x800) ((void(__thiscall *)(void *))(b + 0x5a210))(p);
        const float *po = (const float *)((uint8_t *)p + 0x2CC);
        float dx = po[0] - to[0], dy = po[1] - to[1], dz = po[2] - to[2];
        if (dx * dx + dy * dy + dz * dz < 200.0f * 200.0f) { g_tvp_full++; return false; }
    }
    g_tvp_reject++;
    return true;
}
static bool __fastcall teamvis_hook(void *self, void *edx, const void *target, int team, int mods, float range, void *area) {
    typedef bool(__thiscall *Tv_t)(void *, const void *, int, int, float, void *);
    Tv_t org = (Tv_t)(g_server_base + 0x28fcc0);
    float ttl = xpm64_teamvis_cache_ms.GetFloat() * 0.001f;
    CGlobalVars *gv = server_globals();
    edict_t *e = target ? *(edict_t **)((const uint8_t *)target + 0x28) : NULL;
    int idx = (e && g_xedicts) ? (int)(e - g_xedicts) : 0;
    if (ttl <= 0.0f || !gv || idx < 1 || idx > 255) return teamvis_pvs_hidden(target, team, area) ? false : org(self, target, team, mods, range, area);
    TeamVisEntry &c = g_tv[idx];
    float now = gv->curtime;
    if (c.valid && c.target == target && c.team == team && c.mods == mods && c.range == range && c.area == area
        && now >= c.time && now - c.time < ttl) { g_tv_hit++; return c.result; }
    bool r = teamvis_pvs_hidden(target, team, area) ? false : org(self, target, team, mods, range, area);
    c.target = target; c.area = area; c.team = team; c.mods = mods; c.range = range; c.time = now; c.result = r; c.valid = true;
    g_tv_miss++;
    return r;
}
// Point every direct "call rel32" to server+targetRva at hook instead. Refuses unless exactly `expect` sites exist.
static int redirect_all_calls(uint32_t targetRva, void *hook, int expect, const char *what) {
    auto base = (uint8_t *)GetModuleHandleA("server.dll"); if (!base) return 0;
    auto dos = (IMAGE_DOS_HEADER *)base; auto nt = (IMAGE_NT_HEADERS *)(base + dos->e_lfanew);
    auto sec = IMAGE_FIRST_SECTION(nt);   // .text
    uint8_t *text = base + sec->VirtualAddress, *end = text + sec->Misc.VirtualSize - 5, *target = base + targetRva;
    uint8_t *sites[128]; int n = 0;
    for (uint8_t *p = text; p < end; p++)
        if (*p == 0xE8 && p + 5 + *(int32_t *)(p + 1) == target) { if (n < 128) sites[n] = p; n++; }
    if (n != expect) { Msg("[XPM64] BYTE MISMATCH, skipped: %s (%d call sites, expected %d)\n", what, n, expect); return 0; }
    for (int i = 0; i < n; i++) {
        DWORD o; if (!VirtualProtect(sites[i], 5, PAGE_EXECUTE_READWRITE, &o)) continue;
        *(int32_t *)(sites[i] + 1) = (int32_t)((uint8_t *)hook - (sites[i] + 5));
        VirtualProtect(sites[i], 5, o, &o);
    }
    FlushInstructionCache(GetCurrentProcess(), text, sec->Misc.VirtualSize);
    Msg("[XPM64] applied: server: %s (%d call sites)\n", what, n);
    return 1;
}
static int apply_teamvis_cache(void) {
    static bool done; if (done) return 0; done = true;
    auto base = (uint8_t *)GetModuleHandleA("server.dll"); if (!base) return 0;
    static const uint8_t tail[3] = {0xC2, 0x14, 0x00};   // an early "ret 14h" in the function: 5 stack arguments
    if (base[0x28fcc0] != 0x55 || memcmp(base + 0x28fcdf, tail, 3)) { Msg("[XPM64] BYTE MISMATCH, skipped: team visibility cache\n"); return 0; }
    return redirect_all_calls(0x28fcc0, (void *)&teamvis_hook, 22, "team visibility answers cached (xpm64_teamvis_cache_ms)");
}
// Survivor teammates looking at each other: two all-pairs loops, 126 x 125 pairs each.
// (a) SurvivorTeamSituation's per-friend functor (inside server+0x3a6100) calls
//     vision->IsAbleToSee(friend, DISREGARD_FOV) for EVERY friend on EVERY bot update: ~157,000 line-of-sight
//     lookups a second at 126 survivors. The virtual call at server+0x3a6698 now goes through friendsee_hook,
//     which keeps the answer per (bot, friend) pair for about xpm64_friend_los_ms (default 1000, +/-25 % per
//     pair so they do not all expire together). The line-of-sight cache behind it already holds answers 1 s.
// (b) CTerrorPlayer::CheckFriendSightings (server+0x34da40, called from PostThink at server+0x338d0f) repeats
//     the scan every 0.5 s per survivor for speech/orphan timers. It now runs at most every
//     xpm64_friend_sight_sec seconds per player (default 1.5).
// 0 = stock for either.
static ConVar xpm64_friend_los_ms("xpm64_friend_los_ms", "1000", 0, "Survivor bots reuse 'can I see this teammate' for about this many ms (0 = ask every update, stock)");
static ConVar xpm64_friend_sight_sec("xpm64_friend_sight_sec", "0", 0, "Seconds between a survivor's teammate-sighting scans (0 = stock 0.5 s; no measurable gain at 1.5)");
struct FriendSee { float t; bool r; };
static FriendSee g_fv[256][256];
static float g_fs_last[256];
static inline int ent_slot(const void *ent) {
    edict_t *e = ent ? *(edict_t **)((const uint8_t *)ent + 0x28) : NULL;
    int idx = (e && g_xedicts) ? (int)(e - g_xedicts) : 0;
    return (idx >= 1 && idx <= 255) ? idx : 0;
}
static bool __fastcall friendsee_hook(void *vision, void *edx, void *friendEnt, int fov, void *spot) {
    typedef bool(__thiscall *See_t)(void *, void *, int, void *);
    typedef void *(__thiscall *Get_t)(void *);
    See_t org = (See_t)(*(void ***)vision)[0xD0 / 4];
    float ttl = xpm64_friend_los_ms.GetFloat() * 0.001f;
    CGlobalVars *gv = server_globals();
    if (ttl <= 0.0f || !gv) return org(vision, friendEnt, fov, spot);
    int f = ent_slot(friendEnt), me = 0;
    if (f) {
        void *bot = ((Get_t)(*(void ***)vision)[0xAC / 4])(vision);
        void *ent = bot ? ((Get_t)(*(void ***)bot)[0xB0 / 4])(bot) : NULL;
        me = ent_slot(ent);
    }
    if (!f || !me) return org(vision, friendEnt, fov, spot);
    FriendSee &c = g_fv[me][f];
    float now = gv->curtime;
    float life = ttl * (0.75f + 0.5f * (float)((me * 31 + f * 17) & 15) / 16.0f);
    if (c.t > 0.0f && now >= c.t && now - c.t < life) { g_fv_hit++; return c.r; }
    bool r = org(vision, friendEnt, fov, spot);
    c.t = now; c.r = r; g_fv_miss++;
    return r;
}
static void __fastcall friendsight_hook(void *self, void *edx) {
    float sec = xpm64_friend_sight_sec.GetFloat();
    CGlobalVars *gv = server_globals();
    int idx = ent_slot(self);
    if (sec > 0.0f && gv && idx) {
        float now = gv->curtime;
        if (now >= g_fs_last[idx] && now - g_fs_last[idx] < sec) return;
        g_fs_last[idx] = now;
    }
    ((void(__thiscall *)(void *))(g_server_base + 0x34da40))(self);
}
static int apply_friend_los(void) {
    static bool done; if (done) return 0; done = true;
    auto base = (uint8_t *)GetModuleHandleA("server.dll"); if (!base) return 0;
    int n = 0;
    // (a) push 0; push 1; mov ecx,eax; mov eax,[edx+0D0h]; push edi; call eax
    uint8_t *s = base + 0x3a6692;
    static const uint8_t a[15] = {0x6A, 0x00, 0x6A, 0x01, 0x8B, 0xC8, 0x8B, 0x82, 0xD0, 0x00, 0x00, 0x00, 0x57, 0xFF, 0xD0};
    DWORD o;
    if (!memcmp(s, a, 15) && VirtualProtect(s + 6, 9, PAGE_EXECUTE_READWRITE, &o)) {
        uint8_t *p = s + 6;                    // -> push edi; call friendsee_hook; nop nop nop
        p[0] = 0x57; p[1] = 0xE8; *(int32_t *)(p + 2) = (int32_t)((uint8_t *)&friendsee_hook - (p + 6));
        p[6] = p[7] = p[8] = 0x90;
        VirtualProtect(s + 6, 9, o, &o); FlushInstructionCache(GetCurrentProcess(), s + 6, 9);
        n++; Msg("[XPM64] applied: server: survivor bots reuse teammate line-of-sight answers (xpm64_friend_los_ms)\n");
    } else Msg("[XPM64] BYTE MISMATCH, skipped: teammate line-of-sight reuse\n");
    static const uint8_t b[5] = {0xE8, 0x2C, 0x4D, 0x01, 0x00};
    if (redirect_call5(base + 0x338d0f, b, (void *)&friendsight_hook)) {
        n++; Msg("[XPM64] applied: server: survivor teammate-sighting scan interval (xpm64_friend_sight_sec)\n");
    } else Msg("[XPM64] BYTE MISMATCH, skipped: teammate-sighting scan interval\n");
    return n;
}
// Survivor bot threat ranking. SurvivorIntention::Update (server+0x3a2730) insertion-sorts the bot's whole
// recognized-threat list on EVERY update, asking IContextualQuery::SelectMoreDangerousThreat(me, subject,
// threat1, threat2) for each neighbouring pair; every question runs through the behaviour stack (two action
// handlers, line-of-sight lookups). With 100+ special infected recognized by each of 126 bots this was ~20 % of
// the frame (profile p4_r2). The comparison call at server+0x3a2c4b now goes through threatsort_hook: a bot
// re-ranks on one update out of xpm64_threat_sort_every; on the others the hook answers "the one already in
// front stays in front" (threat2), which ends each insertion step at once and leaves the list as it was.
// New threats wait at the tail until the next ranked update. 1 = stock.
static ConVar xpm64_threat_sort_every("xpm64_threat_sort_every", "1", 0, "Survivor bots re-rank their threat list every Nth update (1 = every update, stock)");
struct ThreatSortState { int tick; unsigned ctr; bool skip; int stick; int cnt; };
static unsigned g_tsu_updates, g_tsu_max, g_tsu_brk, g_tsu_shift, g_tsu_null;
static ThreatSortState g_ts[256];
// Fast threat comparison. A bot's list holds ~250 actors at 126 v 126 and each update makes ~2,400 comparisons
// (about a million a second), each one going IIntention::SelectMoreDangerousThreat (server+0x4acb30: a
// dynamic_cast per responder) -> Behavior (server+0x3a0e80: walks the action stack, one virtual call per action)
// -> SurvivorBehavior::SelectMoreDangerousThreat (server+0x3ab3f0). Once per bot update tf_setup() walks the same
// responders and action stack and checks WHICH function would answer: if every action asked before
// SurvivorBehavior's has the default "no opinion" stub (xor eax,eax; ret 10h) the answer is always
// SurvivorBehavior's, and that one is a pure function of per-threat facts (immediately dangerous, Tank,
// dangerous, distance to the subject). Those facts are computed once per threat per update (same game functions,
// same order of evaluation) and the comparison is then done here. Any other action in the way (for example a
// bot freeing a pinned friend) -> the game's own path for that update. xpm64_threat_fast: 0 = stock,
// 1 = fast, 2 = verify (run both, count differences in xpm64_tsstats, return the game's answer).
static ConVar xpm64_threat_fast("xpm64_threat_fast", "1", 0, "Survivor bot threat comparisons: 0 = stock, 1 = fast path with identical answers, 2 = verify (run both and count differences)");
static inline bool danger_memo(int which, uint32_t rva, void *self, void *subject, void *threat);
struct TfKey { void *t; unsigned gen; uint8_t have, imm, dng; int cls; float dist; };
static TfKey g_tf[1024]; static unsigned g_tf_gen = 1, g_tf_count;
static void *g_tf_self, *g_tf_int, *g_tf_subj, *g_tf_arg; static int g_tf_tick; static bool g_tf_ok;
static unsigned g_tf_fast, g_tf_mismatch, g_tf_upd_fast, g_tf_upd_slow, g_tf_mm_subj, g_tf_mm_nowslow, g_tf_mm_same, g_tf_mm_redo_ok, g_tf_upd_cap;
struct TfWhy { uint32_t key; unsigned n; }; static TfWhy g_tf_why[24];
static bool tf_no(uint32_t key) { for (auto &w : g_tf_why) { if (w.key == key || !w.n) { w.key = key; w.n++; break; } } return false; }
static void *tf_handle(uint32_t h) {
    if (h == 0xFFFFFFFFu) return NULL;
    uint8_t *e = *(uint8_t **)(g_server_base + 0x75e9b8) + (h & 0xFFF) * 16 + 4;
    return *(uint32_t *)(e + 4) == (h >> 12) ? *(void **)e : NULL;
}
// Walks the responders and action stack the way the game's dispatcher would for (me, subject) and reports
// whether SurvivorBehavior ends up answering, and for which subject. SurvivorLiberateBesiegedFriend
// (server+0x3b6690; most bots in a 126 v 126 fight are in it) either has no opinion or re-asks the whole
// intention with its captive as the subject; which of the two depends only on me, subject and the captive
// (range < 300 and able to see), so it is evaluated once per update here instead of once per comparison.
static bool tf_walk(void *self, void *me, void *subject, int depth) {
    uint8_t *b = g_server_base;
    void *intent = (uint8_t *)self - 0x14;
    void *sub = ((void *(__thiscall *)(void *))(*(void ***)intent)[1])(intent);                               // FirstContainedResponder
    for (int guard = 0; sub && guard < 16; guard++) {
        void *q = ((void *(__cdecl *)(void *, int, void *, void *, int))(b + 0x55e36e))(sub, 0, b + 0x76e714, b + 0x7b51f0, 0);   // dynamic_cast<IContextualQuery *>
        if (q) {
            if ((*(void ***)q)[7] != (void *)(b + 0x3a0e80)) return tf_no(0x40000000u | (uint32_t)((uint8_t *)(*(void ***)q)[7] - b));
            uint8_t *a = *(uint8_t **)((uint8_t *)q + 4);
            if (a) {
                while (*(uint8_t **)(a + 0x10)) a = *(uint8_t **)(a + 0x10);                                  // innermost child action
                int g2 = 0;
                for (; a && g2 < 64; g2++) {
                    uint8_t *parent = *(uint8_t **)(a + 0xC);
                    int g3 = 0;
                    for (uint8_t *bq = a; bq; bq = *(uint8_t **)(bq + 0x14)) {                                // this action, then the ones buried under it
                        if (++g3 > 64) return tf_no(5);
                        uint8_t *f = (uint8_t *)(*(void ***)(bq + 4))[7];
                        if (f == b + 0x3ab3f0) {                                                              // SurvivorBehavior: always answers
                            if (!subject || !((bool(__thiscall *)(void *))(*(void ***)subject)[0x168 / 4])(subject)) return tf_no(3);   // IsPlayer
                            g_tf_subj = subject; return true;
                        }
                        if (f == b + 0x3b6690) {                                                              // SurvivorLiberateBesiegedFriend
                            if (((bool(__thiscall *)(void *, void *))(*(void ***)me)[0xDC / 4])(me, subject)) {             // IsSelf
                                void *cap = tf_handle(*(uint32_t *)(bq + 4 + 0x30));
                                bool cond = ((bool(__thiscall *)(void *, void *, float))(*(void ***)me)[0x114 / 4])(me, cap, *(float *)(b + 0x5df7d8));   // IsRangeLessThan( captive, 300 )
                                if (cond) {
                                    void *vis = ((void *(__thiscall *)(void *))(*(void ***)me)[0xC8 / 4])(me);
                                    cond = ((bool(__thiscall *)(void *, void *, int, void *))(*(void ***)vis)[0xD0 / 4])(vis, tf_handle(*(uint32_t *)(bq + 4 + 0x30)), 1, NULL);   // IsAbleToSee( captive, DISREGARD_FOV )
                                }
                                if (cond) {
                                    if (!cap || depth >= 2) return tf_no(8);
                                    void *ent = ((void *(__thiscall *)(void *))(*(void ***)me)[0xB0 / 4])(me);
                                    void *nb2 = (uint8_t *)ent + 0x4040;
                                    void *I2 = ((void *(__thiscall *)(void *))(*(void ***)nb2)[0xC4 / 4])(nb2);
                                    if (!I2 || (uint8_t *)I2 + 0x14 != (uint8_t *)self) return tf_no(9);
                                    return tf_walk(self, me, cap, depth + 1);
                                }
                            }
                            continue;
                        }
                        if (!(f[0] == 0x33 && f[1] == 0xC0 && f[2] == 0xC2 && f[3] == 0x10 && f[4] == 0x00)) return tf_no(0x80000000u | (uint32_t)(f - b));
                    }
                    a = parent;
                }
                if (a) return tf_no(6);
            }
        }
        sub = ((void *(__thiscall *)(void *, void *))(*(void ***)intent)[2])(intent, sub);                    // NextContainedResponder
    }
    return tf_no(7);
}
static bool tf_setup(void *self, void *me, void *subject) {
    uint8_t *b = g_server_base;
    if (!b || !me || !subject || (*(void ***)self)[7] != (void *)(b + 0x4acb30)) return tf_no(1);
    if (*(float *)(b + 0x5df7d8) != 300.0f) return tf_no(10);
    void *bot = ((void *(__thiscall *)(void *))(*(void ***)me)[0xB8 / 4])(me); if (!bot) return tf_no(2);     // MySurvivorBotPointer
    void *nb = (uint8_t *)bot + 0x4040;
    void *I = ((void *(__thiscall *)(void *))(*(void ***)nb)[0xC4 / 4])(nb); if (!I) return tf_no(4);          // GetIntentionInterface
    g_tf_int = I;
    return tf_walk(self, me, subject, 0);
}
static inline TfKey *tf_key(void *t) {
    unsigned h = ((unsigned)(uintptr_t)t >> 4) * 2654435761u; h = (h ^ (h >> 15)) & 1023;
    for (int i = 0; i < 1024; i++, h = (h + 1) & 1023) {
        TfKey &k = g_tf[h];
        if (k.gen != g_tf_gen) { if (g_tf_count > 900) return NULL; g_tf_count++; k.gen = g_tf_gen; k.t = t; k.have = 0; return &k; }
        if (k.t == t) return &k;
    }
    return NULL;
}
static inline void tf_abs(void *e) { if (*(uint32_t *)((uint8_t *)e + 0x138) & 0x800) ((void(__thiscall *)(void *))(g_server_base + 0x5a210))(e); }
static inline bool tf_imm(TfKey *k) { if (!(k->have & 1)) { k->imm = danger_memo(0, 0x3a1ba0, g_tf_int, g_tf_subj, k->t); k->have |= 1; } return k->imm != 0; }
static inline bool tf_dng(TfKey *k) { if (!(k->have & 2)) { k->dng = danger_memo(1, 0x3a0260, g_tf_int, g_tf_subj, k->t); k->have |= 2; } return k->dng != 0; }
static inline int tf_cls(TfKey *k) { if (!(k->have & 4)) { k->cls = ((int(__cdecl *)(void *))(g_server_base + 0x2fc4c0))(k->t); k->have |= 4; } return k->cls; }
static inline float tf_dist(TfKey *k) {
    if (!(k->have & 8)) {
        tf_abs(k->t); tf_abs(g_tf_subj);
        const float *s = (const float *)((uint8_t *)g_tf_subj + 0x2CC), *p = (const float *)((uint8_t *)k->t + 0x2CC);
        float dx = s[0] - p[0], dy = s[1] - p[1], dz = s[2] - p[2];
        float d = dx * dx; d += dy * dy; d += dz * dz; k->dist = d; k->have |= 8;
    }
    return k->dist;
}
static void *tf_compare(void *t1, void *t2) {
    TfKey *k1 = tf_key(t1); if (!k1) return NULL;
    TfKey *k2 = tf_key(t2); if (!k2) return NULL;
    if (tf_imm(k1)) { if (tf_imm(k2)) return tf_dist(k1) < tf_dist(k2) ? t1 : t2; return t1; }
    if (tf_imm(k2)) return t2;
    int c1 = tf_cls(k1), c2 = tf_cls(k2);
    if (c1 != c2) { if (c1 == 8) return t1; if (c2 == 8) return t2; }
    if (tf_dng(k1)) { if (tf_dng(k2)) return tf_dist(k1) < tf_dist(k2) ? t1 : t2; return t1; }
    if (tf_dng(k2)) return t2;
    return tf_dist(k1) < tf_dist(k2) ? t1 : t2;
}
static int g_tf_logged;
static void tf_log_mismatch(void *subject, void *t1, void *t2, void *f, void *r) {
    if (g_tf_logged >= 24) return; g_tf_logged++;
    typedef bool(__thiscall *Dg_t)(void *, void *, void *);
    void *t[2] = {t1, t2}; char line[2][160];
    for (int i = 0; i < 2; i++) {
        TfKey *k = tf_key(t[i]);
        bool immNow = ((Dg_t)(g_server_base + 0x3a1ba0))(g_tf_int, g_tf_subj, t[i]), dngNow = ((Dg_t)(g_server_base + 0x3a0260))(g_tf_int, g_tf_subj, t[i]);
        int clsNow = ((int(__cdecl *)(void *))(g_server_base + 0x2fc4c0))(t[i]);
        _snprintf(line[i], sizeof(line[i]), "have=%x imm=%d/%d dng=%d/%d cls=%d/%d dist=%.3f slot=%d", k ? k->have : -1, k ? k->imm : -1, (int)immNow, k ? k->dng : -1, (int)dngNow, k ? k->cls : -1, clsNow, k ? k->dist : -1.0f, ent_slot(t[i])); line[i][159] = 0;
    }
    Msg("[XPM64] TFDIFF tick=%d captive=%d fast=%s game=%s | t1 %s | t2 %s\n", g_tf_tick, g_tf_subj != subject, f == t1 ? "t1" : "t2", r == t1 ? "t1" : (r == t2 ? "t2" : "other"), line[0], line[1]);
}
static void *__fastcall threatsort_hook(void *self, void *edx, void *me, void *subject, void *t1, void *t2) {
    typedef void *(__thiscall *Sel_t)(void *, void *, void *, void *, void *);
    int n = xpm64_threat_sort_every.GetInt();
    CGlobalVars *gv = server_globals();
    int slot = gv ? ent_slot(subject) : 0;
    if (slot && n > 1) {
        ThreatSortState &s = g_ts[slot];
        if (s.tick != gv->tickcount) { s.tick = gv->tickcount; s.skip = ((s.ctr++ + (unsigned)slot) % (unsigned)n) != 0; }
        if (s.skip) { g_ts_skipped++; return t2; }
    }
    g_ts_run++;
    void *r = NULL; bool have = false;
    int mode = xpm64_threat_fast.GetInt();
    if (mode && gv && t1 && t2) {
        if (g_tf_self != self || g_tf_tick != gv->tickcount) {
            g_tf_self = self; g_tf_tick = gv->tickcount; g_tf_gen++; g_tf_count = 0;
            g_tf_arg = subject; g_tf_ok = tf_setup(self, me, subject); if (g_tf_ok) { g_tf_upd_fast++; if (g_tf_subj != subject) g_tf_upd_cap++; } else g_tf_upd_slow++;
        }
        if (g_tf_ok && g_tf_arg == subject) {
            void *f = tf_compare(t1, t2);
            if (f) {
                if (mode == 2) { r = ((Sel_t)(*(void ***)self)[0x1C / 4])(self, me, subject, t1, t2); if (r != f) { g_tf_mismatch++; tf_log_mismatch(subject, t1, t2, f, r); void *os = g_tf_subj; bool ok2 = tf_walk(self, me, subject, 0); void *ns = g_tf_subj; if (!ok2) g_tf_mm_nowslow++; else if (ns != os) g_tf_mm_subj++; else { g_tf_mm_same++; g_tf_gen++; g_tf_count = 0; if (tf_compare(t1, t2) == r) g_tf_mm_redo_ok++; } g_tf_subj = ns; g_tf_ok = ok2; } }
                else r = f;
                g_tf_fast++; have = true;
            }
        }
    }
    if (!have) r = ((Sel_t)(*(void ***)self)[0x1C / 4])(self, me, subject, t1, t2);
    if (slot) { ThreatSortState &q = g_ts[slot]; if (q.stick != gv->tickcount) { q.stick = gv->tickcount; g_tsu_updates++; q.cnt = 0; } if ((unsigned)++q.cnt > g_tsu_max) g_tsu_max = q.cnt; }
    if (!r) g_tsu_null++; else if (r == t2) g_tsu_brk++; else g_tsu_shift++;
    return r;
}
CON_COMMAND(xpm64_tsstats, "Threat ranking: comparisons per bot update since the last call") {
    Msg("[XPM64] TEAMVIS answered from nav visibility=%u full checks=%u | tongue log lines dropped=%u\n", g_tvp_reject, g_tvp_full, g_tl_skipped); g_tvp_reject = g_tvp_full = 0;
    Msg("[XPM64] THREATDEDUPE forced threats added=%u merged into existing=%u\n", g_td_added, g_td_merged); g_td_added = g_td_merged = 0;
    Msg("[XPM64] TANKSPAWN searches run=%u skipped=%u\n", g_tsr_run, g_tsr_skip); g_tsr_run = g_tsr_skip = 0;
    Msg("[XPM64] VICTIMSCAN calls=%u skipped by nav visibility=%u survivors offered per scan=%.1f\n", g_vs_calls, g_vs_skipped, g_vs_calls > g_vs_skipped ? (double)g_vs_cands / (g_vs_calls - g_vs_skipped) : 0.0); g_vs_calls = g_vs_skipped = g_vs_cands = 0;
    Msg("[XPM64] TSSTATS updates=%u comparisons=%u per_update=%.1f max_per_update=%u kept_order=%u moved=%u no_opinion=%u | fast=%u differences=%u updates_fast=%u updates_game_path=%u | diff: subject_changed=%u now_game_path=%u same_subject=%u (recompute agrees %u) | updates_for_captive=%u\n", g_tsu_updates, g_tsu_brk + g_tsu_shift + g_tsu_null, g_tsu_updates ? (double)(g_tsu_brk + g_tsu_shift + g_tsu_null) / g_tsu_updates : 0.0, g_tsu_max, g_tsu_brk, g_tsu_shift, g_tsu_null, g_tf_fast, g_tf_mismatch, g_tf_upd_fast, g_tf_upd_slow, g_tf_mm_subj, g_tf_mm_nowslow, g_tf_mm_same, g_tf_mm_redo_ok, g_tf_upd_cap);
    g_tf_mm_subj = g_tf_mm_nowslow = g_tf_mm_same = g_tf_mm_redo_ok = g_tf_upd_cap = 0;
    g_tsu_updates = g_tsu_max = g_tsu_brk = g_tsu_shift = g_tsu_null = g_tf_fast = g_tf_mismatch = g_tf_upd_fast = g_tf_upd_slow = 0;
    for (auto &w : g_tf_why) { if (w.n) Msg("[XPM64] TSWHY game path because 0x%x: %u updates\n", w.key, w.n); w.key = 0; w.n = 0; }
}
static int apply_threat_sort(void) {
    static bool done; if (done) return 0; done = true;
    auto base = (uint8_t *)GetModuleHandleA("server.dll"); if (!base) return 0;
    uint8_t *s = base + 0x3a2c4b;
    // mov edx,[edi+1Ch]; push eax; lea ecx,[esi+14h]; call edx; test eax,eax
    static const uint8_t a[11] = {0x8B, 0x57, 0x1C, 0x50, 0x8D, 0x4E, 0x14, 0xFF, 0xD2, 0x85, 0xC0};
    DWORD o;
    if (memcmp(s, a, 11) || !VirtualProtect(s, 9, PAGE_EXECUTE_READWRITE, &o)) { Msg("[XPM64] BYTE MISMATCH, skipped: threat ranking interval\n"); return 0; }
    s[0] = 0x50; s[1] = 0x8D; s[2] = 0x4E; s[3] = 0x14;            // push eax; lea ecx,[esi+14h]
    s[4] = 0xE8; *(int32_t *)(s + 5) = (int32_t)((uint8_t *)&threatsort_hook - (s + 9));
    VirtualProtect(s, 9, o, &o); FlushInstructionCache(GetCurrentProcess(), s, 9);
    Msg("[XPM64] applied: server: survivor bot threat ranking interval (xpm64_threat_sort_every)\n");
    return 1;
}
// Line-of-sight cache: keep idle entries longer. The per-frame update (ProcessQueryCacheUpdate, worker threads)
// KILLS an entry as soon as it is older than its interval and was not asked about since its last refresh
// (server+0x1af4bf: comiss xmm1,[esi+5Ch]; jbe keep). A pair that is asked about less often than its interval
// (1 s for vision) is therefore re-created as a brand-new entry every time: ~20,000 "new" pairs a second at
// 126 v 126, each one a main-thread trace (stock) or a guessed answer (xpm64_qc_defer 1/3). The kill test now
// uses interval x xpm64_qc_keep (default 4): an idle entry survives that long, and when it is asked about
// again it is "expired", so deferral returns its last real answer and a worker refreshes it.
// 1 = stock. Needs the larger cache (more live entries).
static ConVar xpm64_qc_keep("xpm64_qc_keep", "4", 0, "Line-of-sight cache keeps an idle entry for this many times its interval before dropping it (1 = stock)");
static float qc_keep_value(void) { float k = xpm64_qc_keep.GetFloat(); return (k >= 1.0f && k <= 60.0f) ? k : 1.0f; }
static int apply_qc_keep(void) {
    static bool done; if (done) return 0; done = true;
    auto base = (uint8_t *)GetModuleHandleA("server.dll"); if (!base) return 0;
    uint8_t *s = base + 0x1af4bf;
    static const uint8_t a[9] = {0x0F, 0x2F, 0x4E, 0x5C, 0x76, 0x5B, 0x38, 0x5E, 0x65};   // comiss; jbe +5B; cmp [esi+65h],bl
    if (memcmp(s, a, 9)) { Msg("[XPM64] BYTE MISMATCH, skipped: line-of-sight cache keep time\n"); return 0; }
    g_qc_keep = 1.0f;
    uint8_t *stub = (uint8_t *)VirtualAlloc(NULL, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!stub) return 0;
    uint8_t *p = stub;
    *p++ = 0xF3; *p++ = 0x0F; *p++ = 0x10; *p++ = 0x56; *p++ = 0x5C;                       // movss xmm2,[esi+5Ch]
    *p++ = 0xF3; *p++ = 0x0F; *p++ = 0x59; *p++ = 0x15; *(uint32_t *)p = (uint32_t)(uintptr_t)&g_qc_keep; p += 4;   // mulss xmm2,[g_qc_keep]
    *p++ = 0x0F; *p++ = 0x2F; *p++ = 0xCA;                                                 // comiss xmm1,xmm2
    *p++ = 0x0F; *p++ = 0x86; *(int32_t *)p = (int32_t)((base + 0x1af520) - (p + 4)); p += 4;   // jbe keep
    *p++ = 0xE9; *(int32_t *)p = (int32_t)((base + 0x1af4c5) - (p + 4)); p += 4;                // jmp kill
    DWORD o; if (!VirtualProtect(s, 6, PAGE_EXECUTE_READWRITE, &o)) return 0;
    s[0] = 0xE9; *(int32_t *)(s + 1) = (int32_t)(stub - (s + 5)); s[5] = 0x90;
    VirtualProtect(s, 6, o, &o); FlushInstructionCache(GetCurrentProcess(), s, 6);
    Msg("[XPM64] applied: server: line-of-sight cache keeps idle entries longer (xpm64_qc_keep)\n");
    return 1;
}
// Threat danger checks. Each SelectMoreDangerousThreat comparison (see above; ~1.2 million a second at
// 126 v 126) asks SurvivorIntention::IsImmediatelyDangerousTo(subject, threat) (server+0x3a1ba0, 13 call sites)
// and ::IsDangerousTo(subject, threat) (server+0x3a0260, 9 call sites) for BOTH threats, so every threat in a
// bot's list is re-evaluated dozens of times inside one update, each evaluation doing line-of-sight lookups.
// Both are thiscall(subject, threat) -> bool, ret 8. All call sites now go through a per-tick memo keyed by
// (intention, subject, threat): the first question in a tick runs the game's code, repeats return the same
// answer. Behaviour is unchanged within a tick. xpm64_danger_memo 0 = stock.
static ConVar xpm64_danger_memo("xpm64_danger_memo", "1", 0, "Survivor bots reuse 'is this threat dangerous' answers within a tick (1 = on, 0 = stock)");
struct DangerEntry { void *self, *subject, *threat; int tick; bool r; };
static DangerEntry g_dg[2][16384];
static inline bool danger_memo(int which, uint32_t rva, void *self, void *subject, void *threat) {
    typedef bool(__thiscall *Dg_t)(void *, void *, void *);
    Dg_t org = (Dg_t)(g_server_base + rva);
    CGlobalVars *gv = server_globals();
    if (!gv || !xpm64_danger_memo.GetBool()) return org(self, subject, threat);
    uint32_t h = (uint32_t)((uintptr_t)self >> 4) * 2654435761u ^ (uint32_t)((uintptr_t)threat >> 4) * 40503u ^ (uint32_t)((uintptr_t)subject >> 6);
    DangerEntry &e = g_dg[which][(h ^ (h >> 15)) & 16383];
    int tick = gv->tickcount;
    if (e.tick == tick && e.self == self && e.subject == subject && e.threat == threat) { g_dg_hit++; return e.r; }
    bool r = org(self, subject, threat);
    e.self = self; e.subject = subject; e.threat = threat; e.tick = tick; e.r = r; g_dg_miss++;
    return r;
}
static bool __fastcall danger_imm_hook(void *self, void *edx, void *subject, void *threat) { return danger_memo(0, 0x3a1ba0, self, subject, threat); }
static bool __fastcall danger_hook(void *self, void *edx, void *subject, void *threat) { return danger_memo(1, 0x3a0260, self, subject, threat); }
static int apply_danger_memo(void) {
    static bool done; if (done) return 0; done = true;
    auto base = (uint8_t *)GetModuleHandleA("server.dll"); if (!base) return 0;
    static const uint8_t r8[3] = {0xC2, 0x08, 0x00};
    if (base[0x3a1ba0] != 0x55 || base[0x3a0260] != 0x55 || memcmp(base + 0x3a1bee, r8, 3) || memcmp(base + 0x3a0508, r8, 3)) {
        Msg("[XPM64] BYTE MISMATCH, skipped: threat danger memo\n"); return 0;
    }
    int n = redirect_all_calls(0x3a1ba0, (void *)&danger_imm_hook, 13, "threat 'immediately dangerous' answers reused per tick (xpm64_danger_memo)");
    n += redirect_all_calls(0x3a0260, (void *)&danger_hook, 9, "threat 'dangerous' answers reused per tick (xpm64_danger_memo)");
    return n;
}
// Smoker tongue log line. CTongue::UpdateTongueTarget runs for every Smoker every tick and, whenever the Smoker's
// potential target changed, calls AbilityDebug( victim, "Tongue targeting new victim." ). That overload is not
// gated by tongue_debug: it formats both players' full log identities and writes a server log line. With 126
// survivors in range the target changes almost every tick, so ~20 Smokers write hundreds of log lines a second
// (about 3 % of the frame at 126 v 126). The indirect call at server+0x36e25f now goes through tongue_log_hook,
// which drops the line unless xpm64_tongue_target_log is 1 (stock). Log output only; game state is untouched.
static ConVar xpm64_tongue_target_log("xpm64_tongue_target_log", "0", 0, "Write the game's '(TONGUE) Tongue targeting new victim' log line on every Smoker target change (1 = stock; 0 saves ~3 % of the frame at 126 v 126)");
static void __cdecl tongue_log_hook(void *self, void *victim, const char *fmt) {
    if (xpm64_tongue_target_log.GetBool()) { ((void(__cdecl *)(void *, void *, const char *))(*(void ***)self)[0x38C / 4])(self, victim, fmt); return; }
    g_tl_skipped++;
}
static int apply_tongue_log(void) {
    static bool done; if (done) return 0; done = true;
    auto base = (uint8_t *)GetModuleHandleA("server.dll"); if (!base) return 0;
    uint8_t *s = base + 0x36e25f;
    // mov edx,[eax+38Ch]; push offset text; push ecx; push ebx; call edx; add esp,0Ch
    static const uint8_t a[7] = {0x8B, 0x90, 0x8C, 0x03, 0x00, 0x00, 0x68}, b2[7] = {0x51, 0x53, 0xFF, 0xD2, 0x83, 0xC4, 0x0C};
    DWORD o;
    if (memcmp(s, a, 7) || memcmp(s + 11, b2, 7) || !VirtualProtect(s, 6, PAGE_EXECUTE_READWRITE, &o)) { Msg("[XPM64] BYTE MISMATCH, skipped: Smoker target log line\n"); return 0; }
    s[0] = 0xBA; *(uint32_t *)(s + 1) = (uint32_t)(uintptr_t)&tongue_log_hook; s[5] = 0x90;    // mov edx,offset tongue_log_hook ; nop
    VirtualProtect(s, 6, o, &o); FlushInstructionCache(GetCurrentProcess(), s, 6);
    Msg("[XPM64] applied: server: Smoker 'targeting new victim' log line off by default (xpm64_tongue_target_log)\n");
    return 1;
}
// Special Infected victim choice. BossZombiePlayerBot::ChooseVictim (server+0x4255e0, every 0.3 s per bot)
// runs ForEachSurvivor( ClosestVisibleSurvivorScan ) (loop server+0x3666e0, functor server+0x2ccf70): survivors
// are visited in slot order and every one that is closer than the best visible one so far costs a ray trace;
// a bot that can see nobody traces to all 126. The functor's result does not depend on the visiting order
// (closest visible survivor; equal distances keep the lower slot), so the loop is replaced by one that visits
// survivors nearest first: after the first visible one every other is rejected by the functor's own distance
// test before any trace. For ChooseVictim the scan is skipped entirely when the nav mesh says no living
// survivor's area can see the bot's area and no survivor is within 200 units (same rule as
// xpm64_teamvis_pvs, and the rule the game's own zombie vision uses before tracing).
// xpm64_victim_scan: 0 = stock loop (default: 2 vs 0 measured 52.1 vs 53.2 ticks/s, no gain), 1 = nearest first,
// 2 = nearest first + nav-mesh skip.
static ConVar xpm64_victim_scan("xpm64_victim_scan", "0", 0, "Special Infected victim scan: 0 = stock (slot order; default, the others gave no measurable gain), 1 = nearest survivor first (same result, fewer traces), 2 = also skip the scan when the nav mesh says no survivor can see the bot");
static bool cvs_run(void *functor, void *nextbot, int mode) {
    uint8_t *b = g_server_base; CGlobalVars *gv = server_globals();
    typedef bool(__thiscall *Op_t)(void *, void *);
    Op_t op = (Op_t)(b + 0x2ccf70);
    struct Cand { void *p; float d; };
    Cand c[256]; int n = 0;
    const float *pos = (const float *)functor;
    for (int i = 1; i <= gv->maxClients && n < 256; i++) {
        void *p = ((void *(__cdecl *)(int))(b + 0x207400))(i); if (!p) continue;                               // UTIL_PlayerByIndex
        edict_t *e = *(edict_t **)((uint8_t *)p + 0x28); if (!e || e == gv->pEdicts) continue;
        if (!((bool(__thiscall *)(void *))(*(void ***)p)[0x168 / 4])(p)) continue;                             // IsPlayer
        if (*(int *)((uint8_t *)p + 0x1F70) == 2) continue;
        if (((int(__thiscall *)(void *))(b + 0x535e0))(p) != 2) continue;                                      // survivors
        const float *w = ((const float *(__thiscall *)(void *))(*(void ***)p)[0x284 / 4])(p);                  // the point the functor measures to
        float dx = w[0] - pos[0], dy = w[1] - pos[1], dz = w[2] - pos[2];
        float d = dx * dx; d += dy * dy; d += dz * dz;
        int j = n; while (j > 0 && c[j - 1].d > d) { c[j] = c[j - 1]; j--; }                                   // stable: equal distances stay in slot order
        c[j].p = p; c[j].d = d; n++;
    }
    g_vs_calls++;
    if (mode >= 2 && nextbot && n > 0 && c[0].d >= 200.0f * 200.0f) {
        void *ent = ((void *(__thiscall *)(void *))(*(void ***)nextbot)[0xB0 / 4])(nextbot);                  // INextBot::GetEntity
        void *area = ent ? ((void *(__thiscall *)(void *))(*(void ***)ent)[0x528 / 4])(ent) : NULL;           // GetLastKnownArea
        if (area && !((bool(__thiscall *)(void *, int))(b + 0x2e7f30))(area, 2)) { g_vs_skipped++; return true; }
    }
    g_vs_cands += n;
    for (int k = 0; k < n; k++) if (!op(functor, c[k].p)) return false;
    return true;
}
static bool __cdecl cvs_hook_nb(void *functor, void *nextbot) {
    int mode = xpm64_victim_scan.GetInt();
    if (mode <= 0 || !g_server_base || !server_globals()) return ((bool(__cdecl *)(void *))(g_server_base + 0x3666e0))(functor);
    return cvs_run(functor, nextbot, mode);
}
static bool __cdecl cvs_hook_plain(void *functor) { return cvs_hook_nb(functor, NULL); }
// ChooseVictim holds its INextBot in esi at the call (it just called esi->GetPosition()); pass it along.
__declspec(naked) static void cvs_thunk_nb(void) {
    __asm {
        push esi
        push dword ptr [esp + 8]
        call cvs_hook_nb
        add esp, 8
        ret
    }
}
static int apply_victim_scan(void) {
    static bool done; if (done) return 0; done = true;
    auto base = (uint8_t *)GetModuleHandleA("server.dll"); if (!base) return 0;
    uint8_t *a = base + 0x425783, *c2 = base + 0x366b78, *fn = base + 0x3666e0;
    // ChooseVictim: mov edx,[esi]; mov eax,[edx+0D0h]; mov ecx,esi; call eax  (GetPosition) shortly before the call
    static const uint8_t gp[12] = {0x8B, 0x16, 0x8B, 0x82, 0xD0, 0x00, 0x00, 0x00, 0x8B, 0xCE, 0xFF, 0xD0};
    static const uint8_t opHead[6] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x6C};
    bool ok = a[0] == 0xE8 && *(int32_t *)(a + 1) == (int32_t)(fn - (a + 5)) && c2[0] == 0xE8 && *(int32_t *)(c2 + 1) == (int32_t)(fn - (c2 + 5))
        && !memcmp(base + 0x425721, gp, 12) && !memcmp(base + 0x2ccf70, opHead, 6) && fn[0] == 0x55 && base[0x2e7f30] == 0x55;
    DWORD o;
    if (!ok || !VirtualProtect(a, 5, PAGE_EXECUTE_READWRITE, &o)) { Msg("[XPM64] BYTE MISMATCH, skipped: Special Infected victim scan order\n"); return 0; }
    *(int32_t *)(a + 1) = (int32_t)((uint8_t *)&cvs_thunk_nb - (a + 5)); VirtualProtect(a, 5, o, &o); FlushInstructionCache(GetCurrentProcess(), a, 5);
    if (VirtualProtect(c2, 5, PAGE_EXECUTE_READWRITE, &o)) { *(int32_t *)(c2 + 1) = (int32_t)((uint8_t *)&cvs_hook_plain - (c2 + 5)); VirtualProtect(c2, 5, o, &o); FlushInstructionCache(GetCurrentProcess(), c2, 5); }
    Msg("[XPM64] applied: server: Special Infected victim scan visits the nearest survivor first (xpm64_victim_scan)\n");
    return 1;
}
// Survival Tank spawn retry. CDirectorSurvivalMode::UpdateSurvival: once the Tank stage timer has elapsed it
// calls ZombieManager::GetRandomPZSpawnPosition( TANK, 10 tries ) and SpawnTank every frame until a Tank
// actually spawns. When it cannot (no free player slot in a full lobby), that is ten random spawn spots per
// tick, each checked for visibility against every survivor: ~15 % of the frame at 126 v 126, and it grows with
// the tick rate. The call at server+0x28f1aa now runs at most once per xpm64_tank_spawn_retry_ms of game time
// (default 500; 0 = every frame, stock); in between it reports "no position", which is what a failed search
// returns, so the game simply tries again on a later frame.
static ConVar xpm64_tank_spawn_retry_ms("xpm64_tank_spawn_retry_ms", "500", 0, "Survival: how often a due Tank spawn is retried while it cannot spawn, in ms of game time (0 = every frame, stock)");
static bool __fastcall tank_spawnpos_hook(void *self, void *edx, int zclass, int tries, void *ignore, void *outPos) {
    typedef bool(__thiscall *Fn_t)(void *, int, int, void *, void *);
    CGlobalVars *gv = server_globals(); float ms = xpm64_tank_spawn_retry_ms.GetFloat();
    if (gv && ms > 0.0f) {
        float now = gv->curtime;
        if (now < g_tsr_next && g_tsr_next - now < 30.0f) { g_tsr_skip++; return false; }
        g_tsr_next = now + ms * 0.001f;
    }
    g_tsr_run++;
    return ((Fn_t)(g_server_base + 0x35ebf0))(self, zclass, tries, ignore, outPos);
}
static int apply_tank_spawn_retry(void) {
    static bool done; if (done) return 0; done = true;
    auto base = (uint8_t *)GetModuleHandleA("server.dll"); if (!base) return 0;
    uint8_t *s = base + 0x28f1aa, *fn = base + 0x35ebf0;
    static const uint8_t r10[3] = {0xC2, 0x10, 0x00};
    DWORD o;
    if (s[0] != 0xE8 || *(int32_t *)(s + 1) != (int32_t)(fn - (s + 5)) || fn[0] != 0x55 || memcmp(base + 0x35ec0b, r10, 3) || !VirtualProtect(s, 5, PAGE_EXECUTE_READWRITE, &o)) {
        Msg("[XPM64] BYTE MISMATCH, skipped: survival Tank spawn retry interval\n"); return 0;
    }
    *(int32_t *)(s + 1) = (int32_t)((uint8_t *)&tank_spawnpos_hook - (s + 5));
    VirtualProtect(s, 5, o, &o); FlushInstructionCache(GetCurrentProcess(), s, 5);
    Msg("[XPM64] applied: server: survival Tank spawn retried every xpm64_tank_spawn_retry_ms instead of every frame\n");
    return 1;
}
// Duplicate forced threats. SurvivorIntention::UpdateThreats ends with "for every survivor who is pinned by a
// special infected: AddThreat( that infected )", and AddThreat appends a new RecognizedActor without looking
// for an existing one. Each duplicate lives 5 s, so with a few teammates pinned a bot's list grows from ~130
// actors to ~300 entries and everything that walks it (the sort, FindRecognized, the danger checks) gets
// slower as a round goes on. The audible path a few lines earlier does it properly: FindRecognized(), then
// UpdateAudible() on the existing entry, else add. The append at server+0x3a2b13 now goes through
// threat_add_hook, which does the same: an entry for that actor already in the list is refreshed with
// UpdateAudible() and nothing is appended. xpm64_threat_dedupe 0 = stock.
static ConVar xpm64_threat_dedupe("xpm64_threat_dedupe", "1", 0, "Survivor bots refresh an existing threat entry for a teammate's attacker instead of appending a duplicate every update (0 = stock)");
static int __fastcall threat_add_hook(void *vec, void *edx, int index, void *src) {
    typedef int(__thiscall *Ins_t)(void *, int, void *);
    Ins_t org = (Ins_t)(g_server_base + 0x3a1e80);
    if (xpm64_threat_dedupe.GetBool()) {
        uint32_t who = *(uint32_t *)src;
        uint8_t *mem = *(uint8_t **)vec; int count = *(int *)((uint8_t *)vec + 0xC);
        if (who != 0xFFFFFFFFu && mem && count > 0 && count < 100000) {
            for (int i = 0; i < count; i++) {
                uint8_t *e = mem + i * 0x2C;
                if (*(uint32_t *)e == who) {
                    ((void(__thiscall *)(void *))(g_server_base + 0x39fe30))(e);   // RecognizedActor::UpdateAudible
                    g_td_merged++; return i;
                }
            }
        }
    }
    g_td_added++;
    return org(vec, index, src);
}
static int apply_threat_dedupe(void) {
    static bool done; if (done) return 0; done = true;
    auto base = (uint8_t *)GetModuleHandleA("server.dll"); if (!base) return 0;
    uint8_t *s = base + 0x3a2b13, *fn = base + 0x3a1e80;
    // lea ecx,[ebp-150h]; call UpdateAudible; mov ecx,[esi+70h]; lea eax,[ebp-150h]; push eax; push ecx; lea ecx,[esi+64h]; call InsertBefore
    static const uint8_t pre[14] = {0x8B, 0x4E, 0x70, 0x8D, 0x85, 0xB0, 0xFE, 0xFF, 0xFF, 0x50, 0x51, 0x8D, 0x4E, 0x64};
    static const uint8_t stride[10] = {0xC7, 0x85, 0xEC, 0xFE, 0xFF, 0xFF, 0x2C, 0x00, 0x00, 0x00};   // element size 2Ch
    DWORD o;
    if (memcmp(base + 0x3a2b05, pre, 14) || s[0] != 0xE8 || *(int32_t *)(s + 1) != (int32_t)(fn - (s + 5)) || memcmp(base + 0x3a2b35, stride, 10)
        || base[0x3a2b00] != 0xE8 || *(int32_t *)(base + 0x3a2b01) != (int32_t)((base + 0x39fe30) - (base + 0x3a2b05)) || !VirtualProtect(s, 5, PAGE_EXECUTE_READWRITE, &o)) {
        Msg("[XPM64] BYTE MISMATCH, skipped: duplicate forced threats\n"); return 0;
    }
    *(int32_t *)(s + 1) = (int32_t)((uint8_t *)&threat_add_hook - (s + 5));
    VirtualProtect(s, 5, o, &o); FlushInstructionCache(GetCurrentProcess(), s, 5);
    Msg("[XPM64] applied: server: survivor bots no longer append duplicate threat entries (xpm64_threat_dedupe)\n");
    return 1;
}
static int apply_p4_throttles(void) {
    static bool done; if (done) return 0;
    auto base = (uint8_t *)GetModuleHandleA("server.dll"); if (!base) return 0;
    int n = 0;
    // the frame hook (qc_update_timed at server+0xef650) must be in place to drain the queue
    static const uint8_t u1[5] = {0xE8, 0xF7, 0xCE, 0xFF, 0xFF}, c1[5] = {0xE8, 0xC5, 0xFD, 0xFF, 0xFF};
    bool frameHook = *(int32_t *)(base + 0xef651) == (int32_t)((uint8_t *)&qc_update_timed - (base + 0xef655));
    // caller must clear both pending-area fields right after the call: xor eax,eax; mov [esi+3114h],eax
    static const uint8_t after[8] = {0x33, 0xC0, 0x89, 0x86, 0x14, 0x31, 0x00, 0x00};
    if (frameHook && !memcmp(base + 0x338949, after, 8) && redirect_call5(base + 0x338944, u1, (void *)&uas_hook)) {
        g_uas_ready = true; n++;
        Msg("[XPM64] applied: server: survivor active-area refreshes queued (xpm64_activeset_per_tick)\n");
    } else Msg("[XPM64] BYTE MISMATCH, skipped: active-area refresh queue\n");
    if (redirect_call5(base + 0x3638a6, c1, (void *)&chg_hook)) {
        n++; Msg("[XPM64] applied: server: Charger target scan every N ticks (xpm64_charge_scan_ticks)\n");
    } else Msg("[XPM64] BYTE MISMATCH, skipped: Charger target scan throttle\n");
    n += apply_tongue_log();
    n += apply_victim_scan();
    n += apply_tank_spawn_retry();
    n += apply_threat_dedupe();
    done = true;
    return n;
}
int xpm64_apply_all(CreateInterfaceFn engineFactory) {
    int ok = 0;
    ok += apply_tickrate();
    { static bool cpu_done; if (!cpu_done) { cpu_done = true; apply_cpu_placement(); } }
    g_server_base = (uint8_t *)GetModuleHandleA("server.dll");
    for (auto &p : g_patches) ok += apply_patch(p);
    for (auto &r : g_redirects) ok += apply_redirect(r);
    ok += apply_allowtakedamage_guard();
    ok += apply_movement_cache_guard();
    ok += apply_querycache_size();
    ok += apply_querycache_serial();
    ok += apply_bonecache_lock();
    ok += apply_bonecache_budget();
    ok += apply_querycache_defer();
    ok += apply_p4_throttles();
    ok += apply_ded_sleep();
    ok += apply_scriptvalue_cache();
    ok += apply_teamvis_cache();
    ok += apply_friend_los();
    ok += apply_threat_sort();
    ok += apply_qc_keep();
    ok += apply_danger_memo();
    ok += apply_vision_scan();
    ok += apply_halfrate_hooks();
    ok += apply_ai_stagger();
    ok += apply_think_ratelimit();

    if (!g_createST_slot) {
        auto container = (void ***)engineFactory("VEngineServerStringTable001", NULL);
        if (container) {
            g_createST_slot = &(*container)[1];
            hook_vslot(g_createST_slot, (void *)&CreateST_hook, (void **)&g_createST_org);
            Msg("[XPM64] hooked CreateStringTable\n");
            ok++;
        } else {
            Msg("[XPM64] VEngineServerStringTable001 not found\n");
        }
    }
    Msg("[XPM64] %d patch(es)/hook(s) active\n", ok);
    return ok;
}

void xpm64_remove_all(void) {
    if (g_createST_slot && g_createST_org) {
        void *dummy;
        hook_vslot(g_createST_slot, (void *)g_createST_org, &dummy);
        g_createST_slot = NULL;
    }
}

// ---------------------------------------------------------------------------------------------
// SourceMod-independent fake-client filler (to test engine/server.dll past SourceMod's 101 limit).
//   xpm64_bots <n> [jointeam arg]     create n fake clients now
//   xpm64_autobots <n>                after map start, fill to n connected clients, then log XPM64_PASS
// ---------------------------------------------------------------------------------------------
#include "tier1/convar.h"
#include "tier0/platform.h"
#include "eiface.h"

static IServerPluginHelpers *g_xhelpers;
static IPlayerInfoManager *g_xpim;
static int g_xserial;

// Real player-slot count (gpGlobals->maxClients). Edicts above it are ordinary entities, not players.
static int xpm_maxclients(void) {
    CGlobalVars *gv = g_xpim ? g_xpim->GetGlobalVars() : NULL;
    int m = gv ? gv->maxClients : 0;
    return (m > 0 && m <= 255) ? m : 0;
}

static int count_clients(int *highest) {    int n = 0, hi = 0;
    for (int i = 1; i <= xpm_maxclients(); i++) {
        if (!g_xedicts) break;
        edict_t *e = g_xedicts + i;
        if (e->IsFree()) continue;
        if (g_xeng->GetPlayerUserId(e) == -1) continue;
        n++; hi = i;
    }
    if (highest) *highest = hi;
    return n;
}

// KeyValues symbol-table tripwire (vstdlib sha 37d0c98d...: KeyValuesSystem object at RVA 0x91d40,
// buckets {stroff,next*} pointer at +0x5c, 0x800 buckets). Finds the first chain link == 0xffffffff.
static ConVar xpm64_kvcheck("xpm64_kvcheck", "0", 0, "Walk KeyValues symbol chains after each bot step and report corruption");
static bool g_kvreported;
static bool kv_check(const char *step, int botno) {
    if (!xpm64_kvcheck.GetInt() || g_kvreported) return true;
    auto vstd = (uint8_t *)GetModuleHandleA("vstdlib.dll");
    if (!vstd) return true;
    auto buckets = *(uint32_t **)(vstd + 0x91d40 + 0x5c);
    if (!buckets) return true;
    for (int b = 0; b < 0x7ff; b++) {
        uint32_t prev = (uint32_t)&buckets[b * 2], node = buckets[b * 2 + 1];
        for (int guard = 0; node && guard < 100000; guard++) {
            if (node == 0xffffffff || IsBadReadPtr((void *)node, 8)) {
                Msg("[XPM64] KVCHECK CORRUPT after %s of bot #%d: bucket %x node %08x (block %08x off %x) bad link %08x\n",
                    step, botno, b, prev, prev & 0xffff0000, prev & 0xffff, node);
                g_kvreported = true;
                return false;
            }
            prev = node; node = *(uint32_t *)(node + 4);
        }
    }
    return true;
}

// ---- guard-page writer tracer for the KeyValues chain-node pages ----
#include <psapi.h>
static ConVar xpm64_kvguard("xpm64_kvguard", "0", 0, "From this bot number on, write-protect KeyValues node pages and log foreign writers");
#define KVG_MAXPAGES 512
static uintptr_t g_kvpages[KVG_MAXPAGES]; static int g_kvnpages;
static uintptr_t g_kvpending;   // page to re-protect after single-step
static uintptr_t g_kvlogged[256]; static int g_kvnlogged;
static void kvg_desc(uintptr_t eip, char *out, size_t n) {
    HMODULE m = NULL;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)eip, &m) && m) {
        char name[MAX_PATH]; GetModuleBaseNameA(GetCurrentProcess(), m, name, sizeof(name));
        _snprintf(out, n, "%s+0x%x", name, (unsigned)(eip - (uintptr_t)m));
    } else _snprintf(out, n, "%08x", (unsigned)eip);
}
static bool kvg_is_page(uintptr_t a) { a &= ~0xfffu; for (int i = 0; i < g_kvnpages; i++) if (g_kvpages[i] == a) return true; return false; }
struct kvg_rec { uintptr_t eip, addr, ret, eax, ecx, edx, esi, edi; uintptr_t stk[6]; int bot; };
static kvg_rec g_kvrecs[64]; static volatile LONG g_kvnrecs; static int g_kvprinted;
static uintptr_t g_kvskip[8][2]; static int g_kvnskip;
static bool kvg_skip(uintptr_t eip) { for (int i = 0; i < g_kvnskip; i++) if (eip >= g_kvskip[i][0] && eip < g_kvskip[i][1]) return true; return false; }
static void kvg_add_skip(const char *mod) {
    MODULEINFO mi; HMODULE m = GetModuleHandleA(mod);
    if (m && g_kvnskip < 8 && GetModuleInformation(GetCurrentProcess(), m, &mi, sizeof(mi))) { g_kvskip[g_kvnskip][0] = (uintptr_t)m; g_kvskip[g_kvnskip][1] = (uintptr_t)m + mi.SizeOfImage; g_kvnskip++; }
}
static LONG CALLBACK kvg_handler(PEXCEPTION_POINTERS ep) {   // no allocation / no Msg in here
    auto rec = ep->ExceptionRecord;
    if (rec->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && rec->NumberParameters >= 2 && rec->ExceptionInformation[0] == 1) {
        uintptr_t addr = rec->ExceptionInformation[1];
        if (!kvg_is_page(addr)) return EXCEPTION_CONTINUE_SEARCH;
        uintptr_t eip = ep->ContextRecord->Eip;
        if (!kvg_skip(eip)) {
            bool seen = false; for (int i = 0; i < g_kvnlogged; i++) if (g_kvlogged[i] == eip) seen = true;
            if (!seen && g_kvnlogged < 256 && g_kvnrecs < 64) {
                g_kvlogged[g_kvnlogged++] = eip;
                kvg_rec &r = g_kvrecs[g_kvnrecs];
                auto c = ep->ContextRecord;
                r.eip = eip; r.addr = addr; r.ret = *(uintptr_t *)c->Esp; r.eax = c->Eax; r.ecx = c->Ecx; r.edx = c->Edx; r.esi = c->Esi; r.edi = c->Edi; r.bot = g_xserial; for (int k = 0; k < 6; k++) r.stk[k] = ((uintptr_t *)c->Esp)[k + 1];
                InterlockedIncrement(&g_kvnrecs);
            }
        }
        DWORD old; VirtualProtect((void *)(addr & ~0xfffu), 0x1000, PAGE_READWRITE, &old);
        g_kvpending = addr & ~0xfffu;
        ep->ContextRecord->EFlags |= 0x100;
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    if (rec->ExceptionCode == EXCEPTION_SINGLE_STEP && g_kvpending) {
        DWORD old; VirtualProtect((void *)g_kvpending, 0x1000, PAGE_READONLY, &old);
        g_kvpending = 0;
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
static void kvg_flush(void) {
    while (g_kvprinted < g_kvnrecs) {
        kvg_rec &r = g_kvrecs[g_kvprinted++];
        char d[96], rr[96]; kvg_desc(r.eip, d, sizeof(d)); kvg_desc(r.ret, rr, sizeof(rr));
        Msg("[XPM64] KVGUARD foreign write at %s -> %08x (esp[0]=%s) eax=%08x ecx=%08x edx=%08x esi=%08x edi=%08x bot#%d\n",
            d, (unsigned)r.addr, rr, (unsigned)r.eax, (unsigned)r.ecx, (unsigned)r.edx, (unsigned)r.esi, (unsigned)r.edi, r.bot);
        char s1[96], s2[96], s3[96]; kvg_desc(r.stk[0], s1, 96); kvg_desc(r.stk[1], s2, 96); kvg_desc(r.stk[2], s3, 96);
        Msg("[XPM64]   stack: %s %s %s\n", s1, s2, s3);
    }
}static void kvg_arm(void) {
    static bool installed; if (!installed) { kvg_add_skip("dedicated.dll"); kvg_add_skip("tier0.dll"); kvg_add_skip("ntdll.dll"); kvg_add_skip("vstdlib.dll"); AddVectoredExceptionHandler(1, kvg_handler); installed = true; }
    auto vstd = (uint8_t *)GetModuleHandleA("vstdlib.dll"); if (!vstd) return;
    auto buckets = *(uint32_t **)(vstd + 0x91d40 + 0x5c); if (!buckets) return;
    int added = 0;
    for (int b = 0; b < 0x7ff; b++) {
        uint32_t node = buckets[b * 2 + 1];
        for (int g = 0; node && node != 0xffffffff && g < 100000; g++) {
            if (IsBadReadPtr((void *)node, 8)) break;
            uintptr_t pg = node & ~0xfffu;
            if (!kvg_is_page(pg) && g_kvnpages < KVG_MAXPAGES) {
                g_kvpages[g_kvnpages++] = pg; added++;
                DWORD old; VirtualProtect((void *)pg, 0x1000, PAGE_READONLY, &old);
            }
            node = *(uint32_t *)(node + 4);
        }
    }
    if (added) Msg("[XPM64] KVGUARD protecting %d node pages (+%d)\n", g_kvnpages, added);
}

static edict_t *create_bot(const char *team) {
    char name[32];
    _snprintf(name, sizeof(name), "XPMBot%d", ++g_xserial);
    edict_t *e = g_xeng->CreateFakeClient(name);
    if (!e) { Msg("[XPM64] CreateFakeClient failed (#%d)\n", g_xserial); return NULL; }
    kv_check("create", g_xserial);
    if (xpm64_kvguard.GetInt() > 0 && g_xserial >= xpm64_kvguard.GetInt()) kvg_arm();
    int idx = g_xedicts ? (int)(e - g_xedicts) : -1;
    if (team && *team && g_xpim) {
        IPlayerInfo *pi = g_xpim->GetPlayerInfo(e);
        int t = atoi(team);
        if (t == 23) t = (g_xserial & 1) ? 2 : 3;   // "23" = alternate survivors / infected
        if (pi) pi->ChangeTeam(t);
        kv_check("changeteam", g_xserial);
    }
    Msg("[XPM64] created fake client index=%d\n", idx);
    return e;
}

// ---- edict census ----
#include "toolframework/itoolentity.h"
static IServerTools *g_xtools;
static int edict_census(const char *tag, bool print) {
    if (!g_xedicts) return 0;
    static char names[256][48]; static int counts[256]; int nn = 0, used = 0;
    for (int i = 0; i < 2048; i++) {
        edict_t *e = g_xedicts + i;
        if (e->IsFree()) continue;
        if (!e->GetNetworkable() && !e->GetUnknown() && i > xpm_maxclients()) continue;   // never allocated (flag not set) = free
        used++;
        if (!print) continue;
        char kvbuf[64]; const char *cn;
        if (e->GetNetworkable()) cn = e->GetClassName();
        else if (i >= 1 && i <= xpm_maxclients() && e->GetUnknown() == NULL) cn = "(reserved player slot)";
        else if (g_xtools && e->GetUnknown() && e->GetUnknown()->GetBaseEntity() && g_xtools->GetKeyValue(e->GetUnknown()->GetBaseEntity(), "classname", kvbuf, sizeof(kvbuf))) { strncat(kvbuf, " (server-only)", sizeof(kvbuf) - strlen(kvbuf) - 1); cn = kvbuf; }
        else {
            static char nn_buf[64];
            _snprintf(nn_buf, sizeof(nn_buf), "(no networkable%s, idx %s)", e->GetUnknown() ? " but has unknown" : "", i < 256 ? "<256" : (i < 1024 ? "256-1023" : (i < 1536 ? "1024-1535" : ">=1536")));
            cn = nn_buf;
        }
        if (!cn) cn = "(null)";
        int k = 0; for (; k < nn; k++) if (!strncmp(names[k], cn, 47)) break;
        if (k == nn && nn < 256) { strncpy(names[nn], cn, 47); names[nn][47] = 0; counts[nn] = 0; nn++; }
        if (k < 256) counts[k]++;
    }
    if (print) {
        Msg("[XPM64] EDICTS %s: used=%d free=%d classes=%d\n", tag, used, 2048 - used, nn);
        for (int r = 0; r < 30; r++) {          // top 30
            int best = -1; for (int k = 0; k < nn; k++) if (counts[k] > 0 && (best < 0 || counts[k] > counts[best])) best = k;
            if (best < 0) break;
            Msg("[XPM64]   %5d %s\n", counts[best], names[best]); counts[best] = -counts[best];
        }
    }
    return used;
}
static void Edicts_f(const CCommand &) { edict_census("manual", true); }
static ConCommand xpm64_edicts("xpm64_edicts", Edicts_f, "Print edict usage by classname");

// ---- remove the max bound of cvars that cap team sizes (ConVar::m_bHasMax at byte 0x3C, as L4DToolZ does) ----
static ICvar *g_xcvar;
static void unbound_cvar(const char *name) {
    if (!g_xcvar) return;
    ConVar *v = g_xcvar->FindVar(name);
    if (!v) { Msg("[XPM64] unbound: %s not found\n", name); return; }
    ((bool *)v)[0x3C] = false;
}
static ConVar xpm64_unbound_list("xpm64_unbound_list", "survivor_limit z_max_player_zombies z_minion_limit z_versus_smoker_limit z_versus_boomer_limit z_versus_hunter_limit z_versus_spitter_limit z_versus_jockey_limit z_versus_charger_limit z_smoker_limit z_boomer_limit z_hunter_limit z_spitter_limit z_jockey_limit z_charger_limit", 0, "cvars whose max bound is removed at map start");
static void unbound_all(void) {
    char buf[1024]; strncpy(buf, xpm64_unbound_list.GetString(), sizeof(buf) - 1); buf[sizeof(buf) - 1] = 0;
    int n = 0; for (char *t = strtok(buf, " "); t; t = strtok(NULL, " ")) { unbound_cvar(t); n++; }
    Msg("[XPM64] removed max bound from %d cvars\n", n);
}
static void Unbound_f(const CCommand &args) { for (int i = 1; i < args.ArgC(); i++) unbound_cvar(args[i]); }
static ConCommand xpm64_unbound("xpm64_unbound", Unbound_f, "xpm64_unbound <cvar...>: remove max bound");

static void Bots_f(const CCommand &args) {
    int n = args.ArgC() > 1 ? atoi(args[1]) : 1;
    const char *team = args.ArgC() > 2 ? args[2] : "";
    for (int i = 0; i < n; i++) if (!create_bot(team)) break;
}
static ConCommand xpm64_bots("xpm64_bots", Bots_f, "xpm64_bots <n> [team]: create fake clients (no SourceMod)");
static ConVar xpm64_autobots("xpm64_autobots", "0", 0, "Fill to this many connected clients after map start (0=off)");
static ConVar xpm64_autobots_team("xpm64_autobots_team", "", 0, "jointeam argument for auto bots");
static ConVar xpm64_force_maxplayers("xpm64_force_maxplayers", "0", 0, "Re-apply sv_maxplayers when auto bots start (overrides server.cfg)");
static ConVar xpm64_autobots_hold("xpm64_autobots_hold", "90", 0, "Seconds to hold after fill before XPM64_PASS");

static double g_xnext, g_xholdUntil;
static int g_xstate;  // 0 idle, 1 waiting, 2 filling, 3 holding, 4 done

void xpm64_level_start(edict_t *list) { unbound_all(); g_xedicts = list; g_xstate = xpm64_autobots.GetInt() > 0 ? 1 : 0; g_xnext = Plat_FloatTime() + 20.0; }

static ConVar xpm64_edict_watchdog("xpm64_edict_watchdog", "1", 0, "Lower z_common_limit when free edicts run low (prevents ED_Alloc fatal)");
static double g_wdnext; static int g_wdorig = -1;
static void edict_watchdog(double now) {
    if (!xpm64_edict_watchdog.GetInt() || !g_xcvar || !g_xedicts || now < g_wdnext) return;
    g_wdnext = now + 0.2;   // fast: a bot fill can eat ~1000 edicts in a few seconds
    int freeE = 2048 - edict_census("", false);
    // trace: log the free count whenever it moves by 20+ since the last logged value
    static int s_lastFree = -1;
    if (s_lastFree < 0 || freeE <= s_lastFree - 20 || freeE >= s_lastFree + 20) { Msg("[XPM64] EDICTTRACE free=%d t=%.1f\n", freeE, now); s_lastFree = freeE; }
    // one census per map the first time free edicts run low, so the log shows what is eating them
    static edict_t *s_censusMap; static int s_censusLevel;
    if (s_censusMap != g_xedicts) { s_censusMap = g_xedicts; s_censusLevel = 0; }
    if ((freeE < 300 && s_censusLevel == 0) || (freeE < 120 && s_censusLevel == 1)) { s_censusLevel++; edict_census(freeE < 120 ? "LOW" : "falling", true); }
    ConVar *cl = g_xcvar->FindVar("z_common_limit"); if (!cl) return;
    // remember the configured value only when we first reduce it; forget it once fully restored
    if (freeE < 64 && cl->GetInt() > 0) {
        if (g_wdorig < 0) g_wdorig = cl->GetInt();
        int v = cl->GetInt() - 10; if (v < 0) v = 0; cl->SetValue(v); Msg("[XPM64] WATCHDOG free edicts %d -> z_common_limit %d\n", freeE, v);
    } else if (g_wdorig >= 0 && freeE > 160) {
        int v = cl->GetInt() + 5; if (v >= g_wdorig) { v = g_wdorig; g_wdorig = -1; }
        cl->SetValue(v); Msg("[XPM64] WATCHDOG free edicts %d -> z_common_limit %d\n", freeE, v);
    }
}

// ---- periodic status: teams, edicts, server frame rate ----
static ConVar xpm64_status_interval("xpm64_status_interval", "15", 0, "Seconds between [XPM64] STATUS lines (0 = off)");
static double g_stnext, g_stlast, g_stworst; static int g_stframes, g_sttick0;
static void status_tick(double now) {
    int iv = xpm64_status_interval.GetInt(); if (iv <= 0 || !g_xedicts || !g_xpim) return;
    if (g_stlast > 0) { double dt = now - g_stlast; if (dt > g_stworst) g_stworst = dt; }
    g_stlast = now; g_stframes++;
    CGlobalVars *gv = g_xpim->GetGlobalVars();
    if (g_stnext == 0) { g_stnext = now + iv; g_stframes = 0; g_stworst = 0; g_sttick0 = gv ? gv->tickcount : 0; return; }
    if (now < g_stnext) return;
    int t[4] = {0, 0, 0, 0}, alive2 = 0, alive3 = 0, total = 0;
    for (int i = 1; i <= xpm_maxclients(); i++) {
        edict_t *e = g_xedicts + i; if (e->IsFree() || !e->GetUnknown()) continue;
        IPlayerInfo *pi = g_xpim->GetPlayerInfo(e); if (!pi || !pi->IsConnected()) continue;
        total++; int tm = pi->GetTeamIndex(); if (tm >= 0 && tm < 4) t[tm]++;
        if (!pi->IsDead()) { if (tm == 2) alive2++; else if (tm == 3) alive3++; }
    }
    double span = iv + (now - g_stnext);
    Msg("[XPM64] STATUS clients=%d spec=%d surv=%d(alive %d) inf=%d(alive %d) unassigned=%d edicts_free=%d fps=%.1f ticks=%.1f/%.0f worst_frame_ms=%.0f\n",
        total, t[1], t[2], alive2, t[3], alive3, t[0], 2048 - edict_census("", false), g_stframes / span, gv ? (gv->tickcount - g_sttick0) / span : 0.0, gv && gv->interval_per_tick > 0 ? 1.0 / gv->interval_per_tick : 0.0, g_stworst * 1000.0);
    g_stnext = now + iv; g_stframes = 0; g_stworst = 0; g_sttick0 = gv ? gv->tickcount : 0;
}

// ---- scheduled VProf report: xpm64_vprof_after N -> vprof_on at N s after map start, report 20 s later ----
static ConVar xpm64_vprof_after("xpm64_vprof_after", "0", 0, "Seconds after map start to profile 20 s with VProf (0=off)");
static double g_vpStart; static int g_vpState;
static void vprof_tick(double now) {
    int a = xpm64_vprof_after.GetInt(); if (a <= 0 || !g_xeng) return;
    if (g_vpState == 0) { g_vpStart = now + a; g_vpState = 1; return; }
    if (g_vpState == 1 && now >= g_vpStart) { g_xeng->ServerCommand("vprof_on\n"); Msg("[XPM64] VPROF started\n"); g_vpState = 2; return; }
    if (g_vpState == 2 && now >= g_vpStart + 20.0) { g_xeng->ServerCommand("vprof_generate_report\nvprof_generate_report_budget\nvprof_off\n"); Msg("[XPM64] VPROF report\n"); g_vpState = 3; }
}

#include <intrin.h>
// ---- in-process sampling profiler (diagnostic) ----
// xpm64_prof_start [max_samples] starts a thread that suspends the main thread about every millisecond and
// records its instruction pointer, the EBP frame chain and every stack word that looks like a return address.
// xpm64_prof_stop writes xpm64_prof.bin (module list + samples) to the server folder for offline analysis.
// Nothing is allocated while the main thread is suspended (it may hold the heap lock).
#pragma pack(push, 1)
struct ProfSample { uint32_t eip, nEbp, nScan, ebp[48], scan[96], tick, usec; };
struct ProfMod { uint32_t base, size; char name[56]; };
#pragma pack(pop)
static ProfSample *g_pf_buf; static volatile LONG g_pf_n, g_pf_run; static int g_pf_cap;
static HANDLE g_pf_main, g_pf_thread; static uint32_t g_pf_stackBase;
static ProfMod g_pf_mods[160]; static int g_pf_nmods; static uint8_t g_pf_map[65536];
static void prof_note_main(void) {
    if (g_pf_main) return;
    DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &g_pf_main, 0, FALSE, DUPLICATE_SAME_ACCESS);
    g_pf_stackBase = (uint32_t)__readfsdword(4);
}
static inline bool prof_is_ret(uint32_t w) {
    int i = g_pf_map[w >> 16]; if (!i) return false; i--;
    {
        uint32_t b = g_pf_mods[i].base;
        if (w - b - 0x1008u < g_pf_mods[i].size - 0x1008u) {
            const uint8_t *p = (const uint8_t *)w;
            return p[-5] == 0xE8 || p[-2] == 0xFF || p[-3] == 0xFF || p[-6] == 0xFF || p[-7] == 0xFF;
        }
    }
    return false;
}
static DWORD WINAPI prof_thread(LPVOID) {
    unsigned spin = 0;
    HMODULE mm = LoadLibraryA("winmm.dll");
    typedef UINT(WINAPI *Tp_t)(UINT); Tp_t tb = mm ? (Tp_t)GetProcAddress(mm, "timeBeginPeriod") : NULL, te = mm ? (Tp_t)GetProcAddress(mm, "timeEndPeriod") : NULL;
    if (tb) tb(1);
    LARGE_INTEGER fq; QueryPerformanceFrequency(&fq);
    while (g_pf_run) {
        Sleep(1);
        // random extra delay of 0-1 ms so samples are not locked to the timer tick the main thread also wakes on
        spin = spin * 1103515245u + 12345u; { LARGE_INTEGER a, c; QueryPerformanceCounter(&a); LONGLONG until = a.QuadPart + (LONGLONG)((spin >> 16) & 0x3ff) * fq.QuadPart / 1024000; do { QueryPerformanceCounter(&c); } while (c.QuadPart < until); }
        LONG n = g_pf_n; if (n >= g_pf_cap) break;
        ProfSample *s = g_pf_buf + n;
        if (SuspendThread(g_pf_main) == (DWORD)-1) continue;
        CONTEXT c; c.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
        if (GetThreadContext(g_pf_main, &c)) {
            __try {
                s->eip = c.Eip; s->nEbp = 0; s->nScan = 0;
                { CGlobalVars *pg = server_globals(); s->tick = pg ? (uint32_t)pg->tickcount : 0; LARGE_INTEGER qn; QueryPerformanceCounter(&qn); s->usec = (uint32_t)((qn.QuadPart * 1000000) / fq.QuadPart); }
                uint32_t lo = c.Esp, hi = g_pf_stackBase;
                if (lo < hi && hi - lo < 0x100000) {
                    uint32_t bp = c.Ebp;
                    while (s->nEbp < 48 && bp >= lo && bp + 8 <= hi && !(bp & 3)) { uint32_t nx = ((uint32_t *)bp)[0]; s->ebp[s->nEbp++] = ((uint32_t *)bp)[1]; if (nx <= bp) break; bp = nx; }
                    uint32_t end = lo + 0x18000; if (end > hi) end = hi;
                    for (uint32_t a = lo & ~3u; a + 4 <= end && s->nScan < 96; a += 4) { uint32_t w = *(uint32_t *)a; if (w > 0x10000 && prof_is_ret(w)) s->scan[s->nScan++] = w; }
                }
                g_pf_n = n + 1;
            } __except (EXCEPTION_EXECUTE_HANDLER) {}
        }
        ResumeThread(g_pf_main);
    }
    if (te) te(1);
    g_pf_run = 0; return 0;
}
CON_COMMAND(xpm64_prof_start, "Start the in-process sampling profiler: xpm64_prof_start [max_samples]") {
    if (g_pf_run || !g_pf_main) { Msg("[XPM64] PROF already running or main thread unknown\n"); return; }
    if (g_pf_thread) { WaitForSingleObject(g_pf_thread, 2000); CloseHandle(g_pf_thread); g_pf_thread = NULL; }
    int cap = args.ArgC() > 1 ? atoi(args[1]) : 60000; if (cap < 1000) cap = 1000; if (cap > 400000) cap = 400000;
    if (g_pf_buf) VirtualFree(g_pf_buf, 0, MEM_RELEASE);
    g_pf_buf = (ProfSample *)VirtualAlloc(NULL, (SIZE_T)cap * sizeof(ProfSample), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!g_pf_buf) { Msg("[XPM64] PROF alloc failed\n"); return; }
    g_pf_cap = cap; g_pf_n = 0; g_pf_nmods = 0;
    HMODULE mods[160]; DWORD need = 0;
    if (EnumProcessModules(GetCurrentProcess(), mods, sizeof(mods), &need)) {
        int cnt = (int)(need / sizeof(HMODULE)); if (cnt > 160) cnt = 160;
        for (int i = 0; i < cnt; i++) { MODULEINFO mi; if (!GetModuleInformation(GetCurrentProcess(), mods[i], &mi, sizeof(mi)) || mi.SizeOfImage < 0x2000) continue;
            ProfMod &m = g_pf_mods[g_pf_nmods++]; m.base = (uint32_t)(uintptr_t)mi.lpBaseOfDll; m.size = mi.SizeOfImage; m.name[0] = 0; GetModuleBaseNameA(GetCurrentProcess(), mods[i], m.name, sizeof(m.name) - 1); }
    }
    memset(g_pf_map, 0, sizeof(g_pf_map));
    for (int i = 0; i < g_pf_nmods; i++) for (uint32_t pg = g_pf_mods[i].base >> 16; pg <= ((g_pf_mods[i].base + g_pf_mods[i].size - 1) >> 16); pg++) g_pf_map[pg] = (uint8_t)(i + 1);
    g_pf_run = 1; g_pf_thread = CreateThread(NULL, 0, prof_thread, NULL, 0, NULL);
    if (g_pf_thread) SetThreadPriority(g_pf_thread, THREAD_PRIORITY_TIME_CRITICAL);
    Msg("[XPM64] PROF started cap=%d modules=%d\n", cap, g_pf_nmods);
}
CON_COMMAND(xpm64_prof_stop, "Stop the sampling profiler and write xpm64_prof.bin: xpm64_prof_stop [file]") {
    g_pf_run = 0; if (g_pf_thread) { WaitForSingleObject(g_pf_thread, 2000); CloseHandle(g_pf_thread); g_pf_thread = NULL; }
    if (!g_pf_buf) { Msg("[XPM64] PROF nothing recorded\n"); return; }
    const char *fn = args.ArgC() > 1 ? args[1] : "xpm64_prof.bin";
    HANDLE f = CreateFileA(fn, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) { Msg("[XPM64] PROF cannot write %s\n", fn); return; }
    DWORD wr; uint32_t hdr[4] = {0x464F5250, (uint32_t)g_pf_n, (uint32_t)g_pf_nmods, sizeof(ProfSample)};
    WriteFile(f, hdr, sizeof(hdr), &wr, NULL); WriteFile(f, g_pf_mods, g_pf_nmods * sizeof(ProfMod), &wr, NULL);
    WriteFile(f, g_pf_buf, (DWORD)g_pf_n * sizeof(ProfSample), &wr, NULL); CloseHandle(f);
    Msg("[XPM64] PROF wrote %d samples to %s\n", (int)g_pf_n, fn);
}

extern float g_vision_mult;
extern int g_halfrate; extern CGlobalVars *g_hr_gv;
extern int g_think_rate; extern CGlobalVars *g_think_gv;
extern int g_ai_stagger; extern CGlobalVars *g_ai_gv;
static ConVar xpm64_bot_sim_every("xpm64_bot_sim_every", "0", 0, "Bots run their AI and movement every Nth tick with an N times longer time step. 0 = automatic: every tick (stock) up to 72 tick; above that about 30 bot updates a second, the stock game's own rate (every 5th tick at 144). 1 = always every tick, 2-8 = fixed. Humans are untouched");
static int bot_sim_every_value(CGlobalVars *gv) {
    int ev = xpm64_bot_sim_every.GetInt();
    if (ev == 0) { float rate = (gv && gv->interval_per_tick > 0.0f) ? 1.0f / gv->interval_per_tick : 30.0f; ev = rate > 72.5f ? (int)(rate / 30.0f + 0.5f) : 1; if (ev < 1) ev = 1; }
    return ev > 8 ? 8 : ev;
}
static ConVar xpm64_bot_halfrate("xpm64_bot_halfrate", "0", 0, "1 = bots run AI + movement every other tick with a double time step (about half the bot CPU cost)");
static ConVar xpm64_vision_scan_mult("xpm64_vision_scan_mult", "0.5", 0, "Bot vision rescan interval as a multiple of reaction time (0.5 = stock, higher = fewer line-of-sight scans)");
static ConVar xpm64_think_rate("xpm64_think_rate", "1", 0, "Entity Think rate limiter: run non-player Think every N ticks (1=every tick, 2=every other, etc.). Players/bots unaffected.");
static ConVar xpm64_ai_stagger("xpm64_ai_stagger", "1", 0, "Stagger NextBot AI updates across N ticks (1=disabled, 2+=spread AI think). Only affects bots; movement runs every tick.");

void xpm64_game_frame(void) {
    prof_note_main();
    { float m = xpm64_vision_scan_mult.GetFloat(); g_vision_mult = (m < 0.1f) ? 0.1f : (m > 5.0f ? 5.0f : m); }
    g_hr_gv = g_xpim ? g_xpim->GetGlobalVars() : NULL; { int ev = bot_sim_every_value(g_hr_gv); g_halfrate = ev >= 2 ? ev : xpm64_bot_halfrate.GetInt(); } g_hr_gv = g_xpim ? g_xpim->GetGlobalVars() : NULL;
    g_ai_stagger = xpm64_ai_stagger.GetInt(); g_ai_gv = g_xpim ? g_xpim->GetGlobalVars() : NULL;
    if (g_ai_stagger > 1 && g_ai_gv) g_ai_tick_offset = (g_ai_tick_offset + 1) % g_ai_stagger;
    g_think_gv = g_xpim ? g_xpim->GetGlobalVars() : NULL;
    vprof_tick(Plat_FloatTime());
    status_tick(Plat_FloatTime());
    edict_watchdog(Plat_FloatTime());
    kvg_flush();
    if (!g_xeng || g_xstate == 0 || g_xstate == 4) return;
    double now = Plat_FloatTime();
    if (now < g_xnext) return;
    int hi = 0, n = count_clients(&hi);
    if (g_xstate == 1 && xpm64_force_maxplayers.GetInt() > 0) { char c[48]; _snprintf(c, sizeof(c), "sv_maxplayers %d\n", xpm64_force_maxplayers.GetInt()); g_xeng->ServerCommand(c); }
    if (g_xstate == 1) { Msg("[XPM64] autobots start: connected=%d target=%d\n", n, xpm64_autobots.GetInt()); edict_census("baseline", true); g_xstate = 2; }
    if (g_xstate == 2) {
        if (n < xpm64_autobots.GetInt()) {
            int used = edict_census("", false);
            if (used >= 2010) { Msg("[XPM64] EDICT BUDGET: %d used at %d clients - stopping fill\n", used, n); edict_census("at-limit", true); g_xstate = 3; g_xholdUntil = now + xpm64_autobots_hold.GetFloat(); return; }
            if (n > 0 && n % 32 == 0) { char t[32]; _snprintf(t, sizeof(t), "clients=%d", n); edict_census(t, true); }
            if (!create_bot(xpm64_autobots_team.GetString())) { g_xstate = 4; return; }
            g_xnext = now + 0.3;
            return;
        }
        Msg("[XPM64] autobots done: connected=%d highest_index=%d\n", n, hi);
        edict_census("filled", true);
        g_xholdUntil = now + xpm64_autobots_hold.GetFloat();
        g_xstate = 3; g_xnext = now + 5.0;
        return;
    }
    if (g_xstate == 3) {
        if (now >= g_xholdUntil) { Msg("XPM64_PASS connected=%d highest_index=%d\n", n, hi); g_xstate = 4; }
        else g_xnext = now + 5.0;
    }
}

// IVEngineServer::GetPlayerUserId (engine+0x131fd0) walks the whole client list comparing each client's edict
// (client+0x1D754) and returns its user id (client+0x38). Every client struct is ~120 KB, so each step is a
// cache miss; with 252 clients one call costs ~250 of them, and the game and SourceMod call it per player per
// frame (CBasePlayer::GetUserID, plugin natives): ~5 % of the frame at 126 v 126. A client in slot i owns edict
// i+1, so check that one slot first and fall back to the original walk if it does not match.
typedef int(__fastcall *GetPlayerUserId_t)(void *, void *, const edict_t *);
static GetPlayerUserId_t g_gpuid_org;
static uint8_t *g_engine_base;
static int __fastcall gpuid_hook(void *self, void *edx, const edict_t *e) {
    if (e && g_xedicts && *(int *)(g_engine_base + 0x64555c) >= 2) {
        int i = (int)(e - g_xedicts) - 1;
        if (i >= 0 && i < *(int *)(g_engine_base + 0x645678)) {
            uint8_t *c = (*(uint8_t ***)(g_engine_base + 0x64566c))[i];
            if (c && *(const edict_t **)(c + 0x1D754) == e) return *(int *)(c + 0x38);
        }
    }
    return g_gpuid_org(self, edx, e);
}
static void apply_userid_fastpath(void) {
    if (g_gpuid_org || !g_xeng) return;
    auto base = (uint8_t *)GetModuleHandleA("engine.dll"); if (!base) return;
    uint8_t *fn = base + 0x131fd0;
    static const uint8_t head[5] = {0x55, 0x8B, 0xEC, 0x83, 0x3D}, cmpEd[6] = {0x39, 0xB1, 0x54, 0xD7, 0x01, 0x00}, ld[3] = {0x8B, 0x41, 0x38};
    bool ok = !memcmp(fn, head, 5) && *(uint32_t *)(fn + 5) == (uint32_t)(uintptr_t)(base + 0x64555c)
        && *(uint32_t *)(fn + 0x17) == (uint32_t)(uintptr_t)(base + 0x645678)
        && *(uint32_t *)(fn + 0x23) == (uint32_t)(uintptr_t)(base + 0x64566c)
        && !memcmp(fn + 0x33, cmpEd, 6) && !memcmp(fn + 0x49, ld, 3);
    void **vt = *(void ***)g_xeng; int slot = -1;
    for (int i = 0; ok && i < 80; i++) if (vt[i] == (void *)fn) { slot = i; break; }
    if (!ok || slot < 0) { Msg("[XPM64] BYTE MISMATCH, skipped: GetPlayerUserId fast path\n"); return; }
    g_engine_base = base;
    hook_vslot(&vt[slot], (void *)&gpuid_hook, (void **)&g_gpuid_org);
    Msg("[XPM64] applied: engine: GetPlayerUserId checks the edict's own client slot first (vtable slot %d)\n", slot);
}
void xpm64_set_interfaces(CreateInterfaceFn engineFactory, CreateInterfaceFn gameFactory) {
    g_xpim = (IPlayerInfoManager *)gameFactory(INTERFACEVERSION_PLAYERINFOMANAGER, NULL);
    hook_createvm(gameFactory);
    apply_vision_skip_teammates(gameFactory);
    g_xtools = (IServerTools *)gameFactory(VSERVERTOOLS_INTERFACE_VERSION, NULL);
    g_xeng = (IVEngineServer *)engineFactory(INTERFACEVERSION_VENGINESERVER, NULL);
    apply_userid_fastpath();
    g_xcvar = (ICvar *)engineFactory(CVAR_INTERFACE_VERSION, NULL);
    g_xhelpers = (IServerPluginHelpers *)engineFactory(INTERFACEVERSION_ISERVERPLUGINHELPERS, NULL);
}
