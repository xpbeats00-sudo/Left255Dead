# Builds left255dead.dll (32-bit Windows, Visual Studio 2022 Build Tools with the C++ workload).
# The Source SDK headers/libs come from AlliedModders' hl2sdk (branch l4d2), cloned into deps\ on first run.
param([string]$Configuration = 'Release')
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$sdk = Join-Path $here 'deps\hl2sdk-l4d2'
if (-not (Test-Path (Join-Path $sdk 'public'))) {
    Write-Host 'Fetching AlliedModders hl2sdk (l4d2 branch)...'
    New-Item -ItemType Directory -Force (Split-Path $sdk) | Out-Null
    git clone --depth 1 -b l4d2 https://github.com/alliedmodders/hl2sdk $sdk
}
$msbuild = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
if (-not $msbuild) { throw 'MSBuild not found. Install Visual Studio 2022 Build Tools with "Desktop development with C++".' }
& $msbuild (Join-Path $here 'left255dead.vcxproj') /p:Configuration=$Configuration /p:Platform=Win32 /m /v:m /nologo
if ($LASTEXITCODE -ne 0) { throw 'Build failed.' }
$out = Join-Path $here "$Configuration\left255dead.dll"
Write-Host "Built $out"
