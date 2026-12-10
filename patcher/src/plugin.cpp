// Left 255 Dead - server patch plugin (Valve Server Plugin, loaded through addons/left255dead.vdf).
//
// Runs next to the official L4DToolZ release (https://github.com/lakwsh/l4dtoolz), which provides
// sv_setmax / sv_maxplayers. This plugin:
//   * applies the >32-player engine and game patches in l255d_patch.cpp (string tables, per-player
//     arrays, crash fixes, CPU placement, tick rate, bot performance options),
//   * lifts the 32-client upper bound of L4DToolZ's sv_setmax / sv_maxplayers cvars,
//   * keeps the match title's GetTotalNumPlayersSupported at 255 (L4DToolZ writes its own 32-player
//     version whenever sv_maxplayers changes, so the slot is re-checked every frame).
// Load order: addons/*.vdf load alphabetically, so l4dtoolz.vdf loads before left255dead.vdf.
#include <windows.h>
#include <stdint.h>
#include "eiface.h"
#include "iserverplugin.h"
#include "tier1/tier1.h"
#include "tier1/convar.h"
#include "l255d_patch.h"

static ICvar *s_cvar;
static uintptr_t *s_titleSlot;      // match title vtable slot GetTotalNumPlayersSupported
static uintptr_t s_titleOrig;

static int __fastcall TotalPlayersSupported255(void *, void *) { return 255; }

static void write_ptr(uintptr_t *slot, uintptr_t val) {
    DWORD old;
    if (!slot || !VirtualProtect(slot, sizeof(uintptr_t), PAGE_EXECUTE_READWRITE, &old)) return;
    *slot = val;
    VirtualProtect(slot, sizeof(uintptr_t), old, &old);
}

// ConVar keeps "has max" at byte 0x3C (same layout L4DToolZ itself relies on).
static void lift_max(const char *name) {
    ConVar *v = s_cvar ? s_cvar->FindVar(name) : NULL;
    if (!v) { Msg("[L255D] %s not found - is L4DToolZ installed?\n", name); return; }
    ((bool *)v)[0x3C] = false;
    Msg("[L255D] %s: 32-client cap lifted\n", name);
}

class Left255Dead : public IServerPluginCallbacks {
public:
    virtual bool Load(CreateInterfaceFn interfaceFactory, CreateInterfaceFn gameServerFactory) {
        ConnectTier1Libraries(&interfaceFactory, 1);
        s_cvar = (ICvar *)interfaceFactory(CVAR_INTERFACE_VERSION, NULL);
        ConVar_Register(0);
        xpm64_apply_all(interfaceFactory);
        xpm64_set_interfaces(interfaceFactory, gameServerFactory);
        lift_max("sv_setmax");
        lift_max("sv_maxplayers");
        // IMatchFramework -> GetMatchTitle() (vtable index 8) -> title vtable index 4 = GetTotalNumPlayersSupported
        auto match = (uintptr_t **)interfaceFactory("MATCHFRAMEWORK_001", NULL);
        if (match) {
            auto title = ((uintptr_t **(*)(void))match[0][8])();
            if (title) { s_titleSlot = &title[0][4]; s_titleOrig = *s_titleSlot; }
        }
        Msg("[L255D] Left 255 Dead patch plugin loaded\n");
        return true;
    }
    virtual void Unload(void) {
        if (s_titleSlot) write_ptr(s_titleSlot, s_titleOrig);
        xpm64_remove_all();
        ConVar_Unregister();
        DisconnectTier1Libraries();
    }
    virtual void Pause(void) {}
    virtual void UnPause(void) {}
    virtual const char *GetPluginDescription() { return "Left 255 Dead patch plugin (255 players for L4D2)"; }
    virtual void LevelInit(char const *) {}
    virtual void ServerActivate(edict_t *pEdictList, int, int) { xpm64_level_start(pEdictList); }
    virtual void GameFrame(bool) {
        if (s_titleSlot && *s_titleSlot != (uintptr_t)&TotalPlayersSupported255) write_ptr(s_titleSlot, (uintptr_t)&TotalPlayersSupported255);
        xpm64_game_frame();
    }
    virtual void LevelShutdown(void) {}
    virtual void ClientActive(edict_t *) {}
    virtual void ClientDisconnect(edict_t *) {}
    virtual void ClientPutInServer(edict_t *, char const *) {}
    virtual void SetCommandClient(int) {}
    virtual void ClientSettingsChanged(edict_t *) {}
    virtual PLUGIN_RESULT ClientConnect(bool *, edict_t *, const char *, const char *, char *, int) { return PLUGIN_CONTINUE; }
    virtual PLUGIN_RESULT ClientCommand(edict_t *, const CCommand &) { return PLUGIN_CONTINUE; }
    virtual PLUGIN_RESULT NetworkIDValidated(const char *, const char *) { return PLUGIN_CONTINUE; }
    virtual void OnQueryCvarValueFinished(QueryCvarCookie_t, edict_t *, EQueryCvarValueStatus, const char *, const char *) {}
};

static Left255Dead g_plugin;
EXPOSE_SINGLE_INTERFACE_GLOBALVAR(Left255Dead, IServerPluginCallbacks, INTERFACEVERSION_ISERVERPLUGINCALLBACKS, g_plugin);
