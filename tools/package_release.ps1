<#
  Builds the release packages into dist\ :

    Left255Dead-<version>-windows.zip    everything a server owner needs, prebuilt (no build tools)
    left255dead-plugin-<version>.zip     only the patch plugin, to unzip into left4dead2\
    XPM-Dashboard-<version>.exe          the dashboard on its own
    SHA256SUMS.txt

  The big zip is made from the files Git tracks at HEAD (so nothing local or ignored can slip in), plus the
  prebuilt binaries. Commit first: uncommitted changes are not packaged.

  Usage:  tools\package_release.ps1 -Version v0.2.0-demo [-SkipBuild] [-DashboardExe <path>]
#>
param(
    [Parameter(Mandatory)][string]$Version,
    [switch]$SkipBuild,               # use the binaries that are already built
    [string]$DashboardExe = ''        # default: dashboard\app\target\release\xpm-dashboard.exe
)
$ErrorActionPreference = 'Stop'
$Repo = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
Set-Location $Repo
if ($Version -notmatch '^v\d+\.\d+\.\d+(-[A-Za-z0-9\.]+)?$') { throw 'Version must look like v0.2.0 or v0.2.0-demo' }

$dirty = git status --porcelain --untracked-files=no
if ($dirty) { Write-Warning "There are uncommitted changes to tracked files. They are NOT in the package:`n$($dirty -join "`n")" }

if (-not $SkipBuild) {
    & "$Repo\patcher\build.ps1"
    & "$Repo\client\build.ps1"
    Push-Location "$Repo\dashboard\app"; cargo build --release; if ($LASTEXITCODE -ne 0) { throw 'Dashboard build failed.' }; Pop-Location
}
if (-not $DashboardExe) { $DashboardExe = "$Repo\dashboard\app\target\release\xpm-dashboard.exe" }
$bin = [ordered]@{
    'installer\left255dead.dll' = "$Repo\patcher\Release\left255dead.dll"
    'dashboard\XPM-Dashboard.exe' = $DashboardExe
    'client\xpm64_client.dll' = "$Repo\client\xpm64_client.dll"
    'client\xpm64_inject.exe' = "$Repo\client\xpm64_inject.exe"
}
foreach ($b in $bin.Values) { if (-not (Test-Path $b)) { throw "Missing build output: $b" } }

$dist = Join-Path $Repo 'dist'
$stage = Join-Path $dist "Left255Dead-$Version"
if (Test-Path $dist) { Remove-Item $dist -Recurse -Force }
New-Item -ItemType Directory -Force $stage | Out-Null

# ---- tracked files only; leave out what a server owner does not need ----
$skip = '^(\.github/|assets/|l4d2server/|dashboard/app/|patcher/deps/|XPMod-master/addon_files/|compiled/|\.gitattributes$|\.gitignore$)'
$never = '\.(vpk|bsp|mdl|vtx|vvd|phy|mdmp|log)$|(^|/)(server|engine|client)\.dll$|srcds\.exe$|databases\.cfg$'
$files = git ls-tree -r --name-only HEAD | Where-Object { $_ -notmatch $skip }
$bad = $files | Where-Object { $_ -match $never }
if ($bad) { throw "These tracked files must not ship:`n$($bad -join "`n")" }
# git archive gives the committed contents, whatever the working tree looks like
$src = Join-Path $dist 'src.zip'; $all = Join-Path $dist 'src'
git archive --format=zip -o $src HEAD
if ($LASTEXITCODE -ne 0) { throw 'git archive failed.' }
Expand-Archive $src $all
foreach ($f in $files) {
    $dest = Join-Path $stage $f
    New-Item -ItemType Directory -Force (Split-Path $dest) | Out-Null
    Copy-Item -LiteralPath (Join-Path $all $f) $dest
}
Remove-Item $src, $all -Recurse -Force
foreach ($k in $bin.Keys) {
    $dest = Join-Path $stage $k
    New-Item -ItemType Directory -Force (Split-Path $dest) | Out-Null
    Copy-Item $bin[$k] $dest -Force
}

# ---- no passwords, addresses or account names in anything text ----
$secret = 'rcon_password\s+"[^"]+"|"pass"\s+"[^"]+"|STEAM_[01]:[01]:\d{5,}|\b(?:10|192\.168|172\.(?:1[6-9]|2\d|3[01]))\.\d{1,3}\.\d{1,3}(?:\.\d{1,3})?\b|C:\\Users\\[^\\\s"]+'
$allow = 'rcon_password `"\$pw`"|192\.168\.1\.50|<your password>|your-db-password|STEAM_1:1:4153990'      # generated password line, example address, placeholders, SourceMod's own doc example
$hits = Get-ChildItem $stage -Recurse -File -Include *.cfg, *.ps1, *.bat, *.md, *.sp, *.inc, *.txt, *.cpp, *.h, *.json, *.yml, *.toml |
    Select-String -Pattern $secret | Where-Object { $_.Line -notmatch $allow }
if ($hits) {
    $hits | Select-Object -First 20 | ForEach-Object { Write-Warning ("{0}:{1}: {2}" -f $_.Path.Substring($stage.Length + 1), $_.LineNumber, $_.Line.Trim()) }
    throw "Possible secrets or personal data in the package ($($hits.Count) lines). Fix them or extend the allow list in this script."
}

Compress-Archive -Path $stage -DestinationPath (Join-Path $dist "Left255Dead-$Version-windows.zip")

# ---- plugin-only zip: addons\left255dead.dll + .vdf ----
$p = Join-Path $dist 'plugin\addons'; New-Item -ItemType Directory -Force $p | Out-Null
Copy-Item "$Repo\patcher\Release\left255dead.dll" $p
Set-Content (Join-Path $p 'left255dead.vdf') "`"Plugin`"`r`n{`r`n`t`"file`"`t`"addons/left255dead`"`r`n}" -Encoding ascii
Compress-Archive -Path (Join-Path $dist 'plugin\addons') -DestinationPath (Join-Path $dist "left255dead-plugin-$Version.zip")
Remove-Item (Join-Path $dist 'plugin') -Recurse -Force

Copy-Item $DashboardExe (Join-Path $dist "XPM-Dashboard-$Version.exe")
Remove-Item $stage -Recurse -Force

$sums = Get-ChildItem $dist -File | Where-Object Name -ne 'SHA256SUMS.txt' | ForEach-Object { "{0}  {1}" -f (Get-FileHash $_.FullName -Algorithm SHA256).Hash.ToLower(), $_.Name }
Set-Content (Join-Path $dist 'SHA256SUMS.txt') $sums -Encoding ascii
Get-ChildItem $dist -File | Select-Object Name, @{ n = 'MB'; e = { [Math]::Round($_.Length / 1MB, 2) } }
