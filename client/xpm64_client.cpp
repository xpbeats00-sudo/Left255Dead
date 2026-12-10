// Left 255 Dead client patch: injected into your own left4dead2.exe so it can join servers with more than 32 slots.
// ONLY for -insecure / LAN play on servers you run. Never use it on VAC-secured servers: injecting into the game
// client there can get your Steam account VAC banned.
// Waits for engine.dll / client.dll to load and applies byte-verified in-memory patches.
// Steam files on disk are never modified.
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>

static FILE *g_log;
static void logf(const char *fmt, ...) {
    if (!g_log) return;
    SYSTEMTIME t; GetLocalTime(&t);
    fprintf(g_log, "%02d:%02d:%02d.%03d ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list ap; va_start(ap, fmt); vfprintf(g_log, fmt, ap); va_end(ap);
    fputc('\n', g_log); fflush(g_log);
}

struct xpm_patch {
    const char *module;
    uint32_t rva;
    uint8_t nbytes;
    uint8_t expect[16];
    uint8_t repl[16];
    const char *desc;
    bool done;
};

static xpm_patch g_patches[] = {
    // CClientState server-info handler (engine FUN_10055520): "Bad maxclients (%u) from server."
    //   0x100556a5: cmp eax,0x20 ; jg bad  ->  cmp eax,0x7f   (accept 1..127)
    {"engine.dll", 0x556a5, 3, {0x83, 0xF8, 0x20}, {0x83, 0xF8, 0x7F},
     "engine: client accepts maxclients up to 127 (was 32)", false},
    //   0x100556a8: jg bad (0F 8F EC 03 00 00) -> 6x NOP: no upper bound at all (engine limit is 255 anyway)
    {"engine.dll", 0x556a8, 6, {0x0F, 0x8F, 0xEC, 0x03, 0x00, 0x00}, {0x90, 0x90, 0x90, 0x90, 0x90, 0x90},
     "engine: client maxclients upper bound removed (64v64 needs 128+)", false},
#include "client_patches.inc"
};

static bool apply_patch(xpm_patch &p, uint8_t *base) {
    auto at = base + p.rva;
    if (!memcmp(at, p.repl, p.nbytes)) { logf("already applied: %s", p.desc); return true; }
    if (memcmp(at, p.expect, p.nbytes)) {
        char got[64] = {0};
        for (int i = 0; i < p.nbytes && i < 16; i++) sprintf(got + i * 3, "%02X ", at[i]);
        logf("BYTE MISMATCH (got %s), skipped: %s", got, p.desc);
        return true;  // don't retry
    }
    DWORD old;
    if (!VirtualProtect(at, p.nbytes, PAGE_EXECUTE_READWRITE, &old)) { logf("VirtualProtect failed: %s", p.desc); return true; }
    memcpy(at, p.repl, p.nbytes);
    VirtualProtect(at, p.nbytes, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, p.nbytes);
    logf("applied: %s", p.desc);
    return true;
}

static DWORD WINAPI worker(LPVOID) {
    const int n = sizeof(g_patches) / sizeof(g_patches[0]);
    for (int tries = 0; tries < 20 * 60 * 5; tries++) {  // up to 5 minutes
        int remaining = 0;
        for (int i = 0; i < n; i++) {
            if (g_patches[i].done) continue;
            auto base = (uint8_t *)GetModuleHandleA(g_patches[i].module);
            if (!base) { remaining++; continue; }
            g_patches[i].done = apply_patch(g_patches[i], base);
        }
        if (!remaining) { logf("all patches processed"); return 0; }
        Sleep(5);
    }
    logf("timeout waiting for modules");
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        { char p[MAX_PATH]; GetTempPathA(MAX_PATH, p); strcat_s(p, "left255dead_client.log"); g_log = fopen(p, "a"); }
        logf("xpm64_client loaded into pid %lu", GetCurrentProcessId());
        CreateThread(NULL, 0, worker, NULL, 0, NULL);
    }
    return TRUE;
}
