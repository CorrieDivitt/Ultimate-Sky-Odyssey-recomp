@echo off
rem Sky Odyssey beta launcher: starts SkyOdysseyBeta.ps1 in Windows PowerShell (no admin rights needed).
rem B90/B91: this window stays open (the launcher minimises it once its own window is up) so that a failure is never hidden. A failure is written to
rem <install folder>\logs\launcher.log (the launcher) and launcher_stderr.txt (what PowerShell itself said), and shown here with the log path. The install folder is the
rem folder with "Start Sky Odyssey Beta.cmd" (two levels above this file). Only if that folder cannot be written: %LOCALAPPDATA%\SkyOdysseyBeta (the log says so).
rem B92: deeper start-up diagnostics. Before the launcher starts, this file logs the launcher version, Windows version, code page, folder and the result of a minimal
rem PowerShell call (so "PowerShell itself fails" is told apart from "the launcher failed"). The launcher is started with -Command inside try/catch, which writes the full
rem error record and every nested exception (AggregateException too) to launcher_stderr.txt and the log, and ends with code 9.
rem Paths are only ever used inside quotes or with delayed expansion (!VAR!), never as %VAR% in a block or an echo, so a folder with spaces, ' & ( ) or accents is safe.
rem SKYO_BETA_START_OLD=1 starts the launcher the B91 way (-File). SKYO_BETA_PS_EXE=<file> = test only: use that instead of Windows PowerShell.
setlocal DisableDelayedExpansion
set "HERE=%~dp0"
set "ROOT="
for %%I in ("%HERE%..\..") do set "ROOT=%%~fI"
set "FALLBACK="
set "T1=%HERE:.zip\=#%"
set "T2=%HERE:\Temp\=#%"
if defined SKYO_BETA_LOGDIR (set "LOGDIR=%SKYO_BETA_LOGDIR%") else (set "LOGDIR=%ROOT%\logs")
set "PSEXE=%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe"
if defined SKYO_BETA_PS_EXE set "PSEXE=%SKYO_BETA_PS_EXE%"
if not "%T1%"=="%HERE%" set "FALLBACK=1"
if defined FALLBACK goto :logfallback
if not exist "%LOGDIR%" mkdir "%LOGDIR%" >nul 2>&1
(type nul >> "%LOGDIR%\launcher_stderr.txt") 2>nul
if errorlevel 1 set "FALLBACK=1"
if not exist "%LOGDIR%\launcher_stderr.txt" set "FALLBACK=1"
:logfallback
if not defined FALLBACK goto :logset
set "LOGDIR=%LOCALAPPDATA%\SkyOdysseyBeta"
if not exist "%LOCALAPPDATA%\SkyOdysseyBeta" mkdir "%LOCALAPPDATA%\SkyOdysseyBeta" >nul 2>&1
:logset
set "SKYO_BETA_LOGDIR=%LOGDIR%"
set "ERRF=%LOGDIR%\launcher_stderr.txt"
set "LOGF=%LOGDIR%\launcher.log"
set "PROBEF=%LOGDIR%\launcher_probe.txt"
rem from here on the paths are used with delayed expansion only (the values are copied as they are)
setlocal EnableDelayedExpansion
if defined FALLBACK echo %date% %time% cmd: FALLBACK: the install's logs folder cannot be written, the log is in !LOGDIR! >> "!LOGF!" 2>nul
if not "%T1%"=="%HERE%" goto :unzipfirst
if not exist "!HERE!SkyOdysseyBeta.ps1" goto :nofiles
if not exist "!HERE!beta_common.ps1" goto :nofiles
if not exist "!HERE!launcher_core.ps1" goto :nofiles
if not "%T2%"=="%HERE%" echo WARNING: this looks like a temporary folder. Unzip the whole zip into a folder of its own, for example C:\SkyOdyssey.

rem B174: said before the PowerShell probe, which can be slow on the first start after the PC was switched on (SKYO_BETA_EARLYTEXT=0 = said after it, as before)
if not "%SKYO_BETA_EARLYTEXT%"=="0" echo Starting the Sky Odyssey beta launcher. The first start after switching on the PC can take a little longer.

rem ---- B92 diagnostics (written to the log before the launcher starts)
set "LVER=(no VERSION.txt: not a zip install)"
if exist "!ROOT!\VERSION.txt" set /p LVER=<"!ROOT!\VERSION.txt"
set "WVER="
for /f "delims=" %%V in ('ver 2^>nul') do set "WVER=%%V"
set "CPAGE="
for /f "tokens=2 delims=:" %%C in ('chcp 2^>nul') do set "CPAGE=%%C"
echo %date% %time% cmd: ---- start diagnostics >> "!LOGF!" 2>nul
echo %date% %time% cmd: launcher version: !LVER! >> "!LOGF!" 2>nul
echo %date% %time% cmd: Windows: !WVER! >> "!LOGF!" 2>nul
echo %date% %time% cmd: console code page:!CPAGE! >> "!LOGF!" 2>nul
echo %date% %time% cmd: folder: !HERE! >> "!LOGF!" 2>nul
echo %date% %time% cmd: PowerShell program: !PSEXE! >> "!LOGF!" 2>nul
echo %date% %time% cmd: PowerShell probe (minimal call, no launcher) starts >> "!LOGF!" 2>nul
set "PROBECMD=$PSVersionTable | Out-String; [Environment]::Version; $ExecutionContext.SessionState.LanguageMode"
"!PSEXE!" -NoProfile -ExecutionPolicy Bypass -Command "!PROBECMD!" > "!PROBEF!" 2>&1
set "PRC=!ERRORLEVEL!"
echo %date% %time% cmd: PowerShell probe exit code !PRC!; its output follows >> "!LOGF!" 2>nul
if exist "!PROBEF!" type "!PROBEF!" >> "!LOGF!" 2>nul
echo %date% %time% cmd: ---- end of PowerShell probe >> "!LOGF!" 2>nul
if not "!PRC!"=="0" goto :probefail

echo Starting the Sky Odyssey beta launcher. This window can stay minimised; it shows errors if there are any.
if "%SKYO_BETA_START_OLD%"=="1" goto :startold
rem the launcher script is passed in an environment variable (no quoting problems); try/catch writes every nested exception
set "SKYO_BETA_PS1=!HERE!SkyOdysseyBeta.ps1"
set "GUARD=$ErrorActionPreference='Stop'; try { & $env:SKYO_BETA_PS1; exit $LASTEXITCODE } catch { $o=New-Object Collections.ArrayList; [void]$o.Add('LAUNCHER START FAILED (guard in SkyOdysseyBeta.cmd)'); [void]$o.Add(($_ | Out-String)); [void]$o.Add('ScriptStackTrace: ' + $_.ScriptStackTrace); $q=New-Object Collections.Queue; $q.Enqueue($_.Exception); $n=0; while ($q.Count -gt 0 -and $n -lt 50) { $n++; $x=$q.Dequeue(); [void]$o.Add('EXCEPTION ' + $x.GetType().FullName + ' HResult=0x' + $x.HResult.ToString('X8') + ': ' + $x.Message); [void]$o.Add('  stack: ' + $x.StackTrace); if ($x -is [AggregateException]) { foreach ($y in $x.InnerExceptions) { $q.Enqueue($y) } } elseif ($x.InnerException) { $q.Enqueue($x.InnerException) } }; [Console]::Error.WriteLine(($o -join [Environment]::NewLine)); exit 9 }"
echo %date% %time% cmd: starting the launcher with the try/catch guard (-Command) >> "!LOGF!" 2>nul
"!PSEXE!" -NoProfile -STA -ExecutionPolicy Bypass -Command "!GUARD!" 2> "!ERRF!"
goto :started
:startold
echo %date% %time% cmd: starting the launcher the old way (-File; SKYO_BETA_START_OLD=1) >> "!LOGF!" 2>nul
"!PSEXE!" -NoProfile -STA -ExecutionPolicy Bypass -File "!HERE!SkyOdysseyBeta.ps1" 2> "!ERRF!"
:started
set "RC=!ERRORLEVEL!"
if "!RC!"=="0" exit /b 0
echo.
echo The Sky Odyssey beta launcher did not start or stopped with an error ^(code !RC!^).
echo.
if exist "!ERRF!" for %%A in ("!ERRF!") do if %%~zA GTR 0 (echo PowerShell said:& type "!ERRF!")
echo.
echo What to do: please send these files to the person who gave you the beta:
echo   !LOGF!
echo   !ERRF!
echo   !PROBEF!
echo   ^(all in the folder !LOGDIR!^)
echo and, if you can, a screenshot or photo of this window.
echo %date% %time% cmd: launcher ended with code !RC! >> "!LOGF!" 2>nul
if exist "!ERRF!" echo %date% %time% cmd: launcher_stderr.txt follows >> "!LOGF!" 2>nul
if exist "!ERRF!" type "!ERRF!" >> "!LOGF!" 2>nul
echo %date% %time% cmd: ---- end of launcher_stderr.txt >> "!LOGF!" 2>nul
echo.
if not defined SKYO_BETA_NOPAUSE pause
exit /b !RC!

:probefail
echo.
echo PowerShell itself fails to start on this PC. ^(Even a one-line test call failed, code !PRC!.^)
echo The launcher needs Windows PowerShell, so it cannot start. PowerShell said:
if exist "!PROBEF!" type "!PROBEF!"
echo.
echo What to do: please send these files to the person who gave you the beta:
echo   !LOGF!
echo   !PROBEF!
echo   ^(both in the folder !LOGDIR!^)
echo and, if you can, a screenshot or photo of this window.
echo %date% %time% cmd: PowerShell itself fails to start ^(probe code !PRC!^) >> "!LOGF!" 2>nul
echo.
if not defined SKYO_BETA_NOPAUSE pause
exit /b 5

:unzipfirst
echo.
echo You started the launcher from INSIDE the zip file. Windows only unpacks the one file you opened, so the rest is missing.
echo Unzip first: right-click the zip, Extract All, into a folder of its own with a short path (for example C:\SkyOdyssey),
echo then open "Start Sky Odyssey Beta.cmd" in that folder.
echo %date% %time% cmd: started from inside a zip (!HERE!) >> "!LOGF!" 2>nul
echo.
if not defined SKYO_BETA_NOPAUSE pause
exit /b 4

:nofiles
echo.
echo The launcher files are not complete: SkyOdysseyBeta.ps1, launcher_core.ps1 or beta_common.ps1 is missing in !HERE!
echo Unzip the whole zip into a folder of its own (for example C:\SkyOdyssey) and start "Start Sky Odyssey Beta.cmd" from there.
echo %date% %time% cmd: launcher files missing in !HERE! >> "!LOGF!" 2>nul
echo.
if not defined SKYO_BETA_NOPAUSE pause
exit /b 4
