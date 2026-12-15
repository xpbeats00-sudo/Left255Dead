//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////     PLAYER CACHE (XPM64 Phase 3)     /////////////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// ============================================================================
// XPM64 Phase 3 Optimizations: Cached Player Lists
// ============================================================================
// These arrays cache the indices of alive players per team to avoid O(MaxClients)
// scans in OnGameFrame, TimerIDD, InfectedClassCap, etc. Invalidated on player
// connect/disconnect/death/team change/spawn.
// MAXPLAYERS is 255 in XPM64 builds, so these arrays are sized accordingly.
// This file is included AFTER all variable definitions (see Includes.sp).

int g_iAliveSurvivors[MAXPLAYERS + 1];
int g_iAliveSurvivorCount;
int g_iAliveInfected[MAXPLAYERS + 1];
int g_iAliveInfectedCount;
int g_iGatherClients[MAXPLAYERS + 1];       // Clients with g_iGatherLevel > 0
int g_iGatherClientCount;

// Infected class live counts (cached for InfectedClassCap)
// Indexed by infected class ID (SMOKER=1 .. CHARGER=6)
int g_iLiveInfectedClassCount[9];  // 0..8, using 1..6

// Cache validity flags
bool g_bPlayerCacheValid;

/// Invalidate the cached player lists. Call on player connect/disconnect/death/spawn/team change.
void InvalidatePlayerCache()
{
    g_bPlayerCacheValid = false;
}

/// Rebuild cached player lists if invalid. O(MaxClients), at most once per game tick.
/// The lists are never kept across ticks: the invalidation events do not cover every way a player can leave
/// (a map change threw "Client N is not connected" 70 times from OnGameFrame with a list kept from the old map).
int g_iPlayerCacheTick = -1;

void RebuildPlayerCacheIfNeeded()
{
    int iTick = GetGameTickCount();
    if (g_bPlayerCacheValid && g_iPlayerCacheTick == iTick)
        return;

    g_iPlayerCacheTick = iTick;

    g_iAliveSurvivorCount = 0;
    g_iAliveInfectedCount = 0;
    g_iGatherClientCount = 0;
    for (int i = 1; i <= 8; i++)
        g_iLiveInfectedClassCount[i] = 0;

    for (int i = 1; i <= MaxClients; i++)
    {
        if (!IsClientInGame(i))
            continue;

        if (IsPlayerAlive(i))
        {
            if (g_iClientTeam[i] == TEAM_SURVIVORS)
            {
                g_iAliveSurvivors[g_iAliveSurvivorCount++] = i;
            }
            else if (g_iClientTeam[i] == TEAM_INFECTED)
            {
                g_iAliveInfected[g_iAliveInfectedCount++] = i;
                if (g_iInfectedCharacter[i] >= 1 && g_iInfectedCharacter[i] <= 6 && !g_bIsGhost[i])
                {
                    g_iLiveInfectedClassCount[g_iInfectedCharacter[i]]++;
                }
            }
        }

        if (g_iGatherLevel[i] > 0)
        {
            g_iGatherClients[g_iGatherClientCount++] = i;
        }
    }

    g_bPlayerCacheValid = true;
}

/// Get cached count of alive survivors.
int GetAliveSurvivorCount()
{
    RebuildPlayerCacheIfNeeded();
    return g_iAliveSurvivorCount;
}

/// Get cached count of alive infected.
int GetAliveInfectedCount()
{
    RebuildPlayerCacheIfNeeded();
    return g_iAliveInfectedCount;
}

/// Get cached live count for a specific infected class (1..6).
int GetLiveInfectedClassCount(int iClass)
{
    RebuildPlayerCacheIfNeeded();
    if (iClass >= 1 && iClass <= 6)
        return g_iLiveInfectedClassCount[iClass];
    return 0;
}

/// Increment live count for an infected class (call on spawn/class change).
void IncLiveInfectedClassCount(int iClass)
{
    if (iClass >= 1 && iClass <= 6)
        g_iLiveInfectedClassCount[iClass]++;
}

/// Decrement live count for an infected class (call on death/class change).
void DecLiveInfectedClassCount(int iClass)
{
    if (iClass >= 1 && iClass <= 6 && g_iLiveInfectedClassCount[iClass] > 0)
        g_iLiveInfectedClassCount[iClass]--;
}