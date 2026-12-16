@echo off
rem Sky Odyssey VR: double-click to play. Works from any folder; starts the main build with the shared save (saves\skyo_owner.ps2).
rem All the logic is in tools\play_skyo_vr.ps1 (it checks the files, refuses a second copy, clears leftover SKYO_* / PS2_* variables).
setlocal
set "PS1=%~dp0tools\play_skyo_vr.ps1"
if not exist "%PS1%" (
  echo Cannot find tools\play_skyo_vr.ps1 next to this file. Keep this file in the Sky Odyssey project folder.
  pause
  exit /b 1
)
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoLogo -NoProfile -ExecutionPolicy Bypass -File "%PS1%" -Pause
exit /b %ERRORLEVEL%
