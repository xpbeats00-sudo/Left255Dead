<#
  Left 255 Dead - join a server that has more than 32 player slots.

  Starts your own Left 4 Dead 2 with -insecure (VAC off), loads the client patch into it and connects.
  The patch only changes the running game in memory. Your Steam files are not modified.

  ONLY use this for servers you or your friends run. With -insecure the game cannot join VAC-secured servers,
  and you must never load the patch into a game that is running without -insecure.

  Usage:  Join-Left255Dead.bat                      (double-click, asks for the address)
          Join-Left255Dead.ps1 -Address 192.168.1.50:27015 [-Yes] [-Windowed]
#>
param(
    [string]$Address = '',
    [int]$Port = 27015,      # port used for the suggested address when -Address is not given
    [switch]$Yes,          # skip the confirmation question
    [switch]$Windowed      # borderless 1280x720 window instead of your normal video settings
)
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
function Say($m, $c = 'Gray') { Write-Host $m -ForegroundColor $c }

Write-Host ''
Write-Host '  LEFT 255 DEAD - join a big server' -ForegroundColor Red
Write-Host ''

# ---- the two patch files: prebuilt in a release zip, or built here from source ----
$dll = Join-Path $here 'xpm64_client.dll'
$inj = Join-Path $here 'xpm64_inject.exe'
if (-not (Test-Path $dll) -or -not (Test-Path $inj)) {
    Say '  The client patch is not built yet. Building it (needs Visual Studio 2022 Build Tools, C++)...'
    & (Join-Path $here 'build.ps1')
}

# ---- find the game ----
$steam = (Get-ItemProperty 'HKCU:\Software\Valve\Steam' -ErrorAction SilentlyContinue).SteamPath
if (-not $steam) { throw 'Steam was not found on this PC.' }
$steam = $steam -replace '/', '\'
$libs = @($steam)
$vdf = Join-Path $steam 'steamapps\libraryfolders.vdf'
if (Test-Path $vdf) {
    Select-String $vdf -Pattern '"path"\s+"([^"]+)"' | ForEach-Object { $libs += ($_.Matches[0].Groups[1].Value -replace '\\\\', '\') }
}
$game = $libs | ForEach-Object { Join-Path $_ 'steamapps\common\Left 4 Dead 2' } | Where-Object { Test-Path (Join-Path $_ 'left4dead2.exe') } | Select-Object -First 1
if (-not $game) { throw 'Left 4 Dead 2 is not installed in any Steam library on this PC.' }

if (Get-Process left4dead2 -ErrorAction SilentlyContinue) {
    throw 'Left 4 Dead 2 is already running. Close it first: the patch must only be loaded into a game started with -insecure.'
}

# ---- where to connect ----
if (-not $Address) {
    $lan = (Get-NetIPConfiguration | Where-Object { $_.IPv4DefaultGateway -and $_.NetAdapter.Status -eq 'Up' } | Select-Object -First 1).IPv4Address.IPAddress
    $def = if ($lan) { "$($lan):$Port" } else { '' }
    Say '  Server address. For a server on this PC use this PC''s network address, not 127.0.0.1.'
    $Address = Read-Host "  Address [$def]"
    if ([string]::IsNullOrWhiteSpace($Address)) { $Address = $def }
}
if ($Address -notmatch '^[A-Za-z0-9\.\-]+(:\d{1,5})?$') { throw "That does not look like a server address: $Address" }

if (-not $Yes) {
    Say ''
    Say '  This starts the game with VAC turned off (-insecure) and loads the Left 255 Dead client patch.' Yellow
    Say '  Use it only on servers you or your friends run.' Yellow
    if ((Read-Host '  Continue? (y/n) [y]') -match '^[nN]') { Say '  Cancelled.'; return }
}

$gameArgs = "-insecure -novid +connect $Address"
if ($Windowed) { $gameArgs = "-insecure -novid -windowed -noborder -w 1280 -h 720 +connect $Address" }
Start-Process -FilePath (Join-Path $game 'left4dead2.exe') -WorkingDirectory $game -ArgumentList $gameArgs
Say '  Game started, loading the patch...'
$result = & $inj $dll 120
if ($LASTEXITCODE -ne 0) { throw "The patch could not be loaded: $result" }
Say "  Patch loaded. Connecting to $Address" Green
Say "  Patch log: $env:TEMP\left255dead_client.log" DarkGray
