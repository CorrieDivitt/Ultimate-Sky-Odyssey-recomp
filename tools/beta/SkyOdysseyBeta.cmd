@echo off
rem Sky Odyssey beta launcher: starts SkyOdysseyBeta.ps1 in Windows PowerShell (no admin rights needed).
rem B90: this window stays open (the launcher minimises it once its own window is up) so that a failure is never hidden. A failure is written to
rem %LOCALAPPDATA%\SkyOdysseyBeta\launcher.log (the launcher) and launcher_stderr.txt (what PowerShell itself said), and shown here with the log path.
setlocal
set "HERE=%~dp0"
set "LOGDIR=%LOCALAPPDATA%\SkyOdysseyBeta"
if not exist "%LOGDIR%" mkdir "%LOGDIR%" >nul 2>&1
set "ERRF=%LOGDIR%\launcher_stderr.txt"
set "LOGF=%LOGDIR%\launcher.log"
set "T1=%HERE:.zip\=#%"
set "T2=%HERE:\Temp\=#%"
if not "%T1%"=="%HERE%" goto :unzipfirst
if not exist "%HERE%SkyOdysseyBeta.ps1" goto :nofiles
if not exist "%HERE%beta_common.ps1" goto :nofiles
if not "%T2%"=="%HERE%" echo WARNING: this looks like a temporary folder. Unzip the whole zip into a folder of its own, for example C:\SkyOdyssey.
echo Starting the Sky Odyssey beta launcher. This window can stay minimised; it shows errors if there are any.
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -ExecutionPolicy Bypass -File "%HERE%SkyOdysseyBeta.ps1" 2> "%ERRF%"
set "RC=%ERRORLEVEL%"
if "%RC%"=="0" exit /b 0
echo.
echo The launcher did not finish normally (code %RC%).
echo The log file is: %LOGF%
if exist "%ERRF%" for %%A in ("%ERRF%") do if %%~zA GTR 0 (echo PowerShell said:& type "%ERRF%")
echo.
echo Please send the log file, and a photo or screenshot of this window, to the person who gave you the beta.
echo %date% %time% cmd: launcher ended with code %RC% >> "%LOGF%" 2>nul
pause
exit /b %RC%

:unzipfirst
echo.
echo You started the launcher from INSIDE the zip file. Windows only unpacks the one file you opened, so the rest is missing.
echo Unzip first: right-click the zip, Extract All, into a folder of its own with a short path (for example C:\SkyOdyssey),
echo then open "Start Sky Odyssey Beta.cmd" in that folder.
echo %date% %time% cmd: started from inside a zip (%HERE%) >> "%LOGF%" 2>nul
echo.
pause
exit /b 4

:nofiles
echo.
echo The launcher files are not complete: SkyOdysseyBeta.ps1 or beta_common.ps1 is missing in %HERE%
echo Unzip the whole zip into a folder of its own (for example C:\SkyOdyssey) and start "Start Sky Odyssey Beta.cmd" from there.
echo %date% %time% cmd: launcher files missing in %HERE% >> "%LOGF%" 2>nul
echo.
pause
exit /b 4
