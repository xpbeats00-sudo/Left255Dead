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
    //   0x10124ccf: cmp edi,0x20 ; jl  -> cmp edi,0x7f ; jle   (fill entries 0..127)
    {"engine.dll", 0x124ccf, 5, {0x83, 0xFF, 0x20, 0x7C, 0xCF}, {0x83, 0xFF, 0x7F, 0x7E, 0xCF},
     "engine: userinfo string table filled with 128 entries (was 32)"},
    // g_bMovementOptimizations (server.dll .data 0x1076e9c0, only read by cmp byte [..],0).
    // When true, CGameMovement::GetPointContentsCached (FUN_100f5060) indexes
    // m_CachedGetPointContents[MAX_PLAYERS=32][3] by entindex-1 -> overflows into the
    // g_GameMovement object for players >= 33 (crash at client 45). Off = uncached, same results.
    {"server.dll", 0x76e9c0, 1, {0x01}, {0x00},
     "server: g_bMovementOptimizations off (32-player point-contents cache)"},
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
// CBasePlayer::CreateViewModel(int) (FUN_10244510), virtual in 12 player vtables. Bots never need
// viewmodels; each player otherwise costs 2 predicted_viewmodel edicts (504 of 2048 at 252 bots).
typedef void(__thiscall *CreateVM_t)(void *, int);
static CreateVM_t g_createvm_org;
static IPlayerInfoManager *g_vm_pim;
static ConVar xpm64_bot_viewmodels("xpm64_bot_viewmodels", "0", 0, "Create viewmodels for bots (default off: saves 2 edicts per bot)");
static int g_vmdbg;
static void __fastcall CreateVM_hook(void *player, void *, int index) {
    if (!xpm64_bot_viewmodels.GetInt() && g_vm_pim && player) {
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
    Msg("[XPM64] applied: server: no viewmodels for bots (%d/12 vtables)\n", n);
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

// Server tick rate. L4D2 builds CServerGameDLL::GetTickInterval with TERROR defined, which compiles out the
// "-tickrate" option and returns a fixed 1/30 (server+0xeda60: fld dword [server+0x60c460]; ret).
// "-xpm_tickrate N" (31..200) points that fld at our own float instead. Without the option nothing changes.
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
static bool g_doubleStep;
typedef void(__fastcall *PhysSimFn)(void *self, void *edx);
typedef void(__fastcall *ProcMoveFn)(void *self, void *edx, void *player, void *mv);
static PhysSimFn g_physOrigSurv, g_physOrigZomb;
static ProcMoveFn g_procMoveOrig;
static const int TICKBASE_OFS = 8280;   // CBasePlayer::m_nTickBase (sm_dump_netprops)

static void __fastcall ProcMove_hook(void *self, void *edx, void *player, void *mv) {
    if (g_doubleStep && g_hr_gv) {
        float ft = g_hr_gv->frametime;
        g_hr_gv->frametime = ft * 2.0f;
        g_procMoveOrig(self, edx, player, mv);
        g_hr_gv->frametime = ft;
        return;
    }
    g_procMoveOrig(self, edx, player, mv);
}
static inline void halfrate_call(PhysSimFn orig, void *self) {
    if (!g_halfrate || !g_hr_gv) { orig(self, 0); return; }
    if (((g_hr_gv->tickcount + (int)((uintptr_t)self >> 7)) & 1) == 0) return;   // this bot's off tick
    *(int *)((uint8_t *)self + TICKBASE_OFS) += 1;                                // the tick it skipped
    g_doubleStep = true;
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

int xpm64_apply_all(CreateInterfaceFn engineFactory) {
    int ok = 0;
    ok += apply_tickrate();
    { static bool cpu_done; if (!cpu_done) { cpu_done = true; apply_cpu_placement(); } }
    g_server_base = (uint8_t *)GetModuleHandleA("server.dll");
    for (auto &p : g_patches) ok += apply_patch(p);
    for (auto &r : g_redirects) ok += apply_redirect(r);
    ok += apply_allowtakedamage_guard();
    ok += apply_vision_scan();
    ok += apply_halfrate_hooks();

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

extern float g_vision_mult;
extern int g_halfrate; extern CGlobalVars *g_hr_gv;
static ConVar xpm64_bot_halfrate("xpm64_bot_halfrate", "0", 0, "1 = bots run AI + movement every other tick with a double time step (about half the bot CPU cost)");
static ConVar xpm64_vision_scan_mult("xpm64_vision_scan_mult", "0.5", 0, "Bot vision rescan interval as a multiple of reaction time (0.5 = stock, higher = fewer line-of-sight scans)");

void xpm64_game_frame(void) {
    { float m = xpm64_vision_scan_mult.GetFloat(); g_vision_mult = (m < 0.1f) ? 0.1f : (m > 5.0f ? 5.0f : m); }
    g_halfrate = xpm64_bot_halfrate.GetInt(); g_hr_gv = g_xpim ? g_xpim->GetGlobalVars() : NULL;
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

void xpm64_set_interfaces(CreateInterfaceFn engineFactory, CreateInterfaceFn gameFactory) {
    g_xpim = (IPlayerInfoManager *)gameFactory(INTERFACEVERSION_PLAYERINFOMANAGER, NULL);
    hook_createvm(gameFactory);
    g_xtools = (IServerTools *)gameFactory(VSERVERTOOLS_INTERFACE_VERSION, NULL);
    g_xeng = (IVEngineServer *)engineFactory(INTERFACEVERSION_VENGINESERVER, NULL);
    g_xcvar = (ICvar *)engineFactory(CVAR_INTERFACE_VERSION, NULL);
    g_xhelpers = (IServerPluginHelpers *)engineFactory(INTERFACEVERSION_ISERVERPLUGINHELPERS, NULL);
}
