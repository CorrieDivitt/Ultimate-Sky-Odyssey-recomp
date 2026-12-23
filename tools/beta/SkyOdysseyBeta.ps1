# Sky Odyssey beta launcher (Windows PowerShell 5.1 + WinForms; both are part of Windows 10/11). Double-click "Start Sky Odyssey Beta.cmd".
#
# One window: 1. pick and check your disc image, 2. install (build) the VR program, the flat-screen program, or both on this PC,
# 3. choose a few settings, 4. Play, or make a bug report. Nothing here sends anything anywhere: the bug report is a local zip.
#
# Structure and the child-process handling are adapted from the app of ps2-native-recomp (app\app.ps1, MIT, Copyright (c) 2026 Samir Nuri,
# exoteric33; licence text in tools\beta\vendor\LICENSE-ps2-native-recomp.txt).
# Keep this file plain ASCII: Windows PowerShell 5.1 reads a file without a byte order mark in the ANSI code page.
#
# B90/B91: the launcher keeps a log in the logs folder of the install (<install>\logs\launcher.log, the folder with 'Start Sky Odyssey Beta.cmd'; only when that
# cannot be written: %LOCALAPPDATA%\SkyOdysseyBeta, and the log says so). The first lines of this file
# write it before anything else can fail. Test hooks: SKYO_BETA_FAIL=early (an error before the window) | handler (an error in a button handler),
# SKYO_BETA_NOBOX=1 (no message boxes, text in the console), SKYO_BETA_LOGDIR=<folder> (log folder for tests), SKYO_BETA_GUITEST=<file.png>.
#
# Test mode without a window:
#   -NoGui -Action Status | Check -Iso <file> | Settings | Launch | Play | Report | Install | Defaults     (Play with -Hidden: no window, muted, ends after -Frames frames, log checked;
#   Install runs build_beta.ps1 in the console with the same options as the Install button: -NoFarLand = far land unticked, -RemoveTools = tools box ticked;
#   -Set "far=4000,smooth=1" changes options by id (see Get-BetaOptions in beta_common.ps1) before Settings / Launch / Play)
param(
    [switch]$NoGui,
    [ValidateSet('Status', 'Check', 'Settings', 'Launch', 'Play', 'Report', 'Install', 'Defaults')][string]$Action = 'Status',
    [string]$Root = '',
    [string]$Iso = '',
    [ValidateSet('vr', 'flat')][string]$Mode = '',
    [switch]$Fullscreen,
    [switch]$SystemRuntime,
    [switch]$NoHotas,
    [switch]$NoShadows,
    [switch]$NoLightning,
    [string]$Resolution = '',
    [string]$Set = '',
    [switch]$Hidden,
    [switch]$NoFarLand,
    [switch]$RemoveTools,
    [int]$Frames = 240
)

# ================================================================== B90: the log, before anything else can fail
$ErrorActionPreference = 'Stop'
$script:LogDir = ''
$script:LogFile = ''
$script:LogFiles = @()
$script:LogFallbackNote = ''
function Get-SafeText([string]$t) {   # the player's folder and user name stay out of the log
    try {
        if ($env:USERPROFILE) { $t = $t.Replace($env:USERPROFILE, '~') }
        if ($env:USERNAME -and $env:USERNAME.Length -ge 3) { $t = $t -ireplace [regex]::Escape($env:USERNAME), '<user>' }
    } catch { }
    $t
}
function Write-LLog([string]$msg) {
    $line = '{0} {1}' -f (Get-Date -Format 'yyyy-MM-dd HH:mm:ss'), (Get-SafeText $msg)
    foreach ($f in $script:LogFiles) { try { Add-Content -LiteralPath $f -Value $line -Encoding ASCII -ErrorAction Stop } catch { } }
}
function Rotate-Log([string]$f) {   # launcher.log -> launcher.1.log -> launcher.2.log (three kept) when it is over 200 KB
    try {
        if (-not (Test-Path -LiteralPath $f)) { return }
        if ((Get-Item -LiteralPath $f).Length -le 200KB) { return }
        $base = $f -replace '\.log$', ''
        if (Test-Path -LiteralPath "$base.2.log") { Remove-Item -LiteralPath "$base.2.log" -Force }
        if (Test-Path -LiteralPath "$base.1.log") { Move-Item -LiteralPath "$base.1.log" -Destination "$base.2.log" -Force }
        Move-Item -LiteralPath $f -Destination "$base.1.log" -Force
    } catch { }
}
function Test-FolderWritable([string]$dir) {
    try {
        New-Item -ItemType Directory -Force -Path $dir -ErrorAction Stop | Out-Null
        $t = Join-Path $dir ('.write_test_' + [guid]::NewGuid().ToString('N'))
        [IO.File]::WriteAllText($t, 'x'); Remove-Item -LiteralPath $t -Force
        return $true
    } catch { return $false }
}
# B91: the log goes to <install>\logs (the install folder = the folder the zip was unpacked into = the parent of tools\ = where "Start Sky Odyssey Beta.cmd" is).
# SKYO_BETA_LOGDIR (set by the .cmd after its own write test, or by a test) wins; if it cannot be written, or the install folder cannot, %LOCALAPPDATA%\SkyOdysseyBeta is used
# and the first log lines say so.
function Initialize-LLog {
    $fallbackNote = ''
    $dir = $env:SKYO_BETA_LOGDIR
    if ($dir -and -not (Test-FolderWritable $dir)) { $fallbackNote = "SKYO_BETA_LOGDIR '$dir' cannot be written"; $dir = '' }
    if (-not $dir) {
        $want = Join-Path $script:RootGuess 'logs'
        if (Test-FolderWritable $want) { $dir = $want }
        else {
            $fb = $(if ($env:LOCALAPPDATA) { Join-Path $env:LOCALAPPDATA 'SkyOdysseyBeta' } else { Join-Path $env:TEMP 'SkyOdysseyBeta' })
            $fallbackNote = "FALLBACK: the install's logs folder '$want' cannot be written; the log is in $fb instead"
            $dir = $fb
        }
    }
    try { New-Item -ItemType Directory -Force -Path $dir | Out-Null; $script:LogDir = $dir; $script:LogFile = Join-Path $dir 'launcher.log'; Rotate-Log $script:LogFile; $script:LogFiles = @($script:LogFile) } catch { }
    try { Start-Transcript -Path (Join-Path $dir 'launcher_transcript.log') -Force | Out-Null } catch { }
    if ($fallbackNote) { $script:LogFallbackNote = $fallbackNote }
}
function Write-EnvironmentLog([string]$root) {
    Write-LLog '================================================================ launcher start'
    Write-LLog ("log file: {0}" -f $script:LogFile)
    if ($script:LogFallbackNote) { Write-LLog $script:LogFallbackNote }
    try { Write-LLog ("PowerShell {0} ({1}), 64-bit process: {2}, 64-bit Windows: {3}, UI culture {4}" -f $PSVersionTable.PSVersion, $PSVersionTable.PSEdition, [Environment]::Is64BitProcess, [Environment]::Is64BitOperatingSystem, $PSUICulture) } catch { Write-LLog "(PowerShell version unreadable: $($_.Exception.Message))" }
    try { Write-LLog ("language mode: {0}" -f $ExecutionContext.SessionState.LanguageMode) } catch { }
    try { Write-LLog ("OS: {0}" -f [Environment]::OSVersion.VersionString) } catch { }
    try { $os = Get-CimInstance Win32_OperatingSystem -OperationTimeoutSec 5; Write-LLog ("Windows: {0}, version {1}, build {2}" -f $os.Caption, $os.Version, $os.BuildNumber) } catch { Write-LLog "(Windows caption unreadable: $($_.Exception.Message))" }
    try { $rel = (Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\NET Framework Setup\NDP\v4\Full' -Name Release).Release; Write-LLog (".NET Framework release: $rel (528040 or more = 4.8)") } catch { Write-LLog "(.NET release unreadable: $($_.Exception.Message))" }
    try { foreach ($e in @(Get-ExecutionPolicy -List)) { Write-LLog ("execution policy {0,-14} {1}" -f $e.Scope, $e.ExecutionPolicy) } } catch { Write-LLog "(execution policy unreadable: $($_.Exception.Message))" }
    Write-LLog ("script: {0}" -f $PSCommandPath)
    Write-LLog ("install folder: {0}" -f $root)
    Write-LLog ("working folder: {0}" -f (Get-Location).Path)
    try {
        $z = Get-Item -LiteralPath $PSCommandPath -Stream Zone.Identifier -ErrorAction SilentlyContinue
        if ($z) { Write-LLog ("Zone.Identifier (the file came from the internet): present: " + ((Get-Content -LiteralPath $PSCommandPath -Stream Zone.Identifier -ErrorAction SilentlyContinue) -join ' ')) } else { Write-LLog 'Zone.Identifier: none' }
    } catch { Write-LLog "(Zone.Identifier not readable: $($_.Exception.Message))" }
    try { $dr = New-Object IO.DriveInfo ($root.Substring(0, 1)); Write-LLog ("free space on {0}: {1:N1} GB" -f $dr.Name, ($dr.AvailableFreeSpace / 1GB)) } catch { Write-LLog "(free space unreadable: $($_.Exception.Message))" }
    try { foreach ($g in @(Get-CimInstance Win32_VideoController -OperationTimeoutSec 5)) { Write-LLog ("graphics: {0}, driver {1}" -f $g.Name, $g.DriverVersion) } } catch { Write-LLog "(graphics card unreadable: $($_.Exception.Message))" }
    Write-LLog ("arguments: NoGui={0} Action={1} Mode={2}" -f $NoGui, $Action, $Mode)
}

# the install folder is the parent of tools\ (also when the script was started from a temporary unpack of a zip)
$script:RootGuess = $(if ($Root) { $Root } elseif ($PSScriptRoot) { Split-Path -Parent (Split-Path -Parent $PSScriptRoot) } else { (Get-Location).Path })
Initialize-LLog
try { $Host.UI.RawUI.WindowTitle = 'Sky Odyssey beta launcher (you can minimise this window; it shows errors)' } catch { }

# the console window of the .cmd stays (minimised once the launcher window is up) so that a failure is never hidden; plus DPI awareness (true pixel sizes)
$script:NativeOk = $false
try {
    Add-Type -Namespace SkyBeta -Name Native -MemberDefinition @'
[System.Runtime.InteropServices.DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
[System.Runtime.InteropServices.DllImport("kernel32.dll")] public static extern System.IntPtr GetConsoleWindow();
[System.Runtime.InteropServices.DllImport("user32.dll")] public static extern bool ShowWindow(System.IntPtr h, int n);
[System.Runtime.InteropServices.DllImport("user32.dll")] public static extern bool SetForegroundWindow(System.IntPtr h);
'@
    [void][SkyBeta.Native]::SetProcessDPIAware()
    $script:NativeOk = $true
} catch { Write-LLog "(native helpers not available: $($_.Exception.Message))" }
function Set-ConsoleWindow([int]$cmd) {   # 6 = minimise, 9 = restore
    if (-not $script:NativeOk) { return }
    try { $h = [SkyBeta.Native]::GetConsoleWindow(); if ($h -ne [IntPtr]::Zero) { [void][SkyBeta.Native]::ShowWindow($h, $cmd) } } catch { }
}

# a failure the player must see: log, console text, message box (not in test mode)
function Show-Fatal([string]$title, [string]$text) {
    Write-LLog "FATAL: $text"
    Set-ConsoleWindow 9
    $msg = "$text`r`n`r`nThe log file is:`r`n$($script:LogFile)`r`nPlease send that file to the person who gave you the beta."
    Write-Host ''
    Write-Host $msg -ForegroundColor Red
    if (-not $env:SKYO_BETA_NOBOX) {
        try { Add-Type -AssemblyName System.Windows.Forms -ErrorAction Stop; [void][Windows.Forms.MessageBox]::Show($msg, $title, 'OK', 'Error') } catch { }
    }
}
# B92: every nested exception (type, HResult, message, stack; AggregateException.InnerExceptions too) as text lines
function Get-ExceptionChain($ex) {
    $o = New-Object Collections.ArrayList; $q = New-Object Collections.Queue; $q.Enqueue($ex); $n = 0
    while ($q.Count -gt 0 -and $n -lt 50) {
        $x = $q.Dequeue(); $n++
        [void]$o.Add(('EXCEPTION ' + $x.GetType().FullName + ' HResult=0x' + $x.HResult.ToString('X8') + ': ' + $x.Message)); [void]$o.Add('  stack: ' + $x.StackTrace)
        if ($x -is [AggregateException]) { foreach ($y in $x.InnerExceptions) { $q.Enqueue($y) } } elseif ($x.InnerException) { $q.Enqueue($x.InnerException) }
    }
    $o
}
trap {
    try { $chain = (Get-ExceptionChain $_.Exception) -join "`r`n"; Write-LLog ("exception chain:`r`n" + $chain); [Console]::Error.WriteLine($chain) } catch { }
    Show-Fatal 'Sky Odyssey beta' ("The launcher stopped: " + $_.Exception.Message + "`r`n" + $_.ScriptStackTrace)
    exit 1
}

Write-EnvironmentLog $script:RootGuess
if ($ExecutionContext.SessionState.LanguageMode -ne 'FullLanguage') {
    Show-Fatal 'Sky Odyssey beta' ("Windows runs PowerShell in a restricted mode here ({0}) and the launcher cannot work in it. This is a security setting of this PC (AppLocker / Device Guard / Smart App Control). The command line install still works: see docs\BETA_TESTERS.md." -f $ExecutionContext.SessionState.LanguageMode)
    exit 3
}
if (-not (Test-Path -LiteralPath (Join-Path $PSScriptRoot 'beta_common.ps1'))) {
    Show-Fatal 'Sky Odyssey beta' "The launcher files are not complete: beta_common.ps1 is missing next to the launcher ($PSScriptRoot). If you started it from inside the zip, unzip the whole zip into a folder of its own first (for example C:\SkyOdyssey), then start 'Start Sky Odyssey Beta.cmd' from there."
    exit 4
}
if ($PSScriptRoot -match '(?i)\\Temp\\|\.zip\\|\\Temp[0-9]+_') { Write-LLog 'WARNING: the launcher runs from a temporary folder (inside a zip?). Unzip the whole zip first.' }

Set-StrictMode -Version 2
$ProgressPreference = 'SilentlyContinue'
if (-not $Root) { $Root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot) }
$Root = [IO.Path]::GetFullPath($Root).TrimEnd('\')
. (Join-Path $PSScriptRoot 'beta_common.ps1')
Set-PrivateRoot $Root
foreach ($n in (Remove-ThirdPartySender $Root)) { Write-LLog $n }   # B145
if ($env:SKYO_BETA_FAIL -eq 'early') { throw 'forced failure before the window (SKYO_BETA_FAIL=early)' }

$BetaDir = Join-Path $Root 'build\beta'
$StateFile = Join-Path $BetaDir 'launcher_state.txt'
$IniFile = Join-Path $Root 'saves\skyo_settings.ini'
$CardFile = Join-Path $Root 'saves\skyo_card.ps2'

# ------------------------------------------------------------------ the launcher's own little memory (disc path, last choices)
function Read-State {
    # a first start (no state file) chooses full screen (borderless, at the desktop's size); a launcher memory that exists keeps its own choice
    $s = @{ iso = ''; play = 'flat'; fullscreen = $(if (Test-Path -LiteralPath $StateFile) { '0' } else { '1' }); build = 'both'; far = '1'; rmtools = '0' }
    if (Test-Path -LiteralPath $StateFile) {
        foreach ($l in (Get-Content -LiteralPath $StateFile)) { $i = $l.IndexOf('='); if ($i -gt 0) { $s[$l.Substring(0, $i)] = $l.Substring($i + 1) } }
    }
    $s
}
function Save-State($s) {
    New-Item -ItemType Directory -Force -Path $BetaDir | Out-Null
    [IO.File]::WriteAllLines($StateFile, @($s.Keys | ForEach-Object { "$_=$($s[$_])" }))
}

# ------------------------------------------------------------------ settings: options <-> saves\skyo_settings.ini (option table: beta_common.ps1 Get-BetaOptions)
# Reading: id -> value as the game will see it (an absent file = the low-end values). Writing: only the options that were changed (Save-Options).
function Convert-SetText([string]$text) {   # "far=4000,smooth=1" -> id -> value
    $h = @{}
    foreach ($p in ($text -split '[,;]')) { $i = $p.IndexOf('='); if ($i -gt 0) { $h[$p.Substring(0, $i).Trim()] = $p.Substring($i + 1).Trim() } }
    $h
}

# ------------------------------------------------------------------ Play
# $changed = options to write first (id -> value), $mode = vr|flat, $fullscreen. Returns @{ Process; Launch }. -Hidden (tests): no window, muted, ends after $frames frames.
function Start-Play($changed, [string]$mode, [bool]$fullscreen, [bool]$hidden, [int]$frames) {
    $st = Get-InstallState $Root
    $exe = if ($mode -eq 'vr') { $st.VrExe } else { $st.FlatExe }
    if (-not (Test-Path -LiteralPath $exe)) { throw "The $mode program is not installed yet. Press 'Install' first." }
    # B88: the far land is optional; without it the game runs (far land OFF, no shadows / cliff faces / SMART mist; the landing guide needs only the terrain heights)
    $isNew = -not (Test-Path -LiteralPath $IniFile)
    Save-Options $IniFile $changed
    $now = Get-AllChoices $IniFile $mode
    Write-LLog ("Play {0}: settings file {1} ({2}); written now: {3}; in effect: {4}" -f $mode, $IniFile, $(if ($isNew) { 'NEW: low-end defaults written' } else { 'existing, other lines kept' }),
        (($changed.Keys | Sort-Object | ForEach-Object { "$_=$($changed[$_])" }) -join ' '), (($now.Keys | Sort-Object | ForEach-Object { "$_=$($now[$_])" }) -join ' '))
    foreach ($n in (Invoke-RunsMaintenance $Root)) { Write-LLog "log clean-up: $n" }; foreach ($n in (Invoke-EngineLogThinning $Root)) { Write-LLog "log clean-up: $n" }   # B126: old runs deleted, finished runs thinned
    $created = Ensure-Card $CardFile
    $out = Join-Path $Root ('runs\' + (Get-Date -Format 'yyyy-MM-dd_HH-mm-ss') + '_' + $mode)
    $cfg = @{ OutDir = $out; Fullscreen = $fullscreen; SteamVr = ($now.steamvr -ne '0'); Ini = $IniFile; Card = $CardFile; SelfTest = $hidden; Frames = $(if ($hidden) { $frames } else { 0 }) }
    $launch = New-GameLaunch $Root $mode $cfg
    foreach ($n in $launch.Notes) { Write-LLog "launch note: $n" }
    New-Item -ItemType Directory -Force -Path $out | Out-Null
    $desc = @("launch: $($launch.Exe) $($launch.Args)", "in: $($launch.Cwd)", 'per-process environment:')
    foreach ($k in $launch.Env.Keys) { $desc += "  $k=$($launch.Env[$k])" }
    $desc += $launch.Notes
    if ($created) { $desc += "a new empty save card was created: $CardFile" }
    Set-Content -LiteralPath (Join-Path $out 'launch.txt') -Value (Hide-Private ($desc -join "`r`n"))
    $p = Start-GameProcess $launch
    Write-LLog "game started: pid $($p.Id), logs $out"
    @{ Process = $p; Launch = $launch; Out = $out; Desc = $desc }
}

# B88: the arguments of build_beta.ps1 for the Install button (and -NoGui -Action Install)
function Get-InstallArgs([string]$iso, [string]$build, [bool]$far, [bool]$rmTools, [bool]$forApp) {
    $a = "-NoProfile -ExecutionPolicy Bypass -File `"$PSScriptRoot\build_beta.ps1`" -Root `"$Root`" -Iso `"$iso`" -Build $build"
    if ($forApp) { $a += ' -ForApp' }
    if (-not $far) { $a += ' -NoFarLand' }
    if ($rmTools) { $a += ' -RemoveTools' }
    $a
}

function Get-Latest-Version { (Get-VersionInfo $Root).Describe }

# ================================================================== no-window test mode
if ($NoGui) {
    $st = Get-InstallState $Root
    $state = Read-State
    $mode = if ($Mode) { $Mode } else { $state.play }
    $changed = @{}
    if ($PSBoundParameters.ContainsKey('NoHotas')) { $changed['hotas'] = $(if ($NoHotas) { '0' } else { '1' }) }
    if ($NoShadows) { $changed['shadows'] = '0' }
    if ($NoLightning) { $changed['lightning'] = '0' }
    if ($SystemRuntime) { $changed['steamvr'] = '0' }
    if ($Resolution -match '^(\d+)x(\d+)$') { $changed['resw'] = $Matches[1]; $changed['resh'] = $Matches[2] }
    foreach ($kv in (Convert-SetText $Set).GetEnumerator()) { $changed[$kv.Key] = $kv.Value }
    switch ($Action) {
        'Status' {
            Write-Host "install folder : $Root"
            Write-Host "version        : $(Get-Latest-Version)"
            Write-Host "VR built       : $($st.VrBuilt)"
            Write-Host "flat built     : $($st.FlatBuilt)"
            Write-Host "far land built : $($st.FarBuilt)   (ring file, scenery, sea-level cliffs, SMART mist map)"
            Write-Host "terrain heights: $($st.HeightsBuilt)"
            $rt = Get-OpenXrRuntimes
            Write-Host "SteamVR runtime: $(if ($rt.SteamVr) { $rt.SteamVr } else { '(not found)' })"
            Write-Host "active runtime : $(if ($rt.Active) { $rt.Active } else { '(none registered)' })"
            Write-Host "game reads settings file: $(Test-GameReadsSettingsFile $Root)"
            $c = Get-AllChoices $IniFile $mode
            Write-Host ("settings file  : $(if (Test-Path -LiteralPath $IniFile) { 'exists' } else { 'not there yet (a new file gets the low-end values)' })")
            Write-Host ("choices ($mode) : " + (($c.Keys | Sort-Object | ForEach-Object { "$_=$($c[$_])" }) -join ' '))
        }
        'Check' {
            $f = if ($Iso) { $Iso } else { $state.iso }
            $t = Test-IsoImage $f
            Write-Host "$(if ($t.Ok) { 'OK' } else { 'REJECTED' }): $($t.Message)"
            if ($t.Ok) { $state.iso = $f; Save-State $state }
            exit $(if ($t.Ok) { 0 } else { 2 })
        }
        'Defaults' { $d = Get-BetaDefaults; foreach ($sec in @('common', 'flat', 'vr')) { Write-Host "[$sec]"; foreach ($k in $d[$sec].Keys) { Write-Host "$k=$($d[$sec][$k])" } } }
        'Settings' { Save-Options $IniFile $changed; Get-Content -LiteralPath $IniFile }
        'Launch' {
            $c = Get-AllChoices $IniFile $mode
            foreach ($k in $changed.Keys) { $c[$k] = $changed[$k] }
            $cfg = @{ OutDir = (Join-Path $Root 'runs\(not started)'); Fullscreen = [bool]$Fullscreen; SteamVr = ($c.steamvr -ne '0'); Ini = $IniFile; Card = $CardFile }
            $l = New-GameLaunch $Root $mode $cfg
            Write-Host "$($l.Exe) $($l.Args)"; Write-Host "in $($l.Cwd)"
            foreach ($k in $l.Env.Keys) { Write-Host "  env $k=$($l.Env[$k])" }
            foreach ($n in $l.Notes) { Write-Host "  $n" }
        }
        'Play' {
            $r = Start-Play $changed $mode ([bool]$Fullscreen) ([bool]$Hidden) $Frames
            foreach ($n in $r.Launch.Notes) { Write-Host "  $n" }
            Write-Host "started $($r.Launch.Game) (pid $($r.Process.Id)); logs: $($r.Out)"
            if ($Hidden) {
                if (-not $r.Process.WaitForExit(300000)) { & taskkill.exe /PID $r.Process.Id /T /F | Out-Null; Write-Host 'PLAY-TEST FAIL: still running after 300 s (killed)'; exit 1 }
                Save-RunExitCode $r.Out $r.Process.ExitCode
                $info = New-Object 'Collections.Generic.List[string]'
                $fail = (Test-RunLog $r.Out $mode $r.Launch $r.Process.ExitCode $info)
                foreach ($l in $info) { Write-Host "  $l" }
                if ($fail.Count -gt 0) { foreach ($f in $fail) { Write-Host "PLAY-TEST FAIL: $f" }; exit 1 }
                foreach ($n in (Invoke-RunLogCompaction $r.Out)) { Write-LLog "log clean-up: $n"; Write-Host "  log clean-up: $n" }; foreach ($n in (Invoke-EngineLogThinning $Root)) { Write-LLog "log clean-up: $n"; Write-Host "  log clean-up: $n" }   # B129: the same clean-up the window does when the game ends (after the checks above read the raw logs)
                Write-Host "PLAY-TEST PASS ($mode)"
            }
        }
        'Report' { $z = New-BugReport $Root ''; Write-Host $z }
        'Install' {
            $b = if ($PSBoundParameters.ContainsKey('Mode')) { [string]$PSBoundParameters['Mode'] } else { $state.build }   # (not $Mode: the variable $mode above has the same name)
            $isoArg = if ($Iso) { $Iso } else { $state.iso }
            $argl = Get-InstallArgs $isoArg $b (-not $NoFarLand) ([bool]$RemoveTools) $false
            Write-Host "powershell.exe $argl"
            $p = Start-Process -PassThru -Wait -NoNewWindow -FilePath "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe" -ArgumentList $argl
            exit $p.ExitCode
        }
    }
    exit 0
}

# ================================================================== the window
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
[Windows.Forms.Application]::EnableVisualStyles()
# B90: an error inside any event (a handler we did not wrap, the timer) is logged and shown, not lost
[Windows.Forms.Application]::SetUnhandledExceptionMode([Windows.Forms.UnhandledExceptionMode]::CatchException)
[Windows.Forms.Application]::add_ThreadException({ param($s, $e) Write-LLog ("ERROR (unhandled in the window): " + $e.Exception.Message + "`r`n" + $e.Exception.StackTrace); if (-not $env:SKYO_BETA_NOBOX) { try { [void][Windows.Forms.MessageBox]::Show(("Something went wrong: " + $e.Exception.Message + "`r`n`r`nThe log file is:`r`n" + $script:LogFile), 'Sky Odyssey beta', 'OK', 'Error') } catch { } } else { Write-Host ("ERROR: " + $e.Exception.Message) } })

$State = Read-State
$Child = $null
$Game = $null
$Seq = 0
$script:Loading = $false
$script:Dirty = @{}            # option id -> $true: changed in this window and not written yet
$script:LastTickError = ''
$script:Ctl = @{}              # option id -> its control

# B90: ONE wrapper for every button handler: an error is logged, shown in the status line and in a message box; the window stays up
function Invoke-Handler([string]$name, [scriptblock]$body, $arg = $null) {
    try { & $body $arg }
    catch {
        $m = $_.Exception.Message
        Write-LLog ("ERROR in '$name': $m`r`n" + $_.ScriptStackTrace)
        try { Set-Status ("Something went wrong ($name): $m`r`nThe details are in the launcher log. Press 'Copy log' and send it.") } catch { }
        if ($env:SKYO_BETA_NOBOX) { Write-Host "HANDLER ERROR ($name): $m" }
        else { try { [void][Windows.Forms.MessageBox]::Show("Something went wrong ($name):`r`n$m`r`n`r`nThe log file is:`r`n$($script:LogFile)", 'Sky Odyssey beta', 'OK', 'Warning') } catch { } }
    }
}

function New-Ctl($type, $parent, [int]$x, [int]$y, [int]$w, [int]$h, [string]$text = '') {
    $c = New-Object $type
    $c.Location = New-Object Drawing.Point($x, $y)
    $c.Size = New-Object Drawing.Size($w, $h)
    if ($text -ne '') { $c.Text = $text }
    $parent.Controls.Add($c)
    $c
}

$form = New-Object Windows.Forms.Form
$form.Text = "Sky Odyssey beta  ($(Get-Latest-Version))"
$form.ClientSize = New-Object Drawing.Size(700, 616)
$form.StartPosition = 'CenterScreen'
$form.FormBorderStyle = 'FixedSingle'
$form.MaximizeBox = $false
$form.Font = New-Object Drawing.Font('Segoe UI', 9)
$form.AutoScaleDimensions = New-Object Drawing.SizeF(96, 96)
$form.AutoScaleMode = 'Dpi'

$tabs = New-Ctl Windows.Forms.TabControl $form 8 6 684 472
$tabInstall = New-Object Windows.Forms.TabPage; $tabInstall.Text = '1. Disc and install'; $tabs.TabPages.Add($tabInstall)
$tabPlay = New-Object Windows.Forms.TabPage; $tabPlay.Text = '2. Settings and play'; $tabs.TabPages.Add($tabPlay)

# 1. disc ------------------------------------------------------------
$g1 = New-Ctl Windows.Forms.GroupBox $tabInstall 6 6 660 88 '1. Your game disc (Sky Odyssey, USA version, as one .iso file)'
$txtIso = New-Ctl Windows.Forms.TextBox $g1 12 24 524 24
$btnBrowse = New-Ctl Windows.Forms.Button $g1 544 22 104 27 'Browse...'
$lblIso = New-Ctl Windows.Forms.Label $g1 12 54 640 32 'Not checked yet.'

# 2. install ---------------------------------------------------------
$g2 = New-Ctl Windows.Forms.GroupBox $tabInstall 6 100 660 334 '2. Install on this PC (builds the game from your disc; the first time takes 10 to 60 minutes)'
$pnBuild = New-Ctl Windows.Forms.Panel $g2 6 20 400 28
$rbBoth = New-Ctl Windows.Forms.RadioButton $pnBuild 6 4 150 22 'VR and flat'
$rbVrB = New-Ctl Windows.Forms.RadioButton $pnBuild 162 4 100 22 'VR only'
$rbFlatB = New-Ctl Windows.Forms.RadioButton $pnBuild 268 4 120 22 'Flat only'
$btnInstall = New-Ctl Windows.Forms.Button $g2 468 20 90 28 'Install'
$btnCancel = New-Ctl Windows.Forms.Button $g2 562 20 90 28 'Cancel'
$btnCancel.Enabled = $false
$chkFar = New-Ctl Windows.Forms.CheckBox $g2 12 52 440 22 'Far land (recommended, about 0.7 GB, a few minutes)'
$btnFar = New-Ctl Windows.Forms.Button $g2 468 50 184 26 'Build far land'
$chkTools = New-Ctl Windows.Forms.CheckBox $g2 12 76 640 22 'Remove build tools after install (saves about 0.9 GB; updating downloads them again)'
$bar = New-Ctl Windows.Forms.ProgressBar $g2 12 104 640 16
$lblStep = New-Ctl Windows.Forms.Label $g2 12 124 640 18 ''
$txtLog = New-Ctl Windows.Forms.TextBox $g2 12 146 640 150
$txtLog.Multiline = $true; $txtLog.ReadOnly = $true; $txtLog.ScrollBars = 'Vertical'; $txtLog.Font = New-Object Drawing.Font('Consolas', 8)
$lblBuilt = New-Ctl Windows.Forms.Label $g2 12 302 640 28 ''

# 3. settings --------------------------------------------------------
$gP = New-Ctl Windows.Forms.GroupBox $tabPlay 6 6 660 92 'What to play'
$lblWhat = New-Ctl Windows.Forms.Label $gP 12 24 80 20 'Play:'
$pnPlay = New-Ctl Windows.Forms.Panel $gP 90 20 400 26   # radio buttons that belong together sit in their own panel
$rbPlayVr = New-Ctl Windows.Forms.RadioButton $pnPlay 6 2 160 22 'VR (headset)'
$rbPlayFlat = New-Ctl Windows.Forms.RadioButton $pnPlay 172 2 200 22 'Flat (screen)'
$lblVr = New-Ctl Windows.Forms.Label $gP 12 54 80 20 'VR runtime:'
$cmbRt = New-Ctl Windows.Forms.ComboBox $gP 96 50 300 24
$cmbRt.DropDownStyle = 'DropDownList'; $cmbRt.Tag = 'steamvr'
$chkHotas = New-Ctl Windows.Forms.CheckBox $gP 408 22 246 22 'HOTAS / joystick input on'; $chkHotas.Tag = 'hotas'
$lblFlat = New-Ctl Windows.Forms.Label $gP 12 54 80 20 'Flat:'
$pnWin = New-Ctl Windows.Forms.Panel $gP 90 50 220 26
$rbWin = New-Ctl Windows.Forms.RadioButton $pnWin 6 2 90 22 'Window'
$rbFull = New-Ctl Windows.Forms.RadioButton $pnWin 100 2 110 22 'Full screen'
$lblRes = New-Ctl Windows.Forms.Label $gP 316 54 70 20 'Resolution:'
$cmbRes = New-Ctl Windows.Forms.ComboBox $gP 392 50 120 24; $cmbRes.Tag = 'res'
$cmbRes.DropDownStyle = 'DropDown'
$lblDesk = New-Ctl Windows.Forms.Label $gP 518 54 138 20 ''

$gG = New-Ctl Windows.Forms.GroupBox $tabPlay 6 104 660 330 'Graphics (a new settings file starts on the low-end choices; the in-game PC OPTIONS menu changes the same file)'

# every choice list: id -> (value, label) pairs. Values are what goes into the settings file.
$script:Choices = @{
    far       = @(@('0', 'STOCK (the game''s own, 2 km)'), @('4000', '4 km'), @('8000', '8 km'), @('12000', '12 km'), @('20000', '20 km'), @('30000', '30 km'), @('smart', 'SMART (needs far land)'), @('max', 'MAX'))
    lightning = @(@('0', 'Off'), @('reduced', 'Low'), @('full', 'Full'))
    smooth    = @(@('0', 'Off'), @('1', 'On'))
    ufo       = @(@('0', 'Off (the game''s own UFO)'), @('2', 'On'))
    shadows   = @(@('0', 'Off'), @('1', 'On'))
    cliff     = @(@('0', 'Off'), @('1', 'On'))
    texpack   = @(@('0', 'Off'), @('1', 'On'))
    discram   = @(@('0', 'Off'), @('1', 'On (uses 2.3 GB of memory)'))
    vrres     = @(@('1.0', '1.0 (the headset''s size)'), @('1.2', '1.2'), @('1.4', '1.4'), @('1.6', '1.6'))
    vrmsaa    = @(@('1', 'Off'), @('2', '2x'), @('4', '4x'), @('8', '8x'))
    vraniso   = @(@('1', 'Off'), @('4', '4x'), @('8', '8x'), @('16', '16x'))
    flatmsaa  = @(@('1', 'Off'), @('2', '2x'), @('4', '4x'), @('8', '8x'))
    flatscale = @(@('0.50', '0.50'), @('0.75', '0.75'), @('1.00', '1.00 (the window size)'), @('1.25', '1.25'), @('1.50', '1.50'), @('2.00', '2.00'))
    flataniso = @(@('1', 'Off'), @('4', '4x'), @('8', '8x'), @('16', '16x'))
}
function Add-Opt([string]$id, $parent, [int]$lx, [int]$cx, [int]$y, [string]$label, [int]$lw = 130, [int]$cw = 170) {
    [void](New-Ctl Windows.Forms.Label $parent $lx ($y + 3) $lw 20 $label)
    $c = New-Ctl Windows.Forms.ComboBox $parent $cx $y $cw 24
    $c.DropDownStyle = 'DropDownList'; $c.Tag = $id
    foreach ($ch in $script:Choices[$id]) { [void]$c.Items.Add($ch[1]) }
    $script:Ctl[$id] = $c
}
Add-Opt 'far' $gG 12 144 24 'Draw distance:' 130 190
Add-Opt 'lightning' $gG 350 456 24 'Lightning light:' 100 190
Add-Opt 'smooth' $gG 12 144 54 'Smooth motion:' 130 190
Add-Opt 'ufo' $gG 350 456 54 'UFO look, glow:' 100 190
Add-Opt 'shadows' $gG 12 144 84 'Sun shadows:' 130 190
Add-Opt 'cliff' $gG 350 456 84 'Cliff faces:' 100 190
Add-Opt 'texpack' $gG 12 144 114 'Texture packs:' 130 190
Add-Opt 'discram' $gG 350 456 114 'Disc in memory:' 100 190
$pnVrG = New-Ctl Windows.Forms.Panel $gG 4 146 648 80
$pnFlatG = New-Ctl Windows.Forms.Panel $gG 4 146 648 80
Add-Opt 'vrres' $pnVrG 8 140 4 'VR sharpness:' 130 190
Add-Opt 'vrmsaa' $pnVrG 8 140 34 'VR edge smoothing:' 130 190
Add-Opt 'vraniso' $pnVrG 346 452 4 'Texture detail:' 100 190
Add-Opt 'flatmsaa' $pnFlatG 8 140 4 'Edge smoothing:' 130 190
Add-Opt 'flatscale' $pnFlatG 346 452 4 'Render scale:' 100 190
Add-Opt 'flataniso' $pnFlatG 8 140 34 'Texture detail:' 130 190
$chkSkipRpl = New-Ctl Windows.Forms.CheckBox $gG 350 180 300 22 'Skip the "save replay?" screen after a flight'; $chkSkipRpl.Tag = 'skipreplay'   # B103
$lblGfxHelp = New-Ctl Windows.Forms.Label $gG 12 230 636 62 ''
$lblGfxHelp.Text = "STOCK draw distance is the game's own 2 km; the other steps need a stronger PC. SMART and the far-land steps need the far land (tab 1). Sun shadows and cliff faces need the far land too. Higher VR sharpness and edge smoothing are the biggest cost in the headset; the flat version has render scale and edge smoothing."
$btnLow = New-Ctl Windows.Forms.Button $gG 12 296 230 28 'Reset to low-end defaults'
$lblIni = New-Ctl Windows.Forms.Label $gG 252 300 400 24 'Settings file: saves\skyo_settings.ini (last change wins)'

# 4. play ------------------------------------------------------------
$btnPlay = New-Ctl Windows.Forms.Button $form 10 484 220 42 'Play'
$btnPlay.Font = New-Object Drawing.Font('Segoe UI', 12, [Drawing.FontStyle]::Bold)
$btnReport = New-Ctl Windows.Forms.Button $form 240 484 220 42 'Make bug report'
$btnFolder = New-Ctl Windows.Forms.Button $form 470 484 220 42 'Open install folder'
$btnCopyLog = New-Ctl Windows.Forms.Button $form 10 532 220 26 'Copy log'
$btnLogFolder = New-Ctl Windows.Forms.Button $form 240 532 220 26 'Open log folder'
$lblStatus = New-Ctl Windows.Forms.Label $form 10 562 680 50 ''
$lblStatus.AutoSize = $false

$rt = Get-OpenXrRuntimes
[void]$cmbRt.Items.Add($(if ($rt.SteamVr) { 'SteamVR (found on this PC)' } else { 'SteamVR (not found: install SteamVR first)' }))
[void]$cmbRt.Items.Add('The system default OpenXR runtime')
$desk = Get-DesktopSize
$lblDesk.Text = "(desktop $($desk.W)x$($desk.H))"
[void]$cmbRes.Items.AddRange(@("$($desk.W)x$($desk.H)", '1280x720', '1600x900', '1920x1080', '2560x1440', '3840x2160'))

function Set-Status([string]$text) { $lblStatus.Text = $text; $form.Update() }
function Get-PlayMode { if ($rbPlayVr.Checked) { 'vr' } else { 'flat' } }

# ---- the controls <-> the option values
function Set-OptionControl([string]$id, [string]$v) {
    switch ($id) {
        'hotas' { $chkHotas.Checked = ($v -ne '0'); return }
        'skipreplay' { $chkSkipRpl.Checked = ($v -ne '0'); return }
        'steamvr' { $cmbRt.SelectedIndex = $(if ($v -ne '0') { 0 } else { 1 }); return }
        'resw' { return }
        'resh' { return }
    }
    $c = $script:Ctl[$id]
    $list = @($script:Choices[$id])
    $i = -1
    for ($k = 0; $k -lt $list.Count; $k++) { if ([string]$list[$k][0] -eq $v) { $i = $k } }
    if ($i -lt 0) {   # a value the list lacks (typed into the file by hand, or a menu step): keep it visible
        $script:Choices[$id] = @($list + , @($v, "$v (from the settings file)"))
        [void]$c.Items.Add("$v (from the settings file)")
        $i = $c.Items.Count - 1
    }
    $c.SelectedIndex = $i
}
function Get-OptionControlValue([string]$id) {
    switch ($id) {
        'hotas' { return $(if ($chkHotas.Checked) { '1' } else { '0' }) }
        'skipreplay' { return $(if ($chkSkipRpl.Checked) { '1' } else { '0' }) }
        'steamvr' { return $(if ($cmbRt.SelectedIndex -eq 0) { '1' } else { '0' }) }
    }
    $c = $script:Ctl[$id]
    [string]$script:Choices[$id][$c.SelectedIndex][0]
}
# What to write: every option the user changed since the last write (resolution is two options)
function Get-DirtyValues {
    $h = @{}
    foreach ($id in @($script:Dirty.Keys)) {
        if ($id -eq 'res') {
            if ($cmbRes.Text -match '^\s*(\d{3,5})\s*[xX]\s*(\d{3,5})\s*$') { $h['resw'] = $Matches[1]; $h['resh'] = $Matches[2] }
            continue
        }
        $h[$id] = Get-OptionControlValue $id
    }
    $h
}
# Fills every control the user has NOT changed since the last write from the file (B90: the launcher never overwrites what the game's menu wrote since)
function Sync-FromFile {
    $c = Get-AllChoices $IniFile (Get-PlayMode)
    $script:Loading = $true
    try {
        foreach ($id in @($c.Keys)) {
            if ($script:Dirty.ContainsKey($id)) { continue }
            if ($id -eq 'resw' -or $id -eq 'resh') { continue }
            Set-OptionControl $id ([string]$c[$id])
        }
        if (-not $script:Dirty.ContainsKey('res')) { $cmbRes.Text = "$($c['resw'])x$($c['resh'])" }
    }
    finally { $script:Loading = $false }
}
$onChange = { param($s, $e) if (-not $script:Loading) { $script:Dirty[[string]$s.Tag] = $true } }
foreach ($c in @($script:Ctl.Values) + @($cmbRt, $cmbRes)) { if ($c -is [Windows.Forms.ComboBox]) { $c.Add_SelectedIndexChanged($onChange) } }
$cmbRes.Add_TextChanged($onChange)
function Update-DeskLabel {   # B91: Window mode with a size that does not fit the work area gets 80 % of it: say so next to the box
    $t = "(desktop $($desk.W)x$($desk.H))"
    if ($rbWin.Checked -and $cmbRes.Text -match '^\s*(\d{3,5})\s*[xX]\s*(\d{3,5})\s*$') {
        $f = Get-FlatWindowSize ([int]$Matches[1]) ([int]$Matches[2])
        if (-not $f.Fits) { $t = "window: $($f.W)x$($f.H)" }
    }
    $lblDesk.Text = $t
}
$cmbRes.Add_TextChanged({ Invoke-Handler 'Resolution label' { Update-DeskLabel } })
$rbWin.Add_CheckedChanged({ Invoke-Handler 'Window label' { Update-DeskLabel } })
$chkHotas.Add_CheckedChanged($onChange)
$chkSkipRpl.Add_CheckedChanged($onChange)

$script:FarAll = @($script:Choices['far'])
function Update-FarList([bool]$hasFar) {   # SMART needs the far land: without it the step is not offered (unless the file already has it)
    $c = $script:Ctl['far']
    $keep = $(if ($c.SelectedIndex -ge 0) { Get-OptionControlValue 'far' } else { '' })
    $list = @($script:FarAll | Where-Object { $hasFar -or $_[0] -ne 'smart' -or $keep -eq 'smart' })
    if ($list.Count -eq @($script:Choices['far']).Count -and $c.Items.Count -eq $list.Count) { return }
    $script:Loading = $true
    try {
        $c.Items.Clear(); foreach ($ch in $list) { [void]$c.Items.Add($ch[1]) }
        $script:Choices['far'] = $list
        if ($keep -ne '') { Set-OptionControl 'far' $keep }
    }
    finally { $script:Loading = $false }
}
function Refresh-Built {
    $st = Get-InstallState $Root
    $lblBuilt.Text = ("Installed:  VR {0},  flat {1},  far land {2}.   Version stamp: build\beta\version.txt" -f $(if ($st.VrBuilt) { 'yes' } else { 'no' }), $(if ($st.FlatBuilt) { 'yes' } else { 'no' }), $(if ($st.FarBuilt) { 'yes' } else { 'no (the game runs without it)' }))
    $busy = ($null -ne $Child) -or ($null -ne $Game -and -not $Game.Process.HasExited)
    $rbPlayVr.Enabled = $st.VrBuilt; $rbPlayFlat.Enabled = $st.FlatBuilt
    $can = ($rbPlayVr.Checked -and $st.VrBuilt) -or ($rbPlayFlat.Checked -and $st.FlatBuilt)
    $btnPlay.Enabled = ($can -and -not $busy)   # B88: no far-land gate: Play works without it
    $btnInstall.Enabled = ($null -eq $Child)
    $btnFar.Visible = (($st.VrBuilt -or $st.FlatBuilt) -and -not $st.FarBuilt)   # B88: add the far land later
    $btnFar.Enabled = ($null -eq $Child)
    $farOk = ($st.FarBuilt -or -not ($st.VrBuilt -or $st.FlatBuilt))   # B88: sun shadows, cliff faces and SMART need the far land
    $script:Ctl['shadows'].Enabled = $farOk; $script:Ctl['cliff'].Enabled = $farOk
    Update-FarList $farOk
    $lblGfxHelp.Visible = $true
    $isFlat = $rbPlayFlat.Checked
    foreach ($c in @($pnWin, $cmbRes, $lblFlat, $lblRes, $lblDesk, $pnFlatG)) { $c.Visible = $isFlat }
    foreach ($c in @($cmbRt, $lblVr, $pnVrG)) { $c.Visible = -not $isFlat }
}
function Load-Choices { Sync-FromFile }
function Reset-LowEnd {   # B90: every speed option to its low-end value; written when Play is pressed
    $low = Get-BetaDefaults
    $script:Loading = $true
    try {
        foreach ($o in (Get-BetaOptions)) {
            if ($o.Id -eq 'hotas' -or $o.Id -eq 'steamvr' -or $o.Id -eq 'resw' -or $o.Id -eq 'resh') { continue }
            $sec = $(if ($o.Sec -eq 'common') { $low.common } elseif ($o.Sec -eq 'flat') { $low.flat } else { $low.vr })
            Set-OptionControl $o.Id ([string]$sec[$o.Key])
            $script:Dirty[$o.Id] = $true
        }
        $cmbRes.Text = "$($desk.W)x$($desk.H)"; $script:Dirty['res'] = $true
        $rbFull.Checked = $true
    }
    finally { $script:Loading = $false }
}

$txtIso.Text = $State.iso
if (-not $txtIso.Text -and (Test-Path -LiteralPath (Join-Path $Root ('gamefiles\' + $Beta.IsoName)))) { $txtIso.Text = Join-Path $Root ('gamefiles\' + $Beta.IsoName) }   # an installed copy
$chkFar.Checked = ($State.far -ne '0'); $chkTools.Checked = ($State.rmtools -eq '1')
switch ($State.build) { 'vr' { $rbVrB.Checked = $true } 'flat' { $rbFlatB.Checked = $true } default { $rbBoth.Checked = $true } }
if ($State.play -eq 'vr') { $rbPlayVr.Checked = $true } else { $rbPlayFlat.Checked = $true }
if ($State.fullscreen -eq '1') { $rbFull.Checked = $true } else { $rbWin.Checked = $true }
if (-not (Get-InstallState $Root).FlatBuilt -and (Get-InstallState $Root).VrBuilt) { $rbPlayVr.Checked = $true }
Sync-FromFile
$script:Dirty = @{}

function Check-Iso {
    $lblIso.ForeColor = [Drawing.Color]::Black
    $lblIso.Text = 'Checking... (about 10 seconds)'
    $form.Cursor = [Windows.Forms.Cursors]::WaitCursor; $form.Update()
    try { $t = Test-IsoImage $txtIso.Text.Trim('"', ' ') } finally { $form.Cursor = [Windows.Forms.Cursors]::Default }
    $lblIso.Text = $t.Message
    $lblIso.ForeColor = $(if ($t.Ok) { [Drawing.Color]::DarkGreen } else { [Drawing.Color]::Firebrick })
    Write-LLog ("disc image check: " + $(if ($t.Ok) { 'OK' } else { 'REJECTED: ' + $t.Message }))
    if ($t.Ok) { $State.iso = $txtIso.Text.Trim('"', ' '); Save-State $State }
    $t.Ok
}
$btnBrowse.Add_Click({ Invoke-Handler 'Browse' {
    $d = New-Object Windows.Forms.OpenFileDialog
    $d.Filter = 'Disc image (*.iso)|*.iso|All files|*.*'
    $d.Title = 'Choose your Sky Odyssey (USA) disc image'
    if ($d.ShowDialog() -eq 'OK') { $txtIso.Text = $d.FileName; [void](Check-Iso) }
} })
$txtIso.Add_Leave({ Invoke-Handler 'Disc box' { if ($txtIso.Text.Trim() -ne '' -and $txtIso.Text.Trim('"', ' ') -ne $State.iso) { [void](Check-Iso) } } })

# ---- child process (the build), after the app of ps2-native-recomp
function Start-Child([string]$exe, [string]$arguments) {
    $psi = New-Object Diagnostics.ProcessStartInfo
    $psi.FileName = $exe; $psi.Arguments = $arguments; $psi.WorkingDirectory = $Root
    $psi.UseShellExecute = $false; $psi.CreateNoWindow = $true
    $psi.RedirectStandardOutput = $true; $psi.RedirectStandardError = $true
    $psi.StandardOutputEncoding = [Text.Encoding]::UTF8; $psi.StandardErrorEncoding = [Text.Encoding]::UTF8
    $proc = New-Object Diagnostics.Process
    $proc.StartInfo = $psi
    $script:Seq++
    $id = "skybeta$($script:Seq)"
    [void](Register-ObjectEvent -InputObject $proc -EventName OutputDataReceived -SourceIdentifier "$id.out")
    [void](Register-ObjectEvent -InputObject $proc -EventName ErrorDataReceived -SourceIdentifier "$id.err")
    [void]$proc.Start()
    $proc.BeginOutputReadLine(); $proc.BeginErrorReadLine()
    @{ Process = $proc; Id = $id }
}
function Read-ChildOutput($ch) {
    $lines = New-Object 'Collections.Generic.List[string]'
    $events = @(Get-Event -ErrorAction SilentlyContinue | Where-Object { $_.SourceIdentifier -like "$($ch.Id).*" } | Sort-Object EventIdentifier)
    foreach ($e in $events) {
        $data = $e.SourceEventArgs.Data
        Remove-Event -EventIdentifier $e.EventIdentifier -ErrorAction SilentlyContinue
        if ($null -ne $data) { $lines.Add($data) }
    }
    ,$lines
}
function Stop-Child($ch) {
    if ($null -eq $ch) { return }
    try { if (-not $ch.Process.HasExited) { & taskkill.exe /PID $ch.Process.Id /T /F 2>&1 | Out-Null } } catch { }
    foreach ($sub in @(Get-EventSubscriber -ErrorAction SilentlyContinue | Where-Object { $_.SourceIdentifier -like "$($ch.Id).*" })) { Unregister-Event -SubscriptionId $sub.SubscriptionId -ErrorAction SilentlyContinue }
    foreach ($e in @(Get-Event -ErrorAction SilentlyContinue | Where-Object { $_.SourceIdentifier -like "$($ch.Id).*" })) { Remove-Event -EventIdentifier $e.EventIdentifier -ErrorAction SilentlyContinue }
}

function Start-Install([bool]$farOverride = $false) {
    if (-not (Check-Iso)) { return }
    if ($farOverride) { $chkFar.Checked = $true }
    $b = if ($rbVrB.Checked) { 'vr' } elseif ($rbFlatB.Checked) { 'flat' } else { 'both' }
    $State.build = $b; $State.far = $(if ($chkFar.Checked) { '1' } else { '0' }); $State.rmtools = $(if ($chkTools.Checked) { '1' } else { '0' }); Save-State $State
    $txtLog.Clear(); $bar.Value = 0; $lblStep.Text = 'Starting...'
    $ps = "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe"
    $args_ = Get-InstallArgs $State.iso $b $chkFar.Checked $chkTools.Checked $true
    Write-LLog "install started: build $b, far land $($chkFar.Checked), remove tools $($chkTools.Checked)"
    $script:Child = Start-Child $ps $args_
    $btnCancel.Enabled = $true
    Refresh-Built
    Set-Status 'Installing. You can leave this window open and do something else; it takes a while the first time.'
}
$btnInstall.Add_Click({ Invoke-Handler 'Install' { Start-Install $false } })
$btnFar.Add_Click({ Invoke-Handler 'Build far land' { Start-Install $true } })   # B88: the same install with the far land ticked: finished steps are skipped, only the far land is made
$btnCancel.Add_Click({ Invoke-Handler 'Cancel' {
    Stop-Child $script:Child; $script:Child = $null
    $btnCancel.Enabled = $false
    Write-LLog 'install cancelled by the user'
    Set-Status 'Stopped. Press Install again to continue where it stopped.'
    Refresh-Built
} })

$timer = New-Object Windows.Forms.Timer
$timer.Interval = 400
$timer.Add_Tick({
    $crashedRun = ''
    try {
        if ($null -ne $script:Child) {
            $lines = Read-ChildOutput $script:Child
            foreach ($l in $lines) {
                if ($l -match '^@beta step (\d+) (\d+) (\S+)') {
                    $bar.Maximum = [int]$Matches[2]; $bar.Value = [Math]::Min([int]$Matches[1] - 1, $bar.Maximum)
                    continue
                }
                if ($l -match '^@') { continue }
                if ($l -match '^\[BETA (\d+)/(\d+)\] (.*)$') { $lblStep.Text = "Step $($Matches[1]) of $($Matches[2]): $($Matches[3])" }
                $txtLog.AppendText((Hide-Private $l) + "`r`n")
            }
            if ($txtLog.TextLength -gt 60000) { $txtLog.Text = $txtLog.Text.Substring($txtLog.TextLength - 40000); $txtLog.SelectionStart = $txtLog.TextLength; $txtLog.ScrollToCaret() }
            if ($script:Child.Process.HasExited) {
                Start-Sleep -Milliseconds 300
                $rest = Read-ChildOutput $script:Child
                foreach ($l in $rest) { if ($l -notmatch '^@') { $txtLog.AppendText((Hide-Private $l) + "`r`n") } }
                $code = $script:Child.Process.ExitCode
                Stop-Child $script:Child; $script:Child = $null
                $btnCancel.Enabled = $false
                Write-LLog "install ended with exit code $code"
                if ($code -eq 0) { $bar.Value = $bar.Maximum; $lblStep.Text = 'Done.'; Set-Status 'Installed. Choose your settings (tab 2) and press Play.'; $tabs.SelectedTab = $tabPlay }
                elseif ($code -eq 2) { $lblStep.Text = 'The disc image was not accepted (see the box above).'; Set-Status 'The disc image was not accepted.' }
                else { $lblStep.Text = 'Stopped with an error (see the box above).'; Set-Status "The install stopped with an error. Nothing is lost: press Install to continue. If it happens again, press 'Copy log' or 'Make bug report'." }
                Refresh-Built
            }
        }
        if ($null -ne $script:Game -and $script:Game.Process.HasExited) {
            $code = $script:Game.Process.ExitCode
            Write-LLog "game ended: exit code $code"
            if (Invoke-CrashCheck $script:Game $code) { $crashedRun = $script:Game.Out }   # B145
            foreach ($n in (Invoke-RunLogCompaction $script:Game.Out)) { Write-LLog "log clean-up: $n" }; foreach ($n in (Invoke-EngineLogThinning $Root)) { Write-LLog "log clean-up: $n" }   # B126: SKYO_FRAMES_LOG / SKYO_LOG_QUIET
            Set-Status "The game closed (exit code $code). Logs: $($script:Game.Out)"
            $script:Game = $null
            Refresh-Built
            Sync-FromFile   # B90: the game's PC OPTIONS menu may have changed the file
        }
        $script:LastTickError = ''
    }
    catch {
        $m = $_.Exception.Message
        if ($m -ne $script:LastTickError) { $script:LastTickError = $m; Write-LLog ("ERROR in the timer: $m`r`n" + $_.ScriptStackTrace) }   # once per message: the timer runs every 0.4 s
    }
    if ($crashedRun) { Invoke-Handler 'Crash report offer' { param($d) Show-CrashOffer $d } $crashedRun }   # B145: after the tick's own work (the question waits for the tester)
})
$timer.Start()

function Do-Play {
    if ($env:SKYO_BETA_FAIL -eq 'handler') { throw 'forced failure in the Play handler (SKYO_BETA_FAIL=handler)' }
    $mode = Get-PlayMode
    $State.play = $mode; $State.fullscreen = $(if ($rbFull.Checked) { '1' } else { '0' }); Save-State $State
    $changed = Get-DirtyValues
    $r = Start-Play $changed $mode $rbFull.Checked $false 0
    $script:Dirty = @{}
    $script:Game = $r
    $note = ($r.Launch.Notes -join ' ')
    Set-Status "Started $mode. $note`r`nLogs: $($r.Out)"
    Refresh-Built
    Sync-FromFile
}
# ------------------------------------------------------------------ B145: the bug report (switches: beta_common.ps1 Test-BetaSwitch)
$script:CrashOffered = @{}   # run folder -> offered already (at most once per run)

# The report dialog, built but not shown. Returns a table of its parts; .Form.Tag holds the picture paths.
function New-ReportForm([string]$preRun, [string]$runningDir) {
    $u = @{ Runs = @(); ModeTouched = $false }
    $f = New-Object Windows.Forms.Form
    $f.Text = 'Sky Odyssey beta: make a bug report'
    $f.ClientSize = New-Object Drawing.Size(620, 580)
    $f.StartPosition = 'CenterParent'
    $f.FormBorderStyle = 'FixedDialog'
    $f.MaximizeBox = $false; $f.MinimizeBox = $false
    $f.Font = New-Object Drawing.Font('Segoe UI', 9)
    $f.AutoScaleDimensions = New-Object Drawing.SizeF(96, 96)
    $f.AutoScaleMode = 'Dpi'
    $u.Form = $f
    $u.lblRun = New-Ctl Windows.Forms.Label $f 10 8 600 18 'Which start of the game is the report about?'
    $moments = Test-BetaSwitch 'SKYO_BETA_REPORT_MOMENT'   # B146
    $u.lstRun = New-Ctl Windows.Forms.ListBox $f 10 28 600 $(if ($moments) { 96 } else { 140 })
    $u.Moments = @(); $u.MomentTouched = $false; $u.cmbMoment = $null; $u.chkPrivate = $null
    # B147: the checkbox needs room: the two big boxes get 12 px smaller
    $dy = 0; $less = 0
    if ($moments -and (Test-BetaSwitch 'SKYO_BETA_REPORT_PRIVATE')) { $dy = 54; $less = 12; $f.ClientSize = New-Object Drawing.Size(620, (580 + $dy - 2 * $less)) }
    if (Test-BetaSwitch 'SKYO_BETA_REPORT_RUNPICK') {
        $u.Runs = Get-BetaRuns $Root $runningDir
        foreach ($r in $u.Runs) {
            $mark = $(if ($r.Running) { 'still running' } elseif ($r.Crashed) { '*** CRASHED ***' } else { '' })
            [void]$u.lstRun.Items.Add(('{0}    {1,-6} {2}' -f $r.Time.ToString('yyyy-MM-dd HH:mm'), $(if ($r.Mode -eq 'vr') { 'VR' } elseif ($r.Mode -eq 'flat') { 'flat' } else { $r.Name }), $mark))
        }
        if ($u.Runs.Count -eq 0) { [void]$u.lstRun.Items.Add('(the game has not been started yet)'); $u.lstRun.Enabled = $false }
    }
    else { $u.lblRun.Visible = $false; $u.lstRun.Visible = $false }
    if ($moments) {
        [void](New-Ctl Windows.Forms.Label $f 10 128 600 18 'Add a moment you marked in the game with F9 (VR: Shift+F9):')
        $u.cmbMoment = New-Ctl Windows.Forms.ComboBox $f 10 147 600 24
        $u.cmbMoment.DropDownStyle = 'DropDownList'
        [void]$u.cmbMoment.Items.Add('none')
        $u.Moments = Get-BetaMoments $Root
        foreach ($m in $u.Moments) {
            [void]$u.cmbMoment.Items.Add(('{0}    {1,-6} {2}' -f $m.Time.ToString('yyyy-MM-dd HH:mm:ss'), $(if ($m.Mode -eq 'vr') { 'VR' } elseif ($m.Mode -eq 'flat') { 'flat' } else { '' }), $(if ($m.Picture) { 'picture' } else { '' })))
        }
        $u.cmbMoment.SelectedIndex = 0
    }
    if ($dy) {
        $u.chkPrivate = New-Ctl Windows.Forms.CheckBox $f 10 174 600 20 'Also make a private zip with the quick save of this moment'
        $u.chkPrivate.Enabled = $false
        [void](New-Ctl Windows.Forms.Label $f 28 194 582 34 'It contains your memory card and parts of the game. It stays on your PC: do not attach it to the public issue. Send it to the developer only if asked.')
    }
    [void](New-Ctl Windows.Forms.Label $f 10 (174 + $dy) 600 18 'What happened? (optional)')
    $u.txtHappened = New-Ctl Windows.Forms.TextBox $f 10 (194 + $dy) 600 (72 - $less)
    [void](New-Ctl Windows.Forms.Label $f 10 (272 + $dy - $less) 600 18 'What did you expect? (optional)')
    $u.txtExpected = New-Ctl Windows.Forms.TextBox $f 10 (292 + $dy - $less) 600 52
    foreach ($t in @($u.txtHappened, $u.txtExpected)) { $t.Multiline = $true; $t.AcceptsReturn = $true; $t.ScrollBars = 'Vertical'; $t.MaxLength = 4000 }
    [void](New-Ctl Windows.Forms.Label $f 10 (356 + $dy - $less) 80 18 'How often?')
    $u.cmbOften = New-Ctl Windows.Forms.ComboBox $f 92 (352 + $dy - $less) 170 24
    $u.cmbOften.DropDownStyle = 'DropDownList'
    foreach ($x in '(not said)', 'every time', 'sometimes', 'once') { [void]$u.cmbOften.Items.Add($x) }
    $u.cmbOften.SelectedIndex = 0
    [void](New-Ctl Windows.Forms.Label $f 330 (356 + $dy - $less) 70 18 'Played in:')
    $u.cmbMode = New-Ctl Windows.Forms.ComboBox $f 404 (352 + $dy - $less) 206 24
    $u.cmbMode.DropDownStyle = 'DropDownList'
    foreach ($x in 'flat (screen)', 'VR (headset)') { [void]$u.cmbMode.Items.Add($x) }
    $u.cmbMode.SelectedIndex = $(if ((Get-PlayMode) -eq 'vr') { 1 } else { 0 })
    [void](New-Ctl Windows.Forms.Label $f 10 (388 + $dy - $less) 600 18 'Pictures (optional: .png or .jpg, up to 5, 20 MB together)')
    $u.lstPic = New-Ctl Windows.Forms.ListBox $f 10 (408 + $dy - $less) 490 (72 - $less)
    $u.btnAdd = New-Ctl Windows.Forms.Button $f 510 (408 + $dy - $less) 100 28 'Add...'
    $u.btnRemove = New-Ctl Windows.Forms.Button $f 510 (440 + $dy - $less) 100 28 'Remove'
    $u.lblPic = New-Ctl Windows.Forms.Label $f 10 (484 + $dy - 2 * $less) 600 18 ''
    $u.lblPic.ForeColor = [Drawing.Color]::Firebrick
    [void](New-Ctl Windows.Forms.Label $f 10 (506 + $dy - 2 * $less) 600 34 'This makes a zip file on your PC with these answers and the logs. Nothing is sent. Pictures go in as they are: look at them before you share the zip.')
    $u.btnOk = New-Ctl Windows.Forms.Button $f 376 (542 + $dy - 2 * $less) 114 30 'Make report'
    $u.btnCancel = New-Ctl Windows.Forms.Button $f 496 (542 + $dy - 2 * $less) 114 30 'Cancel'
    $u.btnOk.DialogResult = [Windows.Forms.DialogResult]::OK
    $u.btnCancel.DialogResult = [Windows.Forms.DialogResult]::Cancel
    $f.CancelButton = $u.btnCancel
    $f.Tag = New-Object 'Collections.Generic.List[string]'
    $script:ReportUi = $u
    $u.cmbMode.Add_SelectionChangeCommitted({ $script:ReportUi.ModeTouched = $true })
    if ($u.cmbMoment) {
        $u.cmbMoment.Add_SelectionChangeCommitted({ $script:ReportUi.MomentTouched = $true })
        $u.lstRun.Add_SelectedIndexChanged({ Select-ReportMoment })
        $u.cmbMoment.Add_SelectedIndexChanged({ Update-PrivateBox })
    }
    $u.lstRun.Add_SelectedIndexChanged({
        $v = $script:ReportUi
        $i = $v.lstRun.SelectedIndex
        if (-not $v.ModeTouched -and $i -ge 0 -and $i -lt $v.Runs.Count -and $v.Runs[$i].Mode -ne '?') { $v.cmbMode.SelectedIndex = $(if ($v.Runs[$i].Mode -eq 'vr') { 1 } else { 0 }) }
    })
    $u.btnAdd.Add_Click({ Invoke-Handler 'Add pictures' {
        $d = New-Object Windows.Forms.OpenFileDialog
        $d.Filter = 'Pictures (*.png;*.jpg;*.jpeg)|*.png;*.jpg;*.jpeg'
        $d.Multiselect = $true
        $d.Title = 'Choose pictures for the report'
        if ($d.ShowDialog() -eq 'OK') { Add-ReportPictures $d.FileNames }
    } })
    $u.btnRemove.Add_Click({ Invoke-Handler 'Remove picture' {
        $v = $script:ReportUi
        $i = $v.lstPic.SelectedIndex
        if ($i -ge 0) { $v.Form.Tag.RemoveAt($i); $v.lstPic.Items.RemoveAt($i); $v.lblPic.Text = '' }
    } })
    if ($u.Runs.Count) {
        $sel = Get-DefaultRunIndex $u.Runs
        if ($preRun) { for ($i = 0; $i -lt $u.Runs.Count; $i++) { if ($u.Runs[$i].Dir -eq $preRun) { $sel = $i } } }
        $u.lstRun.SelectedIndex = $sel
    }
    if ($u.cmbMoment) { Select-ReportMoment; Update-PrivateBox }
    $u
}

# B147: the checkbox works only for a moment that has a quick save; another moment = not ticked again
function Update-PrivateBox {
    $v = $script:ReportUi
    if (-not $v.chkPrivate) { return }
    $j = $v.cmbMoment.SelectedIndex - 1
    $v.chkPrivate.Checked = $false
    $v.chkPrivate.Enabled = ($j -ge 0 -and $j -lt $v.Moments.Count -and (Test-Path -LiteralPath (Join-Path $v.Moments[$j].Dir 'report.state') -PathType Leaf))
}

# B146: the in-game report that goes with the start picked in the list, unless the tester has picked one; "none" when that start has none
function Select-ReportMoment {
    $v = $script:ReportUi
    if ($v.MomentTouched -or -not $v.cmbMoment) { return }
    $runs = $v.Runs; $i = $v.lstRun.SelectedIndex
    if (-not $runs.Count) { $runs = Get-BetaRuns $Root; $i = 0 }   # no run list (SKYO_BETA_REPORT_RUNPICK=0): the report is about the newest start
    $k = -1
    if ($i -ge 0 -and $i -lt $runs.Count) { $k = Get-DefaultMomentIndex $v.Moments $runs $runs[$i].Dir }
    $v.cmbMoment.SelectedIndex = $k + 1
}

function Add-ReportPictures($paths) {
    $v = $script:ReportUi
    $v.lblPic.Text = ''
    foreach ($p in @($paths)) {
        $have = 0L; foreach ($q in $v.Form.Tag) { $have += (Get-Item -LiteralPath $q).Length }
        if ($v.Form.Tag.Contains($p)) { continue }
        $why = Test-ReportPicture $p $have $v.Form.Tag.Count
        if ($why) { $v.lblPic.Text = "Not added: $([IO.Path]::GetFileName($p)): $why"; continue }
        $v.Form.Tag.Add($p); [void]$v.lstPic.Items.Add([IO.Path]::GetFileName($p))
    }
}

# what the dialog says -> the options of New-BugReport
function Get-ReportFormValues($u) {
    $i = $u.lstRun.SelectedIndex
    $run = ''; if ($i -ge 0 -and $i -lt $u.Runs.Count) { $run = $u.Runs[$i].Dir }
    $o = @{ RunDir = $run
       Pictures = @($u.Form.Tag.ToArray())
       Description = @{ Happened = $u.txtHappened.Text; Expected = $u.txtExpected.Text
                        Often = $(if ($u.cmbOften.SelectedIndex -gt 0) { [string]$u.cmbOften.SelectedItem } else { '' })
                        Mode = $(if ($u.cmbMode.SelectedIndex -eq 1) { 'VR' } else { 'flat' }) } }
    if ($u.cmbMoment) { $j = $u.cmbMoment.SelectedIndex - 1; $o.Moment = $(if ($j -ge 0) { $u.Moments[$j].Dir } else { '' }) }
    if ($u.chkPrivate -and $u.chkPrivate.Enabled -and $u.chkPrivate.Checked) { $o.Private = $true }
    $o
}

# The message after the zip is made, built but not shown. $priv (B147) = $null or @{ Zip; Error }; $noIssue = SKYO_BETA_REPORT_ISSUE=0 (shown only for $priv)
function New-IssueForm([string]$zip, [string]$url, $priv = $null, [bool]$noIssue = $false) {
    $f = New-Object Windows.Forms.Form
    $f.Text = 'Sky Odyssey beta: your report is saved'
    $f.ClientSize = New-Object Drawing.Size(580, 250)
    $f.StartPosition = 'CenterParent'
    $f.FormBorderStyle = 'FixedDialog'
    $f.MaximizeBox = $false; $f.MinimizeBox = $false
    $f.Font = New-Object Drawing.Font('Segoe UI', 9)
    $f.AutoScaleDimensions = New-Object Drawing.SizeF(96, 96)
    $f.AutoScaleMode = 'Dpi'
    $mb = (Get-Item -LiteralPath $zip).Length / 1MB
    $box = New-Ctl Windows.Forms.TextBox $f 10 10 560 48 $zip
    $box.Multiline = $true; $box.ReadOnly = $true
    $text = "The zip file above is on your PC. Nothing has been sent; the launcher never uploads anything.`r`n`r`nTo report it on GitHub: press 'Open GitHub issue page' (you need a GitHub account), drag the zip into the text box of the page, then press the submit button yourself.`r`n`r`nIssues are PUBLIC: everyone can read what you write and open what you attach."
    if ($mb -gt 25) { $text += (' The zip is {0:N0} MB and GitHub accepts at most 25 MB: make the report again with fewer pictures.' -f $mb) }
    if ($noIssue) { $text = "The zip file above is on your PC. Nothing has been sent; the launcher never uploads anything." }
    [void](New-Ctl Windows.Forms.Label $f 10 66 560 132 $text)
    $dy = 0; $privBox = $null; $privOpen = $null
    if ($priv -and $priv.Zip) {
        $dy = 100
        $l = New-Ctl Windows.Forms.Label $f 10 200 560 36 'A second, PRIVATE zip was made. Do NOT attach this one to the issue: it holds your memory card and parts of the game. Keep it, and send it only if the developer asks for it.'
        $l.ForeColor = [Drawing.Color]::Firebrick
        $privBox = New-Ctl Windows.Forms.TextBox $f 10 240 560 54 $priv.Zip
        $privBox.Multiline = $true; $privBox.ReadOnly = $true
    }
    elseif ($priv) {
        $dy = 56
        $l = New-Ctl Windows.Forms.Label $f 10 200 560 52 ("The private zip was NOT made: $($priv.Error). The public report above is complete without it.")
        $l.ForeColor = [Drawing.Color]::Firebrick
    }
    if ($dy) { $f.ClientSize = New-Object Drawing.Size(580, (250 + $dy)) }
    $open = New-Ctl Windows.Forms.Button $f 232 (206 + $dy) 210 32 'Open GitHub issue page'
    $close = New-Ctl Windows.Forms.Button $f 452 (206 + $dy) 118 32 'Close'
    if ($noIssue) { $open.Visible = $false }
    if ($privBox) {
        $privOpen = New-Ctl Windows.Forms.Button $f 10 (206 + $dy) 180 32 'Open private folder'
        $privOpen.Tag = $priv.Zip
        $privOpen.Add_Click({ param($s, $e) Invoke-Handler 'Open private folder' { param($p) Start-Process explorer.exe -ArgumentList "/select,`"$p`"" } ([string]$s.Tag) })
    }
    $close.DialogResult = [Windows.Forms.DialogResult]::Cancel
    $f.CancelButton = $close
    $f.Tag = $url
    $open.Tag = $url
    $open.Add_Click({ param($s, $e) Invoke-Handler 'Open GitHub issue page' { param($u) Start-Process $u } ([string]$s.Tag) })
    @{ Form = $f; Open = $open; Close = $close; Box = $box; PrivateBox = $privBox; PrivateOpen = $privOpen }
}

# "Make bug report" (and the offer after a crash, $preRun = that run's folder)
function Invoke-ReportFlow([string]$preRun) {
    $running = ''
    if ($null -ne $script:Game -and -not $script:Game.Process.HasExited) { $running = $script:Game.Out }
    $opt = @{ RunningDir = $running; RunDir = $preRun }
    if (Test-BetaSwitch 'SKYO_BETA_REPORT_FORM') {
        $u = New-ReportForm $preRun $running
        try {
            if ($u.Form.ShowDialog($form) -ne [Windows.Forms.DialogResult]::OK) { Set-Status 'No report made.'; return }
            $v = Get-ReportFormValues $u
            foreach ($k in $v.Keys) { $opt[$k] = $v[$k] }
        }
        finally { $u.Form.Dispose() }
    }
    Set-Status 'Making the report (this can take a little while)...'
    $form.Cursor = [Windows.Forms.Cursors]::WaitCursor
    try { $z = New-BugReport $Root '' $opt } finally { $form.Cursor = [Windows.Forms.Cursors]::Default }
    Write-LLog "bug report made: $z"
    $priv = $null; if ($opt.ContainsKey('PrivateResult')) { $priv = $opt.PrivateResult }   # B147
    $privLine = ''
    if ($priv) {
        $privLine = $(if ($priv.Zip) { "`r`nPRIVATE zip (do not attach it): $($priv.Zip)" } else { "`r`nThe private zip was not made: $($priv.Error)" })
        Write-LLog $(if ($priv.Zip) { "private quick save zip made: $($priv.Zip)" } else { "private quick save zip NOT made: $($priv.Error)" })
    }
    Set-Status "Bug report saved (nothing was sent): $z`r`nPlease send this file to the tester contact.$privLine"
    Start-Process explorer.exe -ArgumentList "/select,`"$z`""
    $noIssue = -not (Test-BetaSwitch 'SKYO_BETA_REPORT_ISSUE')
    if ($noIssue -and -not $priv) { return }
    if (-not $noIssue) { Set-Status "Bug report saved (nothing was sent): $z$privLine" }
    $desc = @{}; if ($opt.ContainsKey('Description')) { $desc = $opt.Description }
    $mode = Get-PlayMode
    if ($desc.ContainsKey('Mode')) { $mode = $desc.Mode }
    $i = @{ Happened = [string]$desc['Happened']; Expected = [string]$desc['Expected']; Often = [string]$desc['Often']; Mode = $mode
        Version = (Get-Latest-Version); Gpu = (Get-GpuText); ZipName = [IO.Path]::GetFileName($z) }
    if (Test-BetaSwitch 'SKYO_BETA_REPORT_PRIVATE') { $i.Private = $(if ($priv -and $priv.Zip) { "yes, available on request ($([IO.Path]::GetFileName($priv.Zip)))" } else { 'no' }) }
    $d = New-IssueForm $z (New-BetaIssueUrl $i) $priv $noIssue
    try { $d.Form.TopMost = $true; [void]$d.Form.ShowDialog($form) } finally { $d.Form.Dispose() }
}

# Called once when the game has closed ($game = what Start-Play returned)
function Invoke-CrashCheck($game, [int]$code) {
    $pick = Test-BetaSwitch 'SKYO_BETA_REPORT_RUNPICK'
    $offer = Test-BetaSwitch 'SKYO_BETA_CRASH_OFFER'
    if (-not $pick -and -not $offer) { return $false }
    Save-RunExitCode $game.Out $code
    if (-not $offer -or $script:CrashOffered.ContainsKey($game.Out) -or -not (Test-RunCrashed $game.Out)) { return $false }
    $script:CrashOffered[$game.Out] = $true
    Write-LLog "the run ended as a crash (exit code $code): a bug report is offered"
    $true
}
function Show-CrashOffer([string]$runDir) {
    if ($env:SKYO_BETA_NOBOX) { Write-Host "CRASH OFFER: $runDir"; return }
    $a = [Windows.Forms.MessageBox]::Show($form, "The game stopped unexpectedly (it looks like a crash).`r`n`r`nMake a bug report about it now? Nothing is sent: it makes a zip file on your PC.", 'Sky Odyssey beta', 'YesNo', 'Question')
    if ($a -eq 'Yes') { Invoke-ReportFlow $runDir }
}

function Get-DiagnosticText {
    $t = New-Object 'Collections.Generic.List[string]'
    $t.Add('==== launcher.log (last 300 lines) ====')
    foreach ($l in @(Get-Content -LiteralPath $script:LogFile -Tail 300 -ErrorAction SilentlyContinue)) { $t.Add($l) }
    $bl = Get-ChildItem -LiteralPath (Join-Path $Root 'build\beta\logs') -Filter '*.log' -ErrorAction SilentlyContinue | Where-Object { $_.Name -ne 'launcher.log' } | Sort-Object LastWriteTime | Select-Object -Last 1
    if ($bl) { $t.Add(''); $t.Add("==== install log $($bl.Name) (last 120 lines) ===="); foreach ($l in @(Get-Content -LiteralPath $bl.FullName -Tail 120)) { $t.Add($l) } }
    $run = Get-ChildItem -LiteralPath (Join-Path $Root 'runs') -Directory -ErrorAction SilentlyContinue | Sort-Object LastWriteTime | Select-Object -Last 1
    if ($run) {
        foreach ($n in @('launch.txt', 'stderr.txt')) { $f = Join-Path $run.FullName $n; if (Test-Path -LiteralPath $f) { $t.Add(''); $t.Add("==== $($run.Name)\$n (last 120 lines) ===="); foreach ($l in @(Get-Content -LiteralPath $f -Tail 120)) { $t.Add($l) } } }
    }
    if (Test-Path -LiteralPath $IniFile) { $t.Add(''); $t.Add('==== saves\skyo_settings.ini ===='); foreach ($l in @(Get-Content -LiteralPath $IniFile)) { $t.Add($l) } }
    Hide-Private ($t -join "`r`n")
}
$btnPlay.Add_Click({ Invoke-Handler 'Play' { Do-Play } })
$btnReport.Add_Click({ Invoke-Handler 'Make bug report' { Invoke-ReportFlow '' } })
$btnFolder.Add_Click({ Invoke-Handler 'Open install folder' { Start-Process explorer.exe -ArgumentList "`"$Root`"" } })
$btnCopyLog.Add_Click({ Invoke-Handler 'Copy log' {
    $text = Get-DiagnosticText
    [Windows.Forms.Clipboard]::SetText($text)
    Set-Status ("The log is on the clipboard ({0:N0} characters: the launcher log, the last install log, the last game start, your settings). Paste it into a message to the tester contact.`r`nThe log file itself: {1}" -f $text.Length, $script:LogFile)
} })
$btnLogFolder.Add_Click({ Invoke-Handler 'Open log folder' { Start-Process explorer.exe -ArgumentList "`"$($script:LogDir)`"" } })
$btnLow.Add_Click({ Invoke-Handler 'Reset to low-end defaults' { Reset-LowEnd; Set-Status 'Low-end choices selected for every speed option (draw distance STOCK, no shadows, lightning, smooth motion; VR sharpness 1.0 with 2x edge smoothing; flat at the desktop size). They are saved when you press Play.' } })
foreach ($c in @($rbPlayVr, $rbPlayFlat)) { $c.Add_CheckedChanged({ Invoke-Handler 'Play mode' { Refresh-Built; Sync-FromFile } }) }
$form.Add_Activated({ Invoke-Handler 'Window activated' { if ($null -eq $script:Child) { Sync-FromFile } } })   # B90: the in-game menu may have changed the file while another window was in front
$form.Add_FormClosing({ param($s, $e)
    try {
        if ($null -ne $script:Child) {
            $a = [Windows.Forms.MessageBox]::Show('The install is still running. Stop it and close? (You can continue later.)', 'Sky Odyssey beta', 'YesNo', 'Question')
            if ($a -ne 'Yes') { $e.Cancel = $true; return }
            Stop-Child $script:Child
        }
        $timer.Stop()
        Write-LLog 'launcher window closed'
    } catch { Write-LLog "ERROR while closing: $($_.Exception.Message)" }
})
$form.Add_Shown({ Invoke-Handler 'Window shown' {
    # bring it to the front and keep it on a screen (a window behind others or off-screen looks like "nothing happened")
    $wa = [Windows.Forms.Screen]::FromControl($form).WorkingArea
    $x = [Math]::Max($wa.Left, [Math]::Min($form.Left, $wa.Right - $form.Width)); $y = [Math]::Max($wa.Top, [Math]::Min($form.Top, $wa.Bottom - $form.Height))
    $form.Location = New-Object Drawing.Point($x, $y)
    $form.TopMost = $true; $form.Activate(); $form.TopMost = $false
    if ($script:NativeOk) { [void][SkyBeta.Native]::SetForegroundWindow($form.Handle) }
    Write-LLog ("window shown at {0},{1} size {2}x{3}; working area {4}x{5}" -f $form.Left, $form.Top, $form.Width, $form.Height, $wa.Width, $wa.Height)
    Set-ConsoleWindow 6   # the console of the .cmd goes to the task bar; it comes back if something fails
} })

# the window must fit the screen: a smaller screen gets scroll bars instead of a window that reaches below the task bar
$wa0 = [Windows.Forms.Screen]::PrimaryScreen.WorkingArea
$frameH = $form.Height - $form.ClientSize.Height
if ($form.Height -gt $wa0.Height) { $form.AutoScroll = $true; $form.ClientSize = New-Object Drawing.Size($form.ClientSize.Width, [Math]::Max(300, $wa0.Height - $frameH)) }
if ($form.Width -gt $wa0.Width) { $form.AutoScroll = $true; $form.ClientSize = New-Object Drawing.Size([Math]::Max(300, $wa0.Width - ($form.Width - $form.ClientSize.Width)), $form.ClientSize.Height) }

Refresh-Built
$stNow = Get-InstallState $Root
$tabs.SelectedTab = $(if ($stNow.VrBuilt -or $stNow.FlatBuilt) { $tabPlay } else { $tabInstall })
Set-Status $(if ($stNow.VrBuilt -or $stNow.FlatBuilt) { 'Ready. Choose your settings and press Play.' } else { 'First time here: choose your disc image, then press Install.' })
Write-LLog ("window built; installed: VR {0}, flat {1}, far land {2}; settings file {3}" -f $stNow.VrBuilt, $stNow.FlatBuilt, $stNow.FarBuilt, $(if (Test-Path -LiteralPath $IniFile) { 'exists' } else { 'not there yet' }))
if ($env:SKYO_BETA_GUITEST) {   # test hook: the window is built and filled, but never shown
    Write-Host ("GUITEST: form '{0}' built with {1} controls; Play enabled={2}; Install enabled={3}; iso box='{4}'; runtime choices={5}; status='{6}'" -f $form.Text, $form.Controls.Count, $btnPlay.Enabled, $btnInstall.Enabled, $txtIso.Text, $cmbRt.Items.Count, $lblStatus.Text)
    Write-Host ("GUITEST: far land box={0} remove-tools box={1} Build-far-land button visible={2} shadows enabled={3}" -f $chkFar.Checked, $chkTools.Checked, $btnFar.Visible, $script:Ctl['shadows'].Enabled)
    Write-Host ("GUITEST: settings: play={0} fullscreen={1} runtime='{2}' resolution='{3}' hotas={4}" -f (Get-PlayMode), $rbFull.Checked, $cmbRt.Text, $cmbRes.Text, $chkHotas.Checked); Write-Host ('GUITEST: resolution label: ' + $lblDesk.Text)
    Write-Host ("GUITEST: graphics: " + ((@('far', 'lightning', 'smooth', 'ufo', 'shadows', 'cliff', 'texpack', 'discram', 'vrres', 'vrmsaa', 'vraniso', 'flatmsaa', 'flatscale', 'flataniso') | ForEach-Object { "$_=" + (Get-OptionControlValue $_) }) -join ' '))
    Write-Host ("GUITEST: window {0}x{1} (working area of this screen {2}x{3})" -f $form.Width, $form.Height, $wa0.Width, $wa0.Height)
    if ($env:SKYO_BETA_FAIL -eq 'handler') { Invoke-Handler 'Play' { Do-Play } }
    if ($env:SKYO_BETA_GUITEST_REPORT) {   # test hook (B145): the report dialog and the message after it are built, never shown
        $u = New-ReportForm '' ''
        Write-Host ("REPORTTEST: runs={0} selected={1} mode='{2}' controls={3}" -f $u.Runs.Count, $u.lstRun.SelectedIndex, $u.cmbMode.SelectedItem, $u.Form.Controls.Count)
        foreach ($l in $u.lstRun.Items) { Write-Host "REPORTTEST: run | $l" }
        if ($u.cmbMoment) { Write-Host "REPORTTEST: moment selected=$($u.cmbMoment.SelectedIndex) '$($u.cmbMoment.SelectedItem)'"; foreach ($l in $u.cmbMoment.Items) { Write-Host "REPORTTEST: moment | $l" } }
        if ($env:SKYO_BETA_GUITEST_PNG) { $bmp = New-Object Drawing.Bitmap($u.Form.Width, $u.Form.Height); $u.Form.DrawToBitmap($bmp, (New-Object Drawing.Rectangle(0, 0, $u.Form.Width, $u.Form.Height))); $bmp.Save($env:SKYO_BETA_GUITEST_PNG); $bmp.Dispose() }
        Add-ReportPictures @($env:SKYO_BETA_GUITEST_REPORT -split ';')
        if ($u.chkPrivate) { Write-Host "REPORTTEST: private box enabled=$($u.chkPrivate.Enabled) checked=$($u.chkPrivate.Checked)"; if ($env:SKYO_BETA_GUITEST_PRIVATE -eq '1' -and $u.chkPrivate.Enabled) { $u.chkPrivate.Checked = $true } }
        $v = Get-ReportFormValues $u
        Write-Host ("REPORTTEST: pictures={0} note='{1}' run={2}" -f $v.Pictures.Count, $u.lblPic.Text, $(if ($v.RunDir) { Split-Path -Leaf $v.RunDir } else { '(none)' }))
        foreach ($c in $u.Form.Controls) { if ($c.Right -gt $u.Form.ClientSize.Width -or $c.Bottom -gt $u.Form.ClientSize.Height) { Write-Host "REPORTTEST: OUTSIDE the window: $($c.GetType().Name) '$($c.Text)'" } }
        $u.Form.Dispose()
        $z = New-BugReport $Root (Join-Path $env:SKYO_BETA_LOGDIR 'guitest_reports') $v
        $d = New-IssueForm $z (New-BetaIssueUrl @{ Happened = 'x'; Version = (Get-Latest-Version); Gpu = (Get-GpuText); Mode = 'flat'; ZipName = 'x.zip' }) $(if ($v.ContainsKey('PrivateResult')) { $v.PrivateResult } else { $null })
        if ($d.PrivateBox) { Write-Host "REPORTTEST: private zip $($d.PrivateBox.Text)" }
        Write-Host ("REPORTTEST: issue dialog controls={0} url={1}" -f $d.Form.Controls.Count, $d.Form.Tag)
        $d.Form.Dispose()
    }
    if ($env:SKYO_BETA_GUITEST_B2) {   # test: the launcher and the in-game menu share one file; the last change wins (B90)
        $sayB = { param($t) Write-Host "B2TEST: $t" }
        $showIni = { param($pat) Get-Content -LiteralPath $IniFile | Where-Object { $_ -match $pat } | ForEach-Object { $_ } }
        & $sayB ("start: far=" + (Get-OptionControlValue 'far') + " smooth=" + (Get-OptionControlValue 'smooth') + " lightning=" + (Get-OptionControlValue 'lightning') + " (play mode " + (Get-PlayMode) + ")")
        $script:Ctl['far'].SelectedIndex = 2      # the user picks 8 km in the launcher window
        $script:Ctl['lightning'].SelectedIndex = 1 # and lightning Low
        & $sayB ("user changed in the window: dirty = " + (($script:Dirty.Keys | Sort-Object) -join ','))
        $f = Read-SettingsIni $IniFile             # meanwhile the game's menu writes smooth and a different draw distance, and shadows
        $f.common['SKYO_VR_SMOOTH'] = '1'; $f.common['SKYO_FAR'] = '12000'; $f.common['SKYO_VR_SHADOW_START'] = '1'; Write-SettingsIni $IniFile $f
        Sync-FromFile                              # the window comes to the front again
        & $sayB ("after the window is activated: far=" + (Get-OptionControlValue 'far') + " (the user's own change stays) smooth=" + (Get-OptionControlValue 'smooth') + " shadows=" + (Get-OptionControlValue 'shadows') + " (taken from the file)")
        Save-Options $IniFile (Get-DirtyValues); $script:Dirty = @{}     # Play (the part that writes)
        & $sayB 'file after Play #1:'; & $showIni 'FAR|SMOOTH|SHADOW_START|LIGHTNING|^\[' | ForEach-Object { & $sayB "   $_" }
        $f = Read-SettingsIni $IniFile; $f.common['SKYO_FAR'] = '0'; $f.common['SKYO_LIGHTNING'] = 'full'; Write-SettingsIni $IniFile $f   # the game's menu again, after Play #1
        Save-Options $IniFile (Get-DirtyValues)    # Play #2 in the same window without touching anything
        & $sayB 'file after Play #2 (game changes since Play #1 must survive: far=0 lightning=full):'; & $showIni 'FAR|SMOOTH|SHADOW_START|LIGHTNING|^\[' | ForEach-Object { & $sayB "   $_" }
    }
    if ($env:SKYO_BETA_GUITEST -like '*.png') {
        $form.Show(); $form.Location = New-Object Drawing.Point(-3000, -3000)
        foreach ($pair in @(@($tabInstall, $env:SKYO_BETA_GUITEST), @($tabPlay, ($env:SKYO_BETA_GUITEST -replace '\.png$', '_play.png')), @($tabPlay, ($env:SKYO_BETA_GUITEST -replace '\.png$', '_vr.png')))) {
            if ($pair[1] -like '*_vr.png') { $rbPlayVr.Checked = $true }
            $tabs.SelectedTab = $pair[0]; $form.Update()
            $bmp = New-Object Drawing.Bitmap($form.Width, $form.Height); $form.DrawToBitmap($bmp, (New-Object Drawing.Rectangle(0, 0, $form.Width, $form.Height))); $bmp.Save($pair[1]); $bmp.Dispose()
            Write-Host "GUITEST: picture $($pair[1])"
        }
    }
    $timer.Stop(); $form.Dispose(); exit 0
}
[void]$form.ShowDialog()
Write-LLog 'launcher ended normally'
Set-ConsoleWindow 9
exit 0
