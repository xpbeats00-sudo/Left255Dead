// client.dll patches (added as crashes are found). Format matches xpm_patch.
// client.dll sha 4d01ed9f...d52d, Ghidra image base 0x10000000 (RVA = addr - 0x10000000).

// Survival/goal timer HUD (FUN_102c4ba0): V_snwprintf(wchar buf[16] @ebp-0x24, 0x20 /*chars*/, "%02d:%02d.%02d")
// can write 64 bytes into the 32-byte buffer -> STATUS_STACK_BUFFER_OVERRUN on join with >32 slots.
//   0x102c4caa: push 0x20 -> push 0x10 (buffer's real length in wchar_t)
{"client.dll", 0x2c4caa, 2, {0x6A, 0x20}, {0x6A, 0x10},
 "client: goal timer HUD snwprintf limited to its 16-wchar buffer", false},

// C_PlayerResource::UpdatePlayerName (FUN_1008ab10) and its all-slots loop (FUN_1008abd0) keep names for
// slots 1..32 only and call the fatal Error("UpdatePlayerName with bogus slot %d") above that.
// Skip the Error call (FF 15 <reloc> -> EB 04 jmp over the import address): slots > 32 are just not cached here.
{"client.dll", 0x8abaf, 2, {0xFF, 0x15}, {0xEB, 0x04},
 "client: UpdatePlayerName slot>32 no longer fatal (single)", false},
{"client.dll", 0x8ac7e, 2, {0xFF, 0x15}, {0xEB, 0x04},
 "client: UpdatePlayerName slot>32 no longer fatal (loop)", false},

// Client-side g_bMovementOptimizations (client.dll .data 0x106d6530, read-only uses: cmp byte [..],0).
// CGameMovement::GetPointContentsCached (FUN_100fe810) indexes [MAX_PLAYERS=32][3] caches by entindex ->
// for the local player in slot > 32 it overwrites later g_GameMovement members (crash at client+0x229dc7).
{"client.dll", 0x6d6530, 1, {0x01}, {0x00},
 "client: g_bMovementOptimizations off (32-player point-contents cache)", false},
