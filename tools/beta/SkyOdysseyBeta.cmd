@echo off
rem Sky Odyssey beta launcher: starts SkyOdysseyBeta.ps1 in Windows PowerShell (no admin rights needed).
start "" "%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File "%~dp0SkyOdysseyBeta.ps1"
