# Sky Odyssey beta: hidden self-test start. Starts the built program with no visible window and no sound, with an empty save card and its own settings
# file, lets it run a few seconds of the game, and checks the log: the "effective settings" line, the compiled-in vector programs, a clean exit.
# It goes through the same function as the launcher's Play button (New-GameLaunch in beta_common.ps1).
#
#   powershell -ExecutionPolicy Bypass -File tools\beta\selftest.ps1 -Mode flat        (or -Mode vr: an off-screen headset-less start)
# Exit code 0 = passed.
param(
    [string]$Root = '',
    [ValidateSet('vr', 'flat')][string]$Mode = 'flat',
    [int]$Frames = 240,   # B88: 900 -> 240 frames (both check lines, the settings line and the vector-program line, are written in the first seconds)
    [int]$TimeoutSec = 300
)
Set-StrictMode -Version 2
$ErrorActionPreference = 'Stop'
if (-not $Root) { $Root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot) }
$Root = [IO.Path]::GetFullPath($Root).TrimEnd('\')
. (Join-Path $PSScriptRoot 'beta_common.ps1')

$st = Get-InstallState $Root
$exe = if ($Mode -eq 'vr') { $st.VrExe } else { $st.FlatExe }
if (-not (Test-Path -LiteralPath $exe)) { Write-Host "SELFTEST FAIL: the $Mode program is not built: $exe"; exit 1 }
$out = Join-Path $Root ("build\beta\selftest\{0}_{1}" -f $Mode, (Get-Date -Format 'yyyyMMdd_HHmmss'))
New-Item -ItemType Directory -Force -Path $out | Out-Null
$card = Join-Path $out 'card.ps2'
New-Item -ItemType File -Path $card | Out-Null            # an empty card: the game sees a blank one
$ini = Join-Path $out 'skyo_settings.ini'
$set = Get-BetaDefaults
$set.flat['SKYO_FLAT_W'] = '1280'; $set.flat['SKYO_FLAT_H'] = '720'
Write-SettingsIni $ini $set

$launch = New-GameLaunch $Root $Mode @{ OutDir = $out; Card = $card; Ini = $ini; SelfTest = $true; Frames = $Frames; SteamVr = $false }
Write-Host "SELFTEST $Mode : $($launch.Exe)"
Write-Host "  logs: $out"
foreach ($n in $launch.Notes) { Write-Host "  $n" }
Write-Host ("  settings file read by the game: {0}" -f $launch.ReadsFile)
$t0 = Get-Date
# The program is started with a plain Windows PATH, as on a player's PC: a library that is only found on the build tools' PATH makes the test fail here.
# (SetErrorMode: a missing library ends the program at once instead of showing a Windows message box; the program inherits it.)
try { (Add-Type -Name ErrMode -Namespace SkyoTest -PassThru -MemberDefinition '[DllImport("kernel32.dll")] public static extern uint SetErrorMode(uint mode);')::SetErrorMode(0x8003) | Out-Null } catch { }
$savedPath = $env:Path
$env:Path = "$env:SystemRoot\System32;$env:SystemRoot;$env:SystemRoot\System32\WindowsPowerShell\v1.0"
try { $p = Start-GameProcess $launch } finally { $env:Path = $savedPath }
if (-not $p.WaitForExit($TimeoutSec * 1000)) { try { & taskkill.exe /PID $p.Id /T /F | Out-Null } catch { }; Write-Host "SELFTEST FAIL: still running after $TimeoutSec s (killed)"; exit 1 }
$code = $p.ExitCode
Write-Host ("  the program ended after {0:N0} s with exit code {1}" -f ((Get-Date) - $t0).TotalSeconds, $code)

if ($code -eq -1073741515) { Write-Host "SELFTEST FAIL: a library (DLL) the $Mode program needs was not found next to it or in Windows (0xC0000135). Press Install / update again."; exit 1 }
$info = New-Object 'Collections.Generic.List[string]'
$fail = (Test-RunLog $out $Mode $launch $code $info)
foreach ($l in $info) { Write-Host "  $l" }
if ($fail.Count -gt 0) { foreach ($f in $fail) { Write-Host "SELFTEST FAIL: $f" }; exit 1 }
Write-Host "SELFTEST PASS ($Mode)"
exit 0
