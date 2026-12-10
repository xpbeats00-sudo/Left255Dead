// Waits for left4dead2.exe and loads xpm64_client.dll into it (LoadLibraryA via CreateRemoteThread).
// Usage: xpm64_inject.exe <full path to xpm64_client.dll> [timeout_seconds]
#include <windows.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static DWORD find_pid(const char *exe) {
    DWORD pid = 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32 pe = {sizeof(pe)};
    if (Process32First(snap, &pe)) {
        do { if (!_stricmp(pe.szExeFile, exe)) pid = pe.th32ProcessID; } while (Process32Next(snap, &pe));
    }
    CloseHandle(snap);
    return pid;
}

int main(int argc, char **argv) {
    if (argc < 2) { printf("usage: xpm64_inject <dll> [timeout]\n"); return 2; }
    const char *dll = argv[1];
    int timeout = argc > 2 ? atoi(argv[2]) : 120;
    DWORD pid = 0;
    for (int i = 0; i < timeout * 100 && !(pid = find_pid("left4dead2.exe")); i++) Sleep(10);
    if (!pid) { printf("left4dead2.exe not found\n"); return 1; }
    HANDLE h = OpenProcess(PROCESS_ALL_ACCESS, FALSE, pid);
    if (!h) { printf("OpenProcess failed %lu\n", GetLastError()); return 1; }
    size_t len = strlen(dll) + 1;
    void *mem = VirtualAllocEx(h, NULL, len, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    WriteProcessMemory(h, mem, dll, len, NULL);
    auto ll = (LPTHREAD_START_ROUTINE)GetProcAddress(GetModuleHandleA("kernel32.dll"), "LoadLibraryA");
    HANDLE t = CreateRemoteThread(h, NULL, 0, ll, mem, 0, NULL);
    if (!t) { printf("CreateRemoteThread failed %lu\n", GetLastError()); return 1; }
    WaitForSingleObject(t, 10000);
    DWORD code = 0; GetExitCodeThread(t, &code);
    printf("injected into pid %lu (module 0x%08lx)\n", pid, code);
    return code ? 0 : 1;
}
