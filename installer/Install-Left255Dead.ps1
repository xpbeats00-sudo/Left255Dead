<#
  Left 255 Dead installer - sets up or patches a Left 4 Dead 2 dedicated server (Windows) for 255 player slots.

  Every step is safe to re-run. Downloads come only from the official sources, at the versions this project
  is tested with:
    * Valve SteamCMD + L4D2 Dedicated Server (app 222860, anonymous login)  - only if no server is found
    * Metamod:Source 1.12.0-dev+1231, SourceMod 1.12.0.7264                 - alliedmods.net
    * L4DToolZ (latest release)                                             - github.com/lakwsh/l4dtoolz
    * Left4DHooks (pinned commit)                                           - github.com/SilvDev/Left4DHooks
  Then installs the Left 255 Dead patch plugin, patches SourceMod for >101 slots, compiles the project's
  plugins with MAXPLAYERS 256, writes configs and a launcher.

  Usage:  Install-Left255Dead.bat                 (double-click, asks for the folder)
          Install-Left255Dead.ps1 -ServerDir D:\L4D2Server [-Slots 132] [-BotsPerTeam 64] [-Yes]
#>
param(
    [string]$ServerDir = '',
    [int]$Slots = 132,
    [int]$BotsPerTeam = 64,      # survivor bots; written to cfg\sourcemod\abm.cfg only when that file does not exist yet
    [switch]$Yes,                 # don't ask questions, accept defaults
    [switch]$SkipDownloads        # only install from what's already present (offline re-patch)
)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$Repo = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)

# ---- pinned versions ----
$MM_URL   = 'https://mms.alliedmods.net/mmsdrop/1.12/mmsource-1.12.0-git1231-windows.zip'
$SM_URL   = 'https://sm.alliedmods.net/smdrop/1.12/sourcemod-1.12.0-git7264-windows.zip'
$L4DH_URL = 'https://github.com/SilvDev/Left4DHooks/archive/7672bdefc4e03a693ae7fdc06e470df41b4cc069.zip'
$STEAMCMD_URL = 'https://steamcdn-a.akamaihd.net/client/installer/steamcmd.zip'

function Say($m, $c = 'Gray') { Write-Host $m -ForegroundColor $c }
function Step($n, $m) { Write-Host ''; Write-Host "[$n] $m" -ForegroundColor Red }
function Ok($m) { Write-Host "    OK  $m" -ForegroundColor Green }
function Ask($q, $def) { if ($Yes) { return $def }; $a = Read-Host "$q [$def]"; if ([string]::IsNullOrWhiteSpace($a)) { $def } else { $a } }
function Fetch($url, $dest) {
    if ($SkipDownloads) { throw "Download needed ($url) but -SkipDownloads was given." }
    Say "    downloading $url"
    Invoke-WebRequest -Uri $url -OutFile $dest -UseBasicParsing
}
function Unzip($zip, $dest) { Expand-Archive -Path $zip -DestinationPath $dest -Force }

Clear-Host
Write-Host @'

   _          __ _     ___  ___  ___   ___                _
  | |   ___  / _| |_  |_  )| __|| __| |   \  ___  __ _  __| |
  | |__/ -_)|  _|  _|  / / |__ \|__ \ | |) |/ -_)/ _` |/ _` |
  |____\___||_|  \__| /___||___/|___/ |___/ \___|\__,_|\__,_|

          255 players. One server. Open source.
'@ -ForegroundColor Red

# ---------------------------------------------------------------------------------------------
Step 1 'Server folder'
if (-not $ServerDir) { $ServerDir = Ask 'Where is (or where should we install) the L4D2 dedicated server?' 'C:\Left255Dead\server' }
$ServerDir = [IO.Path]::GetFullPath($ServerDir)
$game = Join-Path $ServerDir 'left4dead2'
$tmp = Join-Path $env:TEMP 'left255dead-install'; New-Item -ItemType Directory -Force $tmp | Out-Null

if (Test-Path (Join-Path $ServerDir 'srcds.exe')) {
    Ok "found an existing server in $ServerDir"
} else {
    Say "    no srcds.exe in $ServerDir - installing the Left 4 Dead 2 Dedicated Server with SteamCMD (about 10 GB)."
    if ((Ask 'Continue? (y/n)' 'y') -notmatch '^[yY]') { throw 'Cancelled.' }
    $steamcmd = Join-Path (Split-Path $ServerDir) 'steamcmd'
    if (-not (Test-Path "$steamcmd\steamcmd.exe")) {
        New-Item -ItemType Directory -Force $steamcmd | Out-Null
        Fetch $STEAMCMD_URL "$tmp\steamcmd.zip"; Unzip "$tmp\steamcmd.zip" $steamcmd
    }
    # L4D2 DS needs the Windows platform first, then a validate pass (known SteamCMD quirk for app 222860).
    & "$steamcmd\steamcmd.exe" +force_install_dir $ServerDir +login anonymous +@sSteamCmdForcePlatformType windows +app_update 222860 validate +quit
    if (-not (Test-Path (Join-Path $ServerDir 'srcds.exe'))) { throw 'SteamCMD did not install the server. Run the installer again (SteamCMD sometimes needs two passes).' }
    Ok 'Left 4 Dead 2 Dedicated Server installed'
}

# ---------------------------------------------------------------------------------------------
Step 2 'Metamod:Source + SourceMod (pinned builds)'
$smBin = Join-Path $game 'addons\sourcemod\bin\sourcemod.2.l4d2.dll'
if (Test-Path (Join-Path $game 'addons\metamod\bin\metamod.2.l4d2.dll')) { Ok 'Metamod:Source already installed' }
else { Fetch $MM_URL "$tmp\mm.zip"; Unzip "$tmp\mm.zip" $game; Ok 'Metamod:Source 1.12.0-dev+1231 installed' }
if (Test-Path $smBin) { Ok 'SourceMod already installed' }
else { Fetch $SM_URL "$tmp\sm.zip"; Unzip "$tmp\sm.zip" $game; Ok 'SourceMod 1.12.0.7264 installed' }
# Metamod loader file for L4D2 (the MM zip ships one per game; make sure addons\metamod.vdf exists)
$mmVdf = Join-Path $game 'addons\metamod.vdf'
if (-not (Test-Path $mmVdf)) { Set-Content $mmVdf "`"Plugin`"`r`n{`r`n`t`"file`"`t`"../left4dead2/addons/metamod/bin/server`"`r`n}" -Encoding ascii }

# ---------------------------------------------------------------------------------------------
Step 3 'L4DToolZ (slot unlock, by lakwsh)'
if (Test-Path (Join-Path $game 'addons\l4dtoolz.dll')) { Ok 'L4DToolZ already installed' }
else {
    $rel = Invoke-RestMethod 'https://api.github.com/repos/lakwsh/l4dtoolz/releases/latest' -UseBasicParsing
    $asset = $rel.assets | Where-Object { $_.name -match 'win|windows' -and $_.name -match '\.zip$' } | Select-Object -First 1
    if (-not $asset) { $asset = $rel.assets | Where-Object { $_.name -match '\.zip$' } | Select-Object -First 1 }
    Fetch $asset.browser_download_url "$tmp\l4dtoolz.zip"
    Unzip "$tmp\l4dtoolz.zip" "$tmp\l4dtoolz"
    $dll = Get-ChildItem "$tmp\l4dtoolz" -Recurse -Filter 'l4dtoolz.dll' | Select-Object -First 1
    Copy-Item $dll.FullName (Join-Path $game 'addons\l4dtoolz.dll') -Force
    Set-Content (Join-Path $game 'addons\l4dtoolz.vdf') "`"Plugin`"`r`n{`r`n`t`"file`"`t`"addons/l4dtoolz`"`r`n}" -Encoding ascii
    Ok "L4DToolZ $($rel.tag_name) installed"
}

# ---------------------------------------------------------------------------------------------
Step 4 'Left 255 Dead patch plugin'
$built = @("$Repo\patcher\Release\left255dead.dll", "$PSScriptRoot\left255dead.dll") | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $built) {
    Say '    left255dead.dll is not built yet - building it now (needs Visual Studio 2022 Build Tools, C++).'
    & "$Repo\patcher\build.ps1"
    $built = "$Repo\patcher\Release\left255dead.dll"
}
Copy-Item $built (Join-Path $game 'addons\left255dead.dll') -Force
Set-Content (Join-Path $game 'addons\left255dead.vdf') "`"Plugin`"`r`n{`r`n`t`"file`"`t`"addons/left255dead`"`r`n}" -Encoding ascii
Ok 'left255dead.dll + left255dead.vdf installed'

# ---------------------------------------------------------------------------------------------
Step 5 'SourceMod patches for more than 101 slots'
& "$Repo\tools\patch_sourcemod.ps1" -ServerDir $ServerDir
Ok 'SourceMod patched (originals kept as .orig)'

# ---------------------------------------------------------------------------------------------
Step 6 'Plugins (compiled with MAXPLAYERS 256)'
$scripting = Join-Path $game 'addons\sourcemod\scripting'
$spcomp = Join-Path $scripting 'spcomp.exe'
$inc = Join-Path $tmp 'include'; New-Item -ItemType Directory -Force $inc | Out-Null
Copy-Item (Join-Path $scripting 'include\*') $inc -Recurse -Force
(Get-Content "$inc\clients.inc") -replace '#define MAXPLAYERS\s+\d+', '#define MAXPLAYERS 256' | Set-Content "$inc\clients.inc"
if (-not (Test-Path "$tmp\l4dh")) { Fetch $L4DH_URL "$tmp\l4dh.zip"; Unzip "$tmp\l4dh.zip" "$tmp\l4dh" }
$l4dh = Get-ChildItem "$tmp\l4dh" -Directory | Select-Object -First 1
Copy-Item "$($l4dh.FullName)\sourcemod\*" (Join-Path $game 'addons\sourcemod') -Recurse -Force   # gamedata, includes, translations
Copy-Item "$($l4dh.FullName)\sourcemod\scripting\include\*" $inc -Recurse -Force
$plugins = [ordered]@{
    'left4dhooks'   = "$($l4dh.FullName)\sourcemod\scripting\left4dhooks.sp"
    'abm'           = "$Repo\AnyBotManager\ABM-master\addons\sourcemod\scripting\abm.sp"
    'xpmod'         = "$Repo\XPMod-master\xpmod.sp"
    'xpm_dashboard' = "$Repo\dashboard\plugin\xpm_dashboard.sp"
    'xpm_autopilot' = "$Repo\server\plugins\xpm_autopilot.sp"
    'l255d_entityguard' = "$Repo\server\plugins\l255d_entityguard.sp"
}
$out = Join-Path $game 'addons\sourcemod\plugins'
foreach ($p in $plugins.Keys) {
    $sp = $plugins[$p]; $dir = Split-Path $sp
    & $spcomp $sp "-i$inc" "-i$dir" "-i$dir\include" "-o$out\$p.smx" | Out-Null
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path "$out\$p.smx")) { throw "Compiling $p failed (run spcomp by hand to see the errors): $sp" }
    Ok "$p.smx"
}
foreach ($g in 'abm.txt') { $src = "$Repo\AnyBotManager\ABM-master\addons\sourcemod\gamedata\$g"; if (Test-Path $src) { Copy-Item $src (Join-Path $game 'addons\sourcemod\gamedata\') -Force } }

# ---------------------------------------------------------------------------------------------
Step 7 'Configs and launcher'
$cfg = Join-Path $game 'cfg'
$serverCfg = Join-Path $cfg 'server.cfg'
if (-not (Test-Path $serverCfg) -or -not (Select-String $serverCfg -Pattern 'rcon_password' -Quiet)) {
    $pw = -join ((48..57) + (65..90) + (97..122) | Get-Random -Count 20 | ForEach-Object { [char]$_ })
    Add-Content $serverCfg "`r`nhostname `"Left 255 Dead`"`r`nrcon_password `"$pw`"`r`nsv_allow_lobby_connect_only 0`r`n"
    Ok "server.cfg written (RCON password generated - the XPM Dashboard reads it from here)"
} else { Ok 'server.cfg already has an RCON password' }
Copy-Item "$Repo\server\cfg\sourcemod\left255dead.cfg" (Join-Path $cfg 'sourcemod\left255dead.cfg') -Force
# Let players use their own Workshop add-ons and custom content in every mode (the stock file blocks them in
# versus and scavenge). The original is kept as addonconfig.cfg.orig.
$addonCfg = Join-Path $cfg 'addonconfig.cfg'
if ((Test-Path $addonCfg) -and -not (Test-Path "$addonCfg.orig")) { Copy-Item $addonCfg "$addonCfg.orig" }
Set-Content $addonCfg "`"RestrictAddons`"`r`n{`r`n`t`"default`"`t`"0`"`r`n`t`"versus`"`t`"0`"`r`n`t`"scavenge`"`t`"0`"`r`n`t`"mutation15`"`t`"0`"`r`n}" -Encoding ascii
if (-not (Select-String $serverCfg -Pattern '^\s*sv_consistency' -Quiet)) { Add-Content $serverCfg "`r`nsv_consistency 0`r`n" }
Ok 'custom content allowed (addonconfig.cfg, sv_consistency 0)'
# Bot team size. AnyBotManager reads cfg\sourcemod\abm.cfg after every other config, so it has to be set there.
# An existing abm.cfg is left alone.
$abmCfg = Join-Path $cfg 'sourcemod\abm.cfg'
if (-not (Test-Path $abmCfg)) {
    Set-Content $abmCfg "// Left 255 Dead: survivor bots kept on the team, and the largest team size`r`nabm_minplayers `"$BotsPerTeam`"`r`nabm_teamlimit `"$([Math]::Max(128, $BotsPerTeam))`"" -Encoding ascii
    Ok "abm.cfg written ($BotsPerTeam survivor bots; special infected follow survival_max_specials in left255dead.cfg)"
} else { Ok 'abm.cfg already exists, team size left as it is' }
$smCfg = Join-Path $cfg 'sourcemod\sourcemod.cfg'
if ((Test-Path $smCfg) -and -not (Select-String $smCfg -Pattern 'left255dead.cfg' -Quiet)) { Add-Content $smCfg "`r`nexec sourcemod/left255dead.cfg`r`n" }
$launcher = Join-Path $ServerDir 'start_left255dead.bat'
Set-Content $launcher @"
@echo off
rem Left 255 Dead launcher. Change the map / mode / slots here; the XPM Dashboard can start it for you.
cd /d "%~dp0"
"%~dp0srcds.exe" -game left4dead2 -console -condebug -port 27015 +ip 0.0.0.0 +sv_lan 0 +sv_setmax $Slots +sv_maxplayers $Slots -xpm_tickrate 60 +mp_gamemode survival +map c2m1_highway +exec server.cfg
"@ -Encoding ascii
Ok "launcher: $launcher"

# ---------------------------------------------------------------------------------------------
Step 8 'Done'
Say "    Server folder : $ServerDir" White
Say "    Start it      : $launcher   (or open the XPM Dashboard and press Start Server)" White
Say "    Dashboard     : dashboard\XPM-Dashboard.exe  -> Settings -> Server folder = $ServerDir, launcher = start_left255dead.bat" White
Say ''
Say '    To join with your own game: double-click client\Join-Left255Dead.bat (more than 32 slots needs the client patch, see docs/CLIENT.md).' White
