// Left 255 Dead - entity guard
//
// The engine has 2048 entity slots and exits ("ED_Alloc: no free edicts") when they run out. In a big lobby a
// fire or a wall of gunfire can kill a whole horde at once: the dead and burning common infected stay around
// as entities for several seconds while the director, which only counts living ones, spawns replacements.
// At 64 v 64 survival that took the server from 600 free slots to 12 in about ten seconds.
//
// This plugin watches the free slot count a few times a second and, only while it is low, removes common
// infected that are already dead or dying, then ones that are on fire, and as a last resort living ones above
// z_common_limit. It never changes z_common_limit and does nothing while there is room.
//
//   l255d_entityguard           1    0 = off
//   l255d_entityguard_low       250  free slots below which dead/dying/burning commons are removed
//   l255d_entityguard_critical  150  free slots below which new commons are refused and living ones above
//                                    z_common_limit are removed
//   l255d_entityguard_stats          print counters

#pragma semicolon 1
#pragma newdecls required

#include <sourcemod>
#include <sdktools>
#include <sdkhooks>

#define FL_ONFIRE_BIT (1 << 24)
#define MAX_COMMONS 2048

public Plugin myinfo = {
    name = "Left 255 Dead entity guard",
    author = "Left255Dead",
    description = "Removes dead and dying common infected when entity slots run low",
    version = "1.0",
    url = "https://github.com/xpbeats00-sudo/Left255Dead"
};

ConVar g_cvEnable, g_cvLow, g_cvCritical, g_cvCommonLimit;
int g_removedDead, g_removedBurning, g_removedLiving, g_refused, g_passes, g_lowestFree = 99999;
int g_freeNow = 99999;   // free slots at the last count, lowered by every entity created since
float g_nextLog;

public void OnPluginStart() {
    g_cvEnable = CreateConVar("l255d_entityguard", "1", "Remove dead and dying common infected when free entity slots run low (0 = off)");
    g_cvLow = CreateConVar("l255d_entityguard_low", "250", "Free entity slots below which dead, dying and burning common infected are removed");
    g_cvCritical = CreateConVar("l255d_entityguard_critical", "150", "Free entity slots below which new common infected are refused and living ones above z_common_limit are removed");
    g_cvCommonLimit = FindConVar("z_common_limit");
    RegAdminCmd("l255d_entityguard_stats", Cmd_Stats, ADMFLAG_ROOT, "Print entity guard counters");
    CreateTimer(0.2, Timer_Guard, _, TIMER_REPEAT);
}

public void OnMapStart() {
    g_lowestFree = 99999;
    g_nextLog = 0.0;
}

// The timer below is too slow for the worst case: a horde can take 200 slots inside one 0.2 s pass. So while the
// count is under the critical mark, a common infected that is just being created is removed before it spawns.
public void OnEntityCreated(int entity, const char[] classname) {
    if (entity <= MaxClients || entity >= 2048) {
        return;
    }

    g_freeNow--;

    if (g_freeNow < g_cvCritical.IntValue && g_cvEnable.BoolValue && StrEqual(classname, "infected")) {
        SDKHook(entity, SDKHook_SpawnPost, OnCommonSpawnPost);
    }
}

void OnCommonSpawnPost(int entity) {
    if (IsValidEntity(entity)) {
        RemoveEntity(entity);
        g_refused++;
    }
}

// GetEntityCount() is the highest slot the engine has handed out so far, not how many are in use, so count the
// slots that hold no entity right now.
int FreeSlots() {
    int max = GetMaxEntities(), n = 0;

    for (int i = MaxClients + 1; i < max; i++) {
        if (!IsValidEdict(i)) {
            n++;
        }
    }

    return n;
}

Action Cmd_Stats(int client, int args) {
    ReplyToCommand(client, "[L255D] entity guard: free now %d, lowest this map %d, passes %d, removed dead/dying %d, burning %d, living %d, new commons refused %d",
        FreeSlots(), g_lowestFree == 99999 ? -1 : g_lowestFree, g_passes, g_removedDead, g_removedBurning, g_removedLiving, g_refused);
    return Plugin_Handled;
}

Action Timer_Guard(Handle timer) {
    int free = FreeSlots();
    g_freeNow = free;
    if (free < g_lowestFree) {
        g_lowestFree = free;
    }

    int low = g_cvLow.IntValue;
    if (!g_cvEnable.BoolValue || free >= low) {
        return Plugin_Continue;
    }

    // sort the common infected into dead/dying, burning and living
    static int dead[MAX_COMMONS], burning[MAX_COMMONS], living[MAX_COMMONS];
    int nDead = 0, nBurning = 0, nLiving = 0;
    int ent = -1;

    while ((ent = FindEntityByClassname(ent, "infected")) != -1) {
        if (!IsValidEntity(ent)) {
            continue;
        }

        if (GetEntProp(ent, Prop_Data, "m_lifeState") != 0) {
            if (nDead < MAX_COMMONS) dead[nDead++] = ent;
        } else if (GetEntityFlags(ent) & FL_ONFIRE_BIT) {
            if (nBurning < MAX_COMMONS) burning[nBurning++] = ent;
        } else {
            if (nLiving < MAX_COMMONS) living[nLiving++] = ent;
        }
    }

    // free slots we want back: up to the low mark plus some room, so the guard does not run every pass
    int want = (low + 100) - free;
    int rDead = 0, rBurning = 0, rLiving = 0;

    for (int i = 0; i < nDead && want > 0; i++, want--) {
        RemoveEntity(dead[i]);
        rDead++;
    }

    for (int i = 0; i < nBurning && want > 0; i++, want--) {
        RemoveEntity(burning[i]);
        rBurning++;
    }

    if (free + rDead + rBurning < g_cvCritical.IntValue && g_cvCommonLimit != null) {
        // still critical: living commons beyond the configured limit should not exist; remove the newest of them
        int excess = nLiving - g_cvCommonLimit.IntValue;

        for (int i = nLiving - 1; i >= 0 && excess > 0 && want > 0; i--, excess--, want--) {
            RemoveEntity(living[i]);
            rLiving++;
        }
    }

    g_passes++;
    g_removedDead += rDead;
    g_removedBurning += rBurning;
    g_removedLiving += rLiving;

    float now = GetGameTime();
    if (now >= g_nextLog) {
        g_nextLog = now + 2.0;
        PrintToServer("[L255D] entity guard: %d free slots; commons dead/dying %d, burning %d, living %d; removed %d + %d + %d",
            free, nDead, nBurning, nLiving, rDead, rBurning, rLiving);
    }

    return Plugin_Continue;
}
