# Builds the client patch (xpm64_client.dll) and its loader (xpm64_inject.exe), both 32-bit.
# Needs Visual Studio 2022 Build Tools with "Desktop development with C++".
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) { throw 'Visual Studio 2022 Build Tools not found. Install them with "Desktop development with C++".' }
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath | Select-Object -First 1
if (-not $vs) { throw 'The C++ build tools are not installed in Visual Studio.' }
$vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars32.bat'
$cmd = "`"$vcvars`" >nul && cd /d `"$here`" && cl /nologo /O2 /EHsc /LD xpm64_client.cpp user32.lib && cl /nologo /O2 /EHsc xpm64_inject.cpp"
cmd.exe /c $cmd
if ($LASTEXITCODE -ne 0) { throw 'Build failed.' }
Remove-Item (Join-Path $here '*.obj'), (Join-Path $here '*.exp'), (Join-Path $here '*.lib') -ErrorAction SilentlyContinue
Write-Host "Built $here\xpm64_client.dll and $here\xpm64_inject.exe"
