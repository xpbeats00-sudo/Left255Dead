// XPM Autopilot: lets an all-bot survivor team play a map with no humans.
//  - builds a flow-ordered route of nav areas from the start to the end saferoom (or rescue vehicle)
//  - pulls a few "leader" survivor bots forward with short MOVE commands, then hands control back to the
//    normal bot AI (BOT_CMD_RESET) so they still shoot, revive, heal and follow each other
//  - starts events: presses nearby func_buttons / starts finales when progress stalls
//  - closes the end saferoom door once every living survivor is inside
//  - last resort when stuck for a long time: regroups stragglers on the leader and nudges the leader forward
#include <sourcemod>
#include <sdktools>
#include <left4dhooks>

#pragma semicolon 1
#pragma newdecls required

public Plugin myinfo = {
    name = "XPM Autopilot", author = "XPM", version = "1.0.0",
    description = "All-bot survivor teams progress through maps, start events and reach the saferoom"
};

#define TEAM_SURVIVOR 2
#define NAV_SPAWN_RESCUE_VEHICLE 0x8000

ConVar g_cvHealItemsTeam, g_cvStuckSI, g_cvSurvDelay, g_cvEnable, g_cvLeaders, g_cvAhead, g_cvStall, g_cvNudge, g_cvHumansDisable, g_cvDebug;
ArrayList g_route;          // waypoints: float[4] {x, y, z, flow}
float g_endPos[3]; bool g_haveEnd;
float g_bestFlow, g_lastProgress;
bool g_roundLive, g_doorClosed, g_survival, g_survStarted;
float g_mapStart, g_lastSurvTry;
bool g_commanded[MAXPLAYERS + 1];   // bots we currently hold under a MOVE command
float g_siAnchor[MAXPLAYERS + 1][3];  // stuck special infected watchdog
float g_siAnchorTime[MAXPLAYERS + 1];
int g_siRemoved;

// CommandABot runs a VScript string per call (RunScriptCode) and always returns 0, so only
// send it when something changes: MOVE marks the bot as commanded, RESET only for commanded bots.
void MoveBot(int c, const float pos[3]) { float p[3]; p = pos; L4D2_CommandABot(c, 0, BOT_CMD_MOVE, p); g_commanded[c] = true; }
void ReleaseBot(int c) { if (!g_commanded[c]) return; L4D2_CommandABot(c, 0, BOT_CMD_RESET); g_commanded[c] = false; }
public void OnClientDisconnect(int c) {
    g_commanded[c] = false;
    // Edict leak fix: with an over-full infected team the game creates extra infected bots that briefly join the
    // survivor team, get a survivor loadout and are kicked ("infected team is full"). Their medkit and pills drop
    // and stay on the map (measured +89 of each per 10 minutes at 64v64, ~17 edicts/min). Delete the items a
    // survivor BOT carries when it leaves; humans still drop theirs.
    if (!IsClientInGame(c) || !IsFakeClient(c) || GetClientTeam(c) != TEAM_SURVIVOR) return;
    for (int slot = 0; slot <= 4; slot++) {
        int w = GetPlayerWeaponSlot(c, slot);
        if (w > MaxClients && IsValidEntity(w)) { RemovePlayerItem(c, w); RemoveEntity(w); }
    }
}

public void OnPluginStart() {
    g_cvEnable = CreateConVar("xpm_autopilot", "1", "Enable the all-bot autopilot");
    g_cvLeaders = CreateConVar("xpm_autopilot_leaders", "6", "How many survivor bots are pulled forward");
    g_cvAhead = CreateConVar("xpm_autopilot_ahead", "900.0", "Flow distance ahead of the furthest survivor to aim at");
    g_cvStall = CreateConVar("xpm_autopilot_stall", "35.0", "Seconds without progress before starting events");
    g_cvNudge = CreateConVar("xpm_autopilot_nudge", "120.0", "Seconds without progress before regrouping/nudging (0 = never)");
    g_cvHumansDisable = CreateConVar("xpm_autopilot_humans_off", "0", "1 = disable autopilot while a human survivor is alive");
    g_cvDebug = CreateConVar("xpm_autopilot_debug", "1", "Log autopilot decisions");
    AutoExecConfig(true, "xpm_autopilot");
    g_route = new ArrayList(4);
    HookEvent("round_start", Ev_RoundStart, EventHookMode_PostNoCopy);
    HookEvent("round_end", Ev_RoundEnd, EventHookMode_PostNoCopy);
    HookEvent("survival_round_start", Ev_SurvivalStart, EventHookMode_PostNoCopy);
    HookEvent("weapon_fire", Ev_DiagFire);
    HookEvent("player_hurt", Ev_DiagHurt);
    HookEvent("player_shoved", Ev_DiagShove);
    HookEvent("infected_death", Ev_DiagCommon);
    HookEvent("ability_use", Ev_DiagAbility);
    CreateTimer(10.0, Timer_Diag, _, TIMER_REPEAT);
    g_cvSurvDelay = CreateConVar("xpm_autopilot_survival_delay", "25.0", "Survival: seconds after round start before the bots start the round (0 = never)");
    RegServerCmd("xpm_autopilot_status", Cmd_Status);
    CreateTimer(1.0, Timer_Tick, _, TIMER_REPEAT);
    g_cvStuckSI = CreateConVar("xpm_autopilot_stuck_si", "20.0", "Remove a special infected bot that has not moved 64 units for this many seconds and is not holding a survivor (0 = never). The Director spawns a replacement.");
    CreateTimer(2.0, Timer_StuckSI, _, TIMER_REPEAT);
    g_cvHealItemsTeam = CreateConVar("xpm_autopilot_bot_heal_items_team", "64", "When the survivor team is larger than this, survivor BOTS carry no medkit/defib/ammo pack (slot 3) or pills/adrenaline (slot 4). Saves ~2 edicts per bot (0 = never strip)");
    CreateTimer(2.0, Timer_HealItems, _, TIMER_REPEAT);
}

// ---- Edict budget at 126 v 126 ---------------------------------------------------------------------------
// 2048 edicts is a hard engine limit. At 252 bots a census showed 1956 used: 248 players + 248 viewmodels
// (bots need viewmodel 0 to fire), ~380 infected claws/abilities, ~500 map entities, and 254 healing items
// carried by survivor bots. The game crashed with "ED_Alloc: no free edicts". Above the team-size threshold,
// survivor bots go without healing items; humans keep theirs.
Action Timer_HealItems(Handle t) {
    int limit = g_cvHealItemsTeam.IntValue;
    if (limit <= 0) return Plugin_Continue;
    int surv = 0;
    for (int c = 1; c <= MaxClients; c++) if (IsClientInGame(c) && GetClientTeam(c) == TEAM_SURVIVOR) surv++;
    if (surv <= limit) return Plugin_Continue;
    for (int c = 1; c <= MaxClients; c++) {
        if (!IsClientInGame(c) || !IsFakeClient(c) || GetClientTeam(c) != TEAM_SURVIVOR) continue;
        for (int slot = 3; slot <= 4; slot++) {
            int w = GetPlayerWeaponSlot(c, slot);
            if (w > MaxClients && IsValidEntity(w)) { RemovePlayerItem(c, w); RemoveEntity(w); }
        }
    }
    return Plugin_Continue;
}

// ---- Stuck special infected ---------------------------------------------------------------------------
// The game only relocates special infected that are far from the survivors (z_discard_range / z_discard_min_range).
// Infected stuck close to the survivors but unable to reach them are never culled. With 4 survivors that is
// rare; with 64 per side they pile up, every survivor keeps evaluating them as threats, and the server slows
// down (measured: 3.9x more visibility checks per tick, Director update 12x). Same outcome as the game's own cull:
// the bot is removed and the Director spawns a replacement where it can reach the survivors.

bool IsHoldingSurvivor(int c) {
    static const char props[][] = { "m_tongueVictim", "m_pounceVictim", "m_jockeyVictim", "m_pummelVictim", "m_carryVictim" };
    for (int i = 0; i < sizeof(props); i++) {
        if (HasEntProp(c, Prop_Send, props[i]) && GetEntPropEnt(c, Prop_Send, props[i]) > 0) return true;
    }
    return false;
}

bool TraceSkipSurvivors(int ent, int mask) {
    return !(ent >= 1 && ent <= MaxClients && IsClientInGame(ent) && GetClientTeam(ent) == TEAM_SURVIVOR);
}

Action Timer_StuckSI(Handle t) {
    float limit = g_cvStuckSI.FloatValue;
    float now = GetGameTime();
    for (int c = 1; c <= MaxClients; c++) {
        if (!IsClientInGame(c) || GetClientTeam(c) != 3 || !IsPlayerAlive(c) || !IsFakeClient(c) ||
            GetEntProp(c, Prop_Send, "m_zombieClass") == 8 || GetEntProp(c, Prop_Send, "m_isGhost") != 0) {
            g_siAnchorTime[c] = 0.0;
            continue;
        }
        float pos[3]; GetClientAbsOrigin(c, pos);
        if (g_siAnchorTime[c] == 0.0 || GetVectorDistance(pos, g_siAnchor[c]) > 64.0 || IsHoldingSurvivor(c)) {
            g_siAnchor[c] = pos; g_siAnchorTime[c] = now;
            continue;
        }
        if (limit > 0.0 && now - g_siAnchorTime[c] > limit) {
            g_siRemoved++;
            // diagnostics: nearest living survivor, and whether a shot from its eyes reaches the infected's chest
            int best = 0; float bd = 1.0e9;
            for (int s = 1; s <= MaxClients; s++) {
                if (!IsClientInGame(s) || GetClientTeam(s) != TEAM_SURVIVOR || !IsPlayerAlive(s)) continue;
                float sp[3]; GetClientAbsOrigin(s, sp); float d = GetVectorDistance(sp, pos);
                if (d < bd) { bd = d; best = s; }
            }
            int hit = -1; float frac = -1.0;
            if (best) {
                float eye[3], tgt[3]; GetClientEyePosition(best, eye); tgt = pos; tgt[2] += 40.0;
                Handle tr = TR_TraceRayFilterEx(eye, tgt, MASK_SHOT, RayType_EndPoint, TraceSkipSurvivors);
                hit = TR_GetEntityIndex(tr); frac = TR_GetFraction(tr); delete tr;
            }
            Dbg("stuck special infected %N removed after %.0f s at %.0f %.0f %.0f (total %d) nearest survivor %.0f u, shot trace frac %.2f hit %d%s, health %d",
                c, now - g_siAnchorTime[c], pos[0], pos[1], pos[2], g_siRemoved, bd, frac, hit, hit == c ? " (self)" : "", GetClientHealth(c));
            g_siAnchorTime[c] = 0.0;
            ForcePlayerSuicide(c);
        }
    }
    return Plugin_Continue;
}

public void OnMapStart() { g_route.Clear(); g_haveEnd = false; g_roundLive = false; g_survStarted = false; g_mapStart = GetEngineTime(); g_lastSurvTry = 0.0; CreateTimer(5.0, Timer_SurvivalWatch, _, TIMER_REPEAT | TIMER_FLAG_NO_MAPCHANGE); }


// Survival watchdog, independent of round_start/round_end ordering: once the map has run for
// xpm_autopilot_survival_delay seconds with a living survivor, start the round; retry every 10 s.
Action Timer_SurvivalWatch(Handle t) {
    if (!g_cvEnable.BoolValue || g_cvSurvDelay.FloatValue <= 0.0 || !IsSurvival()) return Plugin_Continue;
    float now = GetEngineTime();   // real time: game time starts again from zero on a map change
    // The round events are not always delivered after a restart (seen: third round of a map never started, the
    // server sat idle with 64 survivors and no infected). So also go by what is in the game: a started round
    // always has special infected alive. None for a whole delay period means the round is not running.
    static float lastInfected;
    bool infected = false;
    for (int c = 1; c <= MaxClients; c++) if (IsClientInGame(c) && GetClientTeam(c) == 3 && IsPlayerAlive(c)) { infected = true; break; }
    if (infected || lastInfected > now) lastInfected = now;
    if (g_survStarted && now - lastInfected < g_cvSurvDelay.FloatValue) return Plugin_Continue;
    if (now - g_mapStart < g_cvSurvDelay.FloatValue || now - g_lastSurvTry < 10.0) return Plugin_Continue;
    g_lastSurvTry = now; g_survival = true;
    StartSurvivalRound();
    return Plugin_Continue;
}
void Ev_RoundStart(Event e, const char[] n, bool b) { g_survival = IsSurvival(); g_survStarted = false;
    if (g_survival) { for (int i = 0; i <= MaxClients; i++) g_commanded[i] = false; g_roundLive = true; return; }
    for (int i = 0; i <= MaxClients; i++) g_commanded[i] = false; g_roundLive = true; g_doorClosed = false; g_bestFlow = 0.0; g_lastProgress = GetGameTime(); CreateTimer(3.0, Timer_BuildRoute); CreateTimer(15.0, Timer_OpenStartDoor, _, TIMER_FLAG_NO_MAPCHANGE); }

// All-bot teams never open the start saferoom door themselves while under MOVE commands.
Action Timer_OpenStartDoor(Handle t) {
    if (!g_cvEnable.BoolValue) return Plugin_Stop;
    int door = L4D_GetCheckpointFirst();
    if (door > 0) { AcceptEntityInput(door, "Unlock"); AcceptEntityInput(door, "Open"); Dbg("opened start saferoom door %d", door); }
    else Dbg("no start saferoom door found");
    return Plugin_Stop;
}
void Ev_RoundEnd(Event e, const char[] n, bool b) { g_roundLive = false; }
void Ev_SurvivalStart(Event e, const char[] n, bool b) { g_survStarted = true; Dbg("survival round started"); }

// Survival: the round starts on a map-invoked panic event (CDirectorSurvivalMode::OnMapInvokedPanicEventNonVirtual).
// The map's own button fires info_director PanicEvent; an all-bot team never presses it, so fire it ourselves.
void StartSurvivalRound() {
    int activator = -1;
    for (int c = 1; c <= MaxClients; c++) if (IsAliveSurvivor(c)) { activator = c; break; }
    int dir = FindEntityByClassname(-1, "info_director");
    if (dir == -1) { dir = CreateEntityByName("info_director"); if (dir != -1) { DispatchKeyValue(dir, "targetname", "xpm_director"); DispatchSpawn(dir); } }
    if (dir == -1 || activator == -1) { Dbg("survival: cannot start (director %d, activator %d)", dir, activator); return; }
    AcceptEntityInput(dir, "ForcePanicEvent", activator, activator);
    Dbg("survival: fired info_director %d ForcePanicEvent (activator %d)", dir, activator);
}

void Dbg(const char[] fmt, any ...) {
    if (!g_cvDebug.BoolValue) return;
    char buf[256]; VFormat(buf, sizeof(buf), fmt, 2);
    LogMessage("%s", buf); PrintToServer("[AUTOPILOT] %s", buf);
}

Action Timer_BuildRoute(Handle t) { BuildRoute(); return Plugin_Stop; }

void BuildRoute() {
    g_route.Clear(); g_haveEnd = false;
    ArrayList areas = new ArrayList();
    L4D_GetAllNavAreas(areas);
    float maxFlow = L4D2Direct_GetMapMaxFlowDistance();
    ArrayList pts = new ArrayList(4);
    float pos[3], v[4], bestRescueFlow = -1.0;
    for (int i = 0; i < areas.Length; i++) {
        Address a = areas.Get(i);
        float flow = L4D2Direct_GetTerrorNavAreaFlow(a);
        if (flow <= 0.0 || flow > maxFlow + 10.0) continue;
        L4D_GetNavAreaCenter(a, pos);
        v[0] = pos[0]; v[1] = pos[1]; v[2] = pos[2]; v[3] = flow;
        pts.PushArray(v);
        int spawn = L4D_GetNavArea_SpawnAttributes(a);
        bool inEnd = L4D_IsPositionInLastCheckpoint(pos);
        if (((spawn & NAV_SPAWN_RESCUE_VEHICLE) || inEnd) && flow > bestRescueFlow) { bestRescueFlow = flow; g_endPos = pos; g_haveEnd = true; }
    }
    delete areas;
    pts.SortCustom(SortByFlow);
    // one waypoint per ~300 flow units
    float next = 0.0;
    for (int i = 0; i < pts.Length; i++) {
        pts.GetArray(i, v);
        if (v[3] >= next) { g_route.PushArray(v); next = v[3] + 300.0; }
    }
    if (!g_haveEnd && pts.Length) { pts.GetArray(pts.Length - 1, v); g_endPos[0] = v[0]; g_endPos[1] = v[1]; g_endPos[2] = v[2]; g_haveEnd = true; }
    delete pts;
    Dbg("route built: %d waypoints, map flow %.0f, end at %.0f %.0f %.0f", g_route.Length, maxFlow, g_endPos[0], g_endPos[1], g_endPos[2]);
}

int SortByFlow(int i1, int i2, Handle arr, Handle h) {
    float a[4], b[4]; GetArrayArray(arr, i1, a); GetArrayArray(arr, i2, b);
    return a[3] < b[3] ? -1 : (a[3] > b[3] ? 1 : 0);
}

// left4dhooks may not know the mode yet at the first round_start, so also read mp_gamemode
bool IsSurvival() {
    if (L4D_GetGameModeType() == GAMEMODE_SURVIVAL) return true;
    char m[32]; FindConVar("mp_gamemode").GetString(m, sizeof(m));
    return StrEqual(m, "survival", false);
}

bool IsAliveSurvivor(int c) { return c > 0 && c <= MaxClients && IsClientInGame(c) && GetClientTeam(c) == TEAM_SURVIVOR && IsPlayerAlive(c); }
bool IsBusy(int c) {
    return GetEntProp(c, Prop_Send, "m_isIncapacitated") != 0 || GetEntPropEnt(c, Prop_Send, "m_pummelAttacker") > 0 ||
           GetEntPropEnt(c, Prop_Send, "m_carryAttacker") > 0 || GetEntPropEnt(c, Prop_Send, "m_pounceAttacker") > 0 ||
           GetEntPropEnt(c, Prop_Send, "m_tongueOwner") > 0 || GetEntPropEnt(c, Prop_Send, "m_jockeyAttacker") > 0;
}

bool TargetForFlow(float flow, float out[3]) {
    float v[4];
    for (int i = 0; i < g_route.Length; i++) {
        g_route.GetArray(i, v);
        if (v[3] >= flow) { out[0] = v[0]; out[1] = v[1]; out[2] = v[2]; return true; }
    }
    if (g_haveEnd) { out = g_endPos; return true; }
    return false;
}

Action Timer_Tick(Handle t) {
    if (!g_cvEnable.BoolValue || !g_roundLive || g_survival || g_route.Length == 0) return Plugin_Continue;   // survival: bots hold out with their own AI
    int alive = 0, inEnd = 0, humans = 0;
    int bots[MAXPLAYERS + 1]; int nb = 0;
    for (int c = 1; c <= MaxClients; c++) {
        if (!IsAliveSurvivor(c)) continue;
        alive++;
        if (L4D_IsInLastCheckpoint(c)) inEnd++;
        if (!IsFakeClient(c)) { humans++; continue; }
        bots[nb++] = c;
    }
    if (alive == 0) return Plugin_Continue;
    if (humans > 0 && g_cvHumansDisable.BoolValue) return Plugin_Continue;

    // everyone home -> close the saferoom door (ends the round)
    if (inEnd == alive && !g_doorClosed) {
        int door = L4D_GetCheckpointLast();
        if (door > 0) { AcceptEntityInput(door, "Close"); Dbg("all %d survivors in the end saferoom - closing door", alive); }
        g_doorClosed = true;
        for (int i = 0; i < nb; i++) ReleaseBot(bots[i]);
        return Plugin_Continue;
    }

    float now = GetGameTime();
    float lead = L4D2_GetFurthestSurvivorFlow();
    if (lead > g_bestFlow + 150.0) { g_bestFlow = lead; g_lastProgress = now; }
    float stalled = now - g_lastProgress;

    // alternate: 3 s pull forward, 2 s free AI (so bots still fight / revive)
    static int tick; tick++;
    bool pull = (tick % 5) < 3;
    float target[3];
    bool escape = L4D_IsFinaleEscapeInProgress();
    if (escape && g_haveEnd) target = g_endPos;
    else if (!TargetForFlow(lead + g_cvAhead.FloatValue, target)) return Plugin_Continue;

    // leaders = bots with highest flow that are not busy
    int leaders = g_cvLeaders.IntValue, used = 0, moved = 0;
    SortBotsByFlow(bots, nb);
    for (int i = 0; i < nb; i++) {
        int c = bots[i];
        if (IsBusy(c)) continue;
        bool isLeader = used < leaders || escape;
        if (isLeader) used++;
        bool homeRun = inEnd > 0 && inEnd >= alive / 2 && g_haveEnd && !L4D_IsInLastCheckpoint(c);   // most are home: everyone heads in
        if (homeRun) { MoveBot(c, g_endPos); moved++; }
        else if (pull && isLeader) { MoveBot(c, target); moved++; }
        else ReleaseBot(c);
    }

    if ((tick % 10) == 0) Dbg("progress: lead flow %.0f / %.0f, alive %d, in end %d, bots %d, moving %d, stalled %.0fs, target %.0f %.0f %.0f", lead, L4D2Direct_GetMapMaxFlowDistance(), alive, inEnd, nb, moved, stalled, target[0], target[1], target[2]);
    if (nb > 0 && stalled > g_cvStall.FloatValue && (tick % 10) == 0) StartNearbyEvent(bots[0]);
    float nudge = g_cvNudge.FloatValue;
    if (nudge > 0.0 && stalled > nudge && (tick % 15) == 0) Nudge(bots, nb, lead);
    return Plugin_Continue;
}

void SortBotsByFlow(int[] bots, int n) {
    float flow[MAXPLAYERS + 1];               // one native call per bot, then sort locally
    for (int i = 0; i < n; i++) flow[i] = L4D2Direct_GetFlowDistance(bots[i]);
    for (int i = 1; i < n; i++) {            // insertion sort, descending flow
        int c = bots[i]; float f = flow[i]; int j = i - 1;
        while (j >= 0 && flow[j] < f) { bots[j + 1] = bots[j]; flow[j + 1] = flow[j]; j--; }
        bots[j + 1] = c; flow[j + 1] = f;
    }
}

// Press the nearest usable button / start a finale near the lead bot.
void StartNearbyEvent(int leader) {
    if (leader <= 0) return;
    float lp[3]; GetClientAbsOrigin(leader, lp);
    int best = -1; float bestD = 900.0 * 900.0; char bestCls[32];
    static const char classes[][] = {"func_button", "func_button_timed", "trigger_finale", "func_rot_button"};
    for (int k = 0; k < sizeof(classes); k++) {
        int ent = -1;
        while ((ent = FindEntityByClassname(ent, classes[k])) != -1) {
            if (HasEntProp(ent, Prop_Data, "m_bLocked") && GetEntProp(ent, Prop_Data, "m_bLocked")) continue;
            float p[3]; GetEntPropVector(ent, Prop_Data, "m_vecAbsOrigin", p);
            if (p[0] == 0.0 && p[1] == 0.0 && p[2] == 0.0) GetEntPropVector(ent, Prop_Send, "m_vecOrigin", p);
            float d = GetVectorDistance(lp, p, true);
            if (d < bestD) { bestD = d; best = ent; strcopy(bestCls, sizeof(bestCls), classes[k]); }
        }
    }
    if (best == -1) { Dbg("stalled: no usable event entity near the lead bot"); return; }
    if (StrEqual(bestCls, "trigger_finale")) {
        AcceptEntityInput(best, "ForceFinaleStart", leader, leader);
        Dbg("stalled: starting finale (trigger_finale %d)", best);
    } else if (StrEqual(bestCls, "func_button_timed")) {
        AcceptEntityInput(best, "Enable"); AcceptEntityInput(best, "Use", leader, leader); AcceptEntityInput(best, "Press", leader, leader);
        Dbg("stalled: using timed button %d", best);
    } else {
        AcceptEntityInput(best, "Press", leader, leader); AcceptEntityInput(best, "Use", leader, leader);
        Dbg("stalled: pressing %s %d (%.0f units)", bestCls, best, SquareRoot(bestD));
    }
    g_lastProgress = GetGameTime() - g_cvStall.FloatValue + 10.0;   // give the event some time
}

// Long stall: bring stragglers to the leader and move the leader to the next waypoint.
void Nudge(int[] bots, int n, float lead) {
    if (n == 0) return;
    float lp[3]; GetClientAbsOrigin(bots[0], lp);
    int moved = 0;
    for (int i = 1; i < n; i++) {
        if (IsBusy(bots[i])) continue;
        if (L4D2Direct_GetFlowDistance(bots[i]) < lead - 1500.0) { TeleportEntity(bots[i], lp, NULL_VECTOR, NULL_VECTOR); moved++; }
    }
    float next[3];
    if (TargetForFlow(lead + 350.0, next) && !IsBusy(bots[0])) { next[2] += 10.0; TeleportEntity(bots[0], next, NULL_VECTOR, NULL_VECTOR); }
    Dbg("long stall: regrouped %d stragglers, nudged leader forward", moved);
    g_lastProgress = GetGameTime() - g_cvNudge.FloatValue + 30.0;
}

Action Cmd_Status(int args) {
    int alive = 0, inEnd = 0;
    for (int c = 1; c <= MaxClients; c++) if (IsAliveSurvivor(c)) { alive++; if (L4D_IsInLastCheckpoint(c)) inEnd++; }
    PrintToServer("[AUTOPILOT] route=%d lead=%.0f/%.0f alive=%d inEnd=%d stalled=%.0fs",
        g_route.Length, L4D2_GetFurthestSurvivorFlow(), L4D2Direct_GetMapMaxFlowDistance(), alive, inEnd, GetGameTime() - g_lastProgress);
    return Plugin_Handled;
}

// ---- Combat diagnostics (every 10 s): is the survivor team shooting, and at what? ----------------------
int g_dFire, g_dHurtSI, g_dDmgSI, g_dHurtSurv, g_dShoveSI, g_dCommon, g_dAbility;
bool IsSurvivorClient(int c) { return c >= 1 && c <= MaxClients && IsClientInGame(c) && GetClientTeam(c) == TEAM_SURVIVOR; }
bool IsSIClient(int c) { return c >= 1 && c <= MaxClients && IsClientInGame(c) && GetClientTeam(c) == 3; }
void Ev_DiagFire(Event e, const char[] n, bool b) { if (IsSurvivorClient(GetClientOfUserId(e.GetInt("userid")))) g_dFire++; }
void Ev_DiagHurt(Event e, const char[] n, bool b) {
    int v = GetClientOfUserId(e.GetInt("userid")), a = GetClientOfUserId(e.GetInt("attacker"));
    if (IsSIClient(v) && IsSurvivorClient(a)) { g_dHurtSI++; g_dDmgSI += e.GetInt("dmg_health"); }
    else if (IsSurvivorClient(v) && IsSIClient(a)) g_dHurtSurv++;
}
void Ev_DiagShove(Event e, const char[] n, bool b) { if (IsSIClient(GetClientOfUserId(e.GetInt("userid")))) g_dShoveSI++; }
void Ev_DiagCommon(Event e, const char[] n, bool b) { g_dCommon++; }
void Ev_DiagAbility(Event e, const char[] n, bool b) { g_dAbility++; }
Action Timer_Diag(Handle t) {
    int si = 0, siIdle = 0;
    for (int c = 1; c <= MaxClients; c++) if (IsSIClient(c) && IsPlayerAlive(c)) { si++; if (g_siAnchorTime[c] > 0.0 && GetGameTime() - g_siAnchorTime[c] > 10.0) siIdle++; }
    Dbg("DIAG 10s: survivor shots %d, hits on SI %d (%d dmg), SI hits on survivors %d, SI shoved %d, SI abilities %d, commons killed %d, SI alive %d (still >10 s: %d)",
        g_dFire, g_dHurtSI, g_dDmgSI, g_dHurtSurv, g_dShoveSI, g_dAbility, g_dCommon, si, siIdle);
    g_dFire = g_dHurtSI = g_dDmgSI = g_dHurtSurv = g_dShoveSI = g_dCommon = g_dAbility = 0;
    // what survivors hold
    StringMap held = new StringMap(); int noAmmo = 0, incap = 0, cmd = 0, surv = 0;
    for (int c = 1; c <= MaxClients; c++) {
        if (!IsSurvivorClient(c) || !IsPlayerAlive(c)) continue;
        surv++; if (g_commanded[c]) cmd++;
        if (GetEntProp(c, Prop_Send, "m_isIncapacitated")) incap++;
        int w = GetEntPropEnt(c, Prop_Send, "m_hActiveWeapon"); char cls[48] = "none";
        if (w > MaxClients && IsValidEntity(w)) { GetEntityClassname(w, cls, sizeof(cls)); if (GetEntProp(w, Prop_Send, "m_iClip1") <= 0) noAmmo++; }
        int k = 0; held.GetValue(cls, k); held.SetValue(cls, k + 1);
    }
    StringMapSnapshot snap = held.Snapshot(); char line[256], key[48]; line[0] = 0;
    for (int i = 0; i < snap.Length; i++) { snap.GetKey(i, key, sizeof(key)); int k; held.GetValue(key, k); Format(line, sizeof(line), "%s %s=%d", line, key, k); }
    int frozen = 0; for (int c = 1; c <= MaxClients; c++) if (IsSurvivorClient(c) && IsPlayerAlive(c) && GetEntPropFloat(c, Prop_Send, "m_flLaggedMovementValue") < 0.01) frozen++;
    ConVar sbStop = FindConVar("sb_stop");
    Dbg("DIAG survivors %d: holding%s; empty clip %d, incapacitated %d, under MOVE command %d, movement-frozen %d, sb_stop %d", surv, line, noAmmo, incap, cmd, frozen, sbStop ? sbStop.IntValue : -1);
    delete snap; delete held;
    // are the survivors real SurvivorBots, and do they move or turn?
    static float lastPos[MAXPLAYERS + 1][3], lastAng[MAXPLAYERS + 1][3];
    int sbClass = 0, moved = 0, turned = 0;
    for (int c = 1; c <= MaxClients; c++) {
        if (!IsSurvivorClient(c) || !IsPlayerAlive(c)) continue;
        char nc[32]; GetEntityNetClass(c, nc, sizeof(nc)); if (StrEqual(nc, "SurvivorBot")) sbClass++;
        float p[3], a[3]; GetClientAbsOrigin(c, p); GetClientEyeAngles(c, a);
        if (GetVectorDistance(p, lastPos[c]) > 32.0) moved++;
        if (FloatAbs(a[1] - lastAng[c][1]) > 5.0 || FloatAbs(a[0] - lastAng[c][0]) > 5.0) turned++;
        lastPos[c] = p; lastAng[c] = a;
    }
    Dbg("DIAG survivors: SurvivorBot class %d, moved >32u in 10 s %d, turned >5 deg %d", sbClass, moved, turned);
    return Plugin_Continue;
}
