@echo off
rem Double-click to install or patch a Left 4 Dead 2 dedicated server for Left 255 Dead.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0Install-Left255Dead.ps1" %*
echo.
pause
