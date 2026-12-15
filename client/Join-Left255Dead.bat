@echo off
rem Double-click to join a Left 255 Dead server (more than 32 slots) with your own game. See docs\CLIENT.md.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0Join-Left255Dead.ps1" %*
echo.
pause
