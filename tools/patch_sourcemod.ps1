# Left 255 Dead: on-disk byte patches that let SourceMod 1.12.0.7264 handle more than 101 player slots.
# Usage: patch_sourcemod.ps1 -ServerDir <folder with srcds.exe> [-Restore]
# Each patch is verified against the expected original bytes; mismatch = abort with no write.
# Originals are kept as <file>.orig. Re-running is idempotent (already-patched bytes are accepted).
param([Parameter(Mandatory = $true)][string]$ServerDir, [switch]$Restore)
$ErrorActionPreference = 'Stop'
$sm = Join-Path $ServerDir 'left4dead2\addons\sourcemod'

function HexBytes([string]$h) { [byte[]]($h -split ' ' | Where-Object { $_ } | ForEach-Object { [Convert]::ToByte($_, 16) }) }

# file -> list of @(fileOffset, expectHex, newHex, description)
$patches = @{
  "$sm\bin\sourcemod.2.l4d2.dll" = @(
    # PlayerManager::PlayerManager (FUN_1001e920): m_Players = new CPlayer[SM_MAXPLAYERS+1] (102 x 0xbc)
    @(0x1DD47, '68 EC 4A 00 00', '68 04 BC 00 00', 'operator new[] size 0x4aec -> 0xbc04 (256 CPlayer + cookie)'),
    @(0x1DD73, '6A 66 8D 70 04 C7 00 66 00 00 00 68 BC 00 00 00', 'E9 78 21 FF FF 90 90 90 90 90 90 90 90 90 90 90', 'jmp to cave (element count 256)'),
    # cave in int3 padding at 0x10010af0
    @(0xFEF0, 'CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC', '68 00 01 00 00 8D 70 04 C7 00 00 01 00 00 68 BC 00 00 00 E9 7B DE 00 00', 'cave: push 256; lea esi,[eax+4]; mov [eax],256; push 0xbc; jmp back'),
    # m_AuthQueue = new unsigned int[102]; memset(...,102*4)
    @(0x1DD8D, '68 98 01 00 00', '68 00 04 00 00', 'm_AuthQueue alloc 0x198 -> 0x400'),
    @(0x1DDA1, '68 98 01 00 00', '68 00 04 00 00', 'm_AuthQueue memset 0x198 -> 0x400'),
    # MsgListenerWrapper Intercept/Notify: _FillInPlayers(g_MsgPlayers[102] @0x100ab788, filter) copies GetRecipientCount()
    # entries -> with 252 clients a hooked SayText2 overruns core .data. Clamp the count to 101 (caves in int3 padding).
    @(0x4BC14, 'CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC', '83 F8 65 76 05 B8 65 00 00 00 8B F8 33 F6 3B F7 E9 41 24 FE FF', 'caveA: recipients = min(count,101)'),
    @(0x2E064, '8B F8 33 F6 3B F7', 'E9 AB DB 01 00 90', 'InterceptMessage -> caveA'),
    @(0x27558, 'CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC', '83 F8 65 76 05 B8 65 00 00 00 8B F8 33 F6 3B F7 E9 E6 6B 00 00', 'caveB: recipients = min(count,101)'),
    @(0x2E14D, '8B F8 33 F6 3B F7', 'E9 06 94 FF FF 90', 'NotifyMessage -> caveB')
  )
  "$sm\extensions\topmenus.ext.dll" = @(
    # TopMenu m_clients = malloc(sizeof(topmenu_player_t)=0x20 * (SM_MAXPLAYERS+1)) + memset; 3 sites -> 256 entries
    @(0x130F, '68 C0 0C 00 00', '68 00 20 00 00', 'TopMenu ctor malloc 0xcc0 -> 0x2000'),
    @(0x131C, '68 C0 0C 00 00', '68 00 20 00 00', 'TopMenu ctor memset 0xcc0 -> 0x2000'),
    @(0x3059, '68 C0 0C 00 00', '68 00 20 00 00', 'TopMenu OnClientConnected malloc -> 0x2000'),
    @(0x3066, '68 C0 0C 00 00', '68 00 20 00 00', 'TopMenu OnClientConnected memset -> 0x2000'),
    @(0x37FF, '68 C0 0C 00 00', '68 00 20 00 00', 'TopMenu init malloc -> 0x2000'),
    @(0x380C, '68 C0 0C 00 00', '68 00 20 00 00', 'TopMenu init memset -> 0x2000')
  )
  "$sm\extensions\sdktools.ext.2.l4d2.dll" = @(
    # SDKTools::OnClientDisconnecting (FUN_10013900) reads g_hTimerSpeaking[client] (102 entries, next global is a live
    # interface ptr) and resets [102][102] voice maps -> guard: client > 101 returns immediately.
    @(0xC38, 'CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC', '83 7C 24 04 65 77 0A 55 8B EC 6A FF E9 BC 20 01 00 C2 04 00', 'cave1: if (client>101) ret 4; else original prologue'),
    @(0x12D00, '55 8B EC 6A FF', 'E9 33 DF FE FF', 'OnClientDisconnecting -> cave1'),
    # OnClientSpeaking hook (0x10018c40) writes g_hTimerSpeaking[client] -> skip for client > 101
    @(0x1CAC4, 'CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC', '8B 01 56 FF 50 38 8D 70 01 83 FE 65 0F 87 D8 B5 FF FF E9 80 B5 FF FF', 'cave2: get client; if (client>101) exit'),
    @(0x18052, '8B 01 56 FF 50 38 8D 70 01', 'E9 6D 4A 00 00 90 90 90 90', 'OnClientSpeaking -> cave2')
  )
}
foreach ($file in $patches.Keys) {
  $orig = "$file.orig"
  if ($Restore) { if (Test-Path $orig) { Copy-Item $orig $file -Force; "restored $file" }; continue }
  if (-not (Test-Path $orig)) { Copy-Item $file $orig }
  $bytes = [IO.File]::ReadAllBytes($file)
  foreach ($p in $patches[$file]) {
    $off = $p[0]; $exp = HexBytes $p[1]; $new = HexBytes $p[2]
    $cur = $bytes[$off..($off + $exp.Length - 1)]
    if (-not (Compare-Object $cur $new -SyncWindow 0)) { "  already: $($p[3])"; continue }
    if (Compare-Object $cur $exp -SyncWindow 0) { throw "MISMATCH in $file @0x{0:X}: $($p[3])" -f $off }
    for ($i = 0; $i -lt $new.Length; $i++) { $bytes[$off + $i] = $new[$i] }
    "  patched: $($p[3])"
  }
  [IO.File]::WriteAllBytes($file, $bytes)
  "wrote $file"
}
