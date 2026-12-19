# Sky Odyssey beta launcher (Windows PowerShell 5.1 + WinForms; both are part of Windows 10/11). Double-click SkyOdysseyBeta.cmd.
#
# One window: 1. pick and check your disc image, 2. install (build) the VR program, the flat-screen program, or both on this PC,
# 3. choose a few settings, 4. Play, or make a bug report. Nothing here sends anything anywhere: the bug report is a local zip.
#
# Structure and the child-process handling are adapted from the app of ps2-native-recomp (app\app.ps1, MIT, Copyright (c) 2026 Samir Nuri,
# exoteric33; licence text in tools\beta\vendor\LICENSE-ps2-native-recomp.txt).
# Keep this file plain ASCII: Windows PowerShell 5.1 reads a file without a byte order mark in the ANSI code page.
#
# Test mode without a window:
#   -NoGui -Action Status | Check -Iso <file> | Settings | Launch | Play | Report | Install     (Play with -Hidden: no window, muted, ends after -Frames frames, log checked;
#   Install runs build_beta.ps1 in the console with the same options as the Install button: -NoFarLand = far land unticked, -RemoveTools = tools box ticked)
param(
    [switch]$NoGui,
    [ValidateSet('Status', 'Check', 'Settings', 'Launch', 'Play', 'Report', 'Install')][string]$Action = 'Status',
    [string]$Root = '',
    [string]$Iso = '',
    [ValidateSet('vr', 'flat')][string]$Mode = '',
    [switch]$Fullscreen,
    [switch]$SystemRuntime,
    [switch]$NoHotas,
    [switch]$NoShadows,
    [switch]$NoLightning,
    [string]$Resolution = '',
    [switch]$Hidden,
    [switch]$NoFarLand,
    [switch]$RemoveTools,
    [int]$Frames = 240
)
Set-StrictMode -Version 2
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
if (-not $Root) { $Root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot) }
$Root = [IO.Path]::GetFullPath($Root).TrimEnd('\')
. (Join-Path $PSScriptRoot 'beta_common.ps1')

$BetaDir = Join-Path $Root 'build\beta'
$StateFile = Join-Path $BetaDir 'launcher_state.txt'
$IniFile = Join-Path $Root 'saves\skyo_settings.ini'
$CardFile = Join-Path $Root 'saves\skyo_card.ps2'

# ------------------------------------------------------------------ the launcher's own little memory (disc path, last choices)
function Read-State {
    $s = @{ iso = ''; play = 'flat'; fullscreen = '0'; build = 'both'; far = '1'; rmtools = '0' }
    if (Test-Path -LiteralPath $StateFile) {
        foreach ($l in (Get-Content -LiteralPath $StateFile)) { $i = $l.IndexOf('='); if ($i -gt 0) { $s[$l.Substring(0, $i)] = $l.Substring($i + 1) } }
    }
    $s
}
function Save-State($s) {
    New-Item -ItemType Directory -Force -Path $BetaDir | Out-Null
    [IO.File]::WriteAllLines($StateFile, @($s.Keys | ForEach-Object { "$_=$($s[$_])" }))
}

# ------------------------------------------------------------------ settings: the choices <-> saves\skyo_settings.ini
# choices: Hotas, Shadows, Lightning (bool); SteamVr (bool); W, H (int). Keys not managed here stay as they are in the file.
function Get-Choices {
    $d = Get-BetaDefaults
    $f = Read-SettingsIni $IniFile
    $get = { param($sec, $key, $def) if ($f[$sec].Contains($key)) { $f[$sec][$key] } else { $def } }
    @{
        Hotas     = ((& $get 'common' 'SKYO_HOTAS' '1') -ne '0')
        Shadows   = ((& $get 'common' 'SKYO_VR_SHADOW_START' '1') -ne '0')
        Lightning = (((& $get 'flat' 'SKYO_LIGHTNING' 'full') -ne '0') -and ((& $get 'vr' 'SKYO_LIGHTNING' 'reduced') -ne '0'))
        SteamVr   = ((& $get 'vr' 'SKYO_VR_STEAMVR' '1') -ne '0')
        W         = [int](& $get 'flat' 'SKYO_FLAT_W' '1600')
        H         = [int](& $get 'flat' 'SKYO_FLAT_H' '900')
    }
}
function Save-Choices($c) {
    $s = Read-SettingsIni $IniFile
    $d = Get-BetaDefaults
    foreach ($sec in @('common', 'flat', 'vr')) { foreach ($k in $d[$sec].Keys) { if (-not $s[$sec].Contains($k)) { $s[$sec][$k] = $d[$sec][$k] } } }   # new keys of a newer version
    $s.common['SKYO_HOTAS'] = $(if ($c.Hotas) { '1' } else { '0' })
    $s.common['SKYO_VR_SHADOW_START'] = $(if ($c.Shadows) { '1' } else { '0' })
    $s.flat['SKYO_LIGHTNING'] = $(if ($c.Lightning) { 'full' } else { '0' })
    $s.vr['SKYO_LIGHTNING'] = $(if ($c.Lightning) { 'reduced' } else { '0' })
    $s.vr['SKYO_VR_STEAMVR'] = $(if ($c.SteamVr) { '1' } else { '0' })
    $s.flat['SKYO_FLAT_W'] = [string]$c.W
    $s.flat['SKYO_FLAT_H'] = [string]$c.H
    Write-SettingsIni $IniFile $s
}

# ------------------------------------------------------------------ Play
# $c = choices, $mode = vr|flat, $fullscreen. Returns @{ Process; Launch }. -Hidden (tests): no window, muted, ends after $frames frames.
function Start-Play($c, [string]$mode, [bool]$fullscreen, [bool]$hidden, [int]$frames) {
    $st = Get-InstallState $Root
    $exe = if ($mode -eq 'vr') { $st.VrExe } else { $st.FlatExe }
    if (-not (Test-Path -LiteralPath $exe)) { throw "The $mode program is not installed yet. Press 'Install' first." }
    # B88: the far land is optional; without it the game runs (far land OFF, no shadows / cliff faces / SMART mist; the landing guide needs only the terrain heights)
    Save-Choices $c
    $created = Ensure-Card $CardFile
    $out = Join-Path $Root ('runs\' + (Get-Date -Format 'yyyy-MM-dd_HH-mm-ss') + '_' + $mode)
    $cfg = @{ OutDir = $out; Fullscreen = $fullscreen; SteamVr = $c.SteamVr; Ini = $IniFile; Card = $CardFile; SelfTest = $hidden; Frames = $(if ($hidden) { $frames } else { 0 }) }
    $launch = New-GameLaunch $Root $mode $cfg
    New-Item -ItemType Directory -Force -Path $out | Out-Null
    $desc = @("launch: $($launch.Exe) $($launch.Args)", "in: $($launch.Cwd)", 'per-process environment:')
    foreach ($k in $launch.Env.Keys) { $desc += "  $k=$($launch.Env[$k])" }
    $desc += $launch.Notes
    if ($created) { $desc += "a new empty save card was created: $CardFile" }
    Set-Content -LiteralPath (Join-Path $out 'launch.txt') -Value (Hide-Private ($desc -join "`r`n"))
    $p = Start-GameProcess $launch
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
    $c = Get-Choices
    if ($PSBoundParameters.ContainsKey('NoHotas')) { $c.Hotas = -not $NoHotas }
    if ($NoShadows) { $c.Shadows = $false }
    if ($NoLightning) { $c.Lightning = $false }
    if ($SystemRuntime) { $c.SteamVr = $false }
    if ($Resolution -match '^(\d+)x(\d+)$') { $c.W = [int]$Matches[1]; $c.H = [int]$Matches[2] }
    $mode = if ($Mode) { $Mode } else { $state.play }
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
            Write-Host ("choices        : " + (($c.Keys | Sort-Object | ForEach-Object { "$_=$($c[$_])" }) -join ' '))
        }
        'Check' {
            $f = if ($Iso) { $Iso } else { $state.iso }
            $t = Test-IsoImage $f
            Write-Host "$(if ($t.Ok) { 'OK' } else { 'REJECTED' }): $($t.Message)"
            if ($t.Ok) { $state.iso = $f; Save-State $state }
            exit $(if ($t.Ok) { 0 } else { 2 })
        }
        'Settings' { Save-Choices $c; Get-Content -LiteralPath $IniFile }
        'Launch' {
            $cfg = @{ OutDir = (Join-Path $Root 'runs\(not started)'); Fullscreen = [bool]$Fullscreen; SteamVr = $c.SteamVr; Ini = $IniFile; Card = $CardFile }
            $l = New-GameLaunch $Root $mode $cfg
            Write-Host "$($l.Exe) $($l.Args)"; Write-Host "in $($l.Cwd)"
            foreach ($k in $l.Env.Keys) { Write-Host "  env $k=$($l.Env[$k])" }
            foreach ($n in $l.Notes) { Write-Host "  $n" }
        }
        'Play' {
            $r = Start-Play $c $mode ([bool]$Fullscreen) ([bool]$Hidden) $Frames
            foreach ($n in $r.Launch.Notes) { Write-Host "  $n" }
            Write-Host "started $($r.Launch.Game) (pid $($r.Process.Id)); logs: $($r.Out)"
            if ($Hidden) {
                if (-not $r.Process.WaitForExit(300000)) { & taskkill.exe /PID $r.Process.Id /T /F | Out-Null; Write-Host 'PLAY-TEST FAIL: still running after 300 s (killed)'; exit 1 }
                $info = New-Object 'Collections.Generic.List[string]'
                $fail = (Test-RunLog $r.Out $mode $r.Launch $r.Process.ExitCode $info)
                foreach ($l in $info) { Write-Host "  $l" }
                if ($fail.Count -gt 0) { foreach ($f in $fail) { Write-Host "PLAY-TEST FAIL: $f" }; exit 1 }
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
trap { [void][Windows.Forms.MessageBox]::Show(('The launcher stopped: ' + $_.Exception.Message + "`r`n`r`n" + $_.ScriptStackTrace), 'Sky Odyssey beta'); exit 1 }
try { Add-Type -Namespace SkyBeta -Name Native -MemberDefinition '[System.Runtime.InteropServices.DllImport("user32.dll")] public static extern bool SetProcessDPIAware();'; [void][SkyBeta.Native]::SetProcessDPIAware() } catch { }
[Windows.Forms.Application]::EnableVisualStyles()

$State = Read-State
$Child = $null
$Game = $null
$Seq = 0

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
$form.ClientSize = New-Object Drawing.Size(700, 746)
$form.StartPosition = 'CenterScreen'
$form.FormBorderStyle = 'FixedSingle'
$form.MaximizeBox = $false
$form.Font = New-Object Drawing.Font('Segoe UI', 9)
$form.AutoScaleDimensions = New-Object Drawing.SizeF(96, 96)
$form.AutoScaleMode = 'Dpi'

# 1. disc ------------------------------------------------------------
$g1 = New-Ctl Windows.Forms.GroupBox $form 10 8 680 92 '1. Your game disc (Sky Odyssey, USA version, as one .iso file)'
$txtIso = New-Ctl Windows.Forms.TextBox $g1 12 24 540 24
$btnBrowse = New-Ctl Windows.Forms.Button $g1 560 22 108 27 'Browse...'
$lblIso = New-Ctl Windows.Forms.Label $g1 12 54 656 34 'Not checked yet.'

# 2. install ---------------------------------------------------------
$g2 = New-Ctl Windows.Forms.GroupBox $form 10 106 680 278 '2. Install on this PC (builds the game from your disc; the first time takes 10 to 60 minutes)'
$pnBuild = New-Ctl Windows.Forms.Panel $g2 6 20 400 28
$rbBoth = New-Ctl Windows.Forms.RadioButton $pnBuild 6 4 150 22 'VR and flat'
$rbVrB = New-Ctl Windows.Forms.RadioButton $pnBuild 162 4 100 22 'VR only'
$rbFlatB = New-Ctl Windows.Forms.RadioButton $pnBuild 268 4 120 22 'Flat only'
$btnInstall = New-Ctl Windows.Forms.Button $g2 480 20 90 28 'Install'
$btnCancel = New-Ctl Windows.Forms.Button $g2 578 20 90 28 'Cancel'
$btnCancel.Enabled = $false
$chkFar = New-Ctl Windows.Forms.CheckBox $g2 12 52 460 22 'Far land (recommended, about 0.7 GB, a few minutes)'
$btnFar = New-Ctl Windows.Forms.Button $g2 480 50 188 26 'Build far land'
$chkTools = New-Ctl Windows.Forms.CheckBox $g2 12 76 660 22 'Remove build tools after install (saves about 0.9 GB; updating downloads them again)'
$bar = New-Ctl Windows.Forms.ProgressBar $g2 12 102 656 16
$lblStep = New-Ctl Windows.Forms.Label $g2 12 122 656 18 ''
$txtLog = New-Ctl Windows.Forms.TextBox $g2 12 144 656 100
$txtLog.Multiline = $true; $txtLog.ReadOnly = $true; $txtLog.ScrollBars = 'Vertical'; $txtLog.Font = New-Object Drawing.Font('Consolas', 8)
$lblBuilt = New-Ctl Windows.Forms.Label $g2 12 250 656 22 ''

# 3. settings --------------------------------------------------------
$g3 = New-Ctl Windows.Forms.GroupBox $form 10 390 680 224 '3. Settings (saved in saves\skyo_settings.ini when you press Play)'
$lblWhat = New-Ctl Windows.Forms.Label $g3 12 26 80 20 'Play:'
$pnPlay = New-Ctl Windows.Forms.Panel $g3 90 22 400 26   # radio buttons that belong together sit in their own panel
$rbPlayVr = New-Ctl Windows.Forms.RadioButton $pnPlay 6 2 160 22 'VR (headset)'
$rbPlayFlat = New-Ctl Windows.Forms.RadioButton $pnPlay 172 2 200 22 'Flat (screen)'
$lblFlat = New-Ctl Windows.Forms.Label $g3 12 58 80 20 'Flat:'
$pnWin = New-Ctl Windows.Forms.Panel $g3 90 54 220 26
$rbWin = New-Ctl Windows.Forms.RadioButton $pnWin 6 2 90 22 'Window'
$rbFull = New-Ctl Windows.Forms.RadioButton $pnWin 100 2 110 22 'Full screen'
$lblRes = New-Ctl Windows.Forms.Label $g3 316 58 70 20 'Resolution:'
$cmbRes = New-Ctl Windows.Forms.ComboBox $g3 392 54 130 24
$cmbRes.DropDownStyle = 'DropDown'
[void]$cmbRes.Items.AddRange(@('1280x720', '1600x900', '1920x1080', '2560x1440', '3840x2160'))
$lblVr = New-Ctl Windows.Forms.Label $g3 12 92 80 20 'VR runtime:'
$cmbRt = New-Ctl Windows.Forms.ComboBox $g3 96 88 400 24
$cmbRt.DropDownStyle = 'DropDownList'
$chkHotas = New-Ctl Windows.Forms.CheckBox $g3 96 124 500 22 'HOTAS / joystick input on (turn off if a stick or throttle confuses the game)'
$chkShadows = New-Ctl Windows.Forms.CheckBox $g3 96 150 500 22 'Sun shadows of the land (a bit slower; Shift+F10 in flight)'
$chkLight = New-Ctl Windows.Forms.CheckBox $g3 96 176 500 22 'Lightning light (Shift+F8 in flight)'
$lblIni = New-Ctl Windows.Forms.Label $g3 12 200 656 20 ''

# 4. play ------------------------------------------------------------
$btnPlay = New-Ctl Windows.Forms.Button $form 10 622 220 44 'Play'
$btnPlay.Font = New-Object Drawing.Font('Segoe UI', 12, [Drawing.FontStyle]::Bold)
$btnReport = New-Ctl Windows.Forms.Button $form 240 622 220 44 'Make bug report'
$btnFolder = New-Ctl Windows.Forms.Button $form 470 622 220 44 'Open install folder'
$lblStatus = New-Ctl Windows.Forms.Label $form 10 676 680 60 ''
$lblStatus.AutoSize = $false

$rt = Get-OpenXrRuntimes
[void]$cmbRt.Items.Add($(if ($rt.SteamVr) { 'SteamVR (found on this PC)' } else { 'SteamVR (not found: install SteamVR first)' }))
[void]$cmbRt.Items.Add('The system default OpenXR runtime')

function Set-Status([string]$text) { $lblStatus.Text = $text; $form.Update() }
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
    $chkShadows.Enabled = ($st.FarBuilt -or -not ($st.VrBuilt -or $st.FlatBuilt))   # B88: sun shadows of the land need the far land
    $chkShadows.Text = $(if ($chkShadows.Enabled) { 'Sun shadows of the land (a bit slower; Shift+F10 in flight)' } else { 'Sun shadows of the land (needs the far land: press Build far land)' })
    $isFlat = $rbPlayFlat.Checked
    foreach ($c in @($pnWin, $cmbRes, $lblFlat, $lblRes)) { $c.Enabled = $isFlat }
    foreach ($c in @($cmbRt, $lblVr)) { $c.Enabled = -not $isFlat }
}
function Load-Choices {
    $c = Get-Choices
    $chkHotas.Checked = $c.Hotas; $chkShadows.Checked = $c.Shadows; $chkLight.Checked = $c.Lightning
    $cmbRt.SelectedIndex = $(if ($c.SteamVr) { 0 } else { 1 })
    $cmbRes.Text = "$($c.W)x$($c.H)"
    $lblIni.Text = "Settings file: saves\skyo_settings.ini"
}
function Read-Choices {
    $w = 1600; $h = 900
    if ($cmbRes.Text -match '^\s*(\d{3,5})\s*[xX]\s*(\d{3,5})\s*$') { $w = [int]$Matches[1]; $h = [int]$Matches[2] }
    @{ Hotas = $chkHotas.Checked; Shadows = $chkShadows.Checked; Lightning = $chkLight.Checked; SteamVr = ($cmbRt.SelectedIndex -eq 0); W = $w; H = $h }
}

$txtIso.Text = $State.iso
if (-not $txtIso.Text -and (Test-Path -LiteralPath (Join-Path $Root ('gamefiles\' + $Beta.IsoName)))) { $txtIso.Text = Join-Path $Root ('gamefiles\' + $Beta.IsoName) }   # an installed copy
$chkFar.Checked = ($State.far -ne '0'); $chkTools.Checked = ($State.rmtools -eq '1')
switch ($State.build) { 'vr' { $rbVrB.Checked = $true } 'flat' { $rbFlatB.Checked = $true } default { $rbBoth.Checked = $true } }
if ($State.play -eq 'vr') { $rbPlayVr.Checked = $true } else { $rbPlayFlat.Checked = $true }
if ($State.fullscreen -eq '1') { $rbFull.Checked = $true } else { $rbWin.Checked = $true }
Load-Choices
if (-not (Get-InstallState $Root).FlatBuilt -and (Get-InstallState $Root).VrBuilt) { $rbPlayVr.Checked = $true }

function Check-Iso {
    $lblIso.ForeColor = [Drawing.Color]::Black
    $lblIso.Text = 'Checking... (about 10 seconds)'
    $form.Cursor = [Windows.Forms.Cursors]::WaitCursor; $form.Update()
    try { $t = Test-IsoImage $txtIso.Text.Trim('"', ' ') } finally { $form.Cursor = [Windows.Forms.Cursors]::Default }
    $lblIso.Text = $t.Message
    $lblIso.ForeColor = $(if ($t.Ok) { [Drawing.Color]::DarkGreen } else { [Drawing.Color]::Firebrick })
    if ($t.Ok) { $State.iso = $txtIso.Text.Trim('"', ' '); Save-State $State }
    $t.Ok
}
$btnBrowse.Add_Click({
    $d = New-Object Windows.Forms.OpenFileDialog
    $d.Filter = 'Disc image (*.iso)|*.iso|All files|*.*'
    $d.Title = 'Choose your Sky Odyssey (USA) disc image'
    if ($d.ShowDialog() -eq 'OK') { $txtIso.Text = $d.FileName; [void](Check-Iso) }
})
$txtIso.Add_Leave({ if ($txtIso.Text.Trim() -ne '' -and $txtIso.Text.Trim('"', ' ') -ne $State.iso) { [void](Check-Iso) } })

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
    $script:Child = Start-Child $ps $args_
    $btnCancel.Enabled = $true
    Refresh-Built
    Set-Status 'Installing. You can leave this window open and do something else; it takes a while the first time.'
}
$btnInstall.Add_Click({ Start-Install $false })
$btnFar.Add_Click({ Start-Install $true })   # B88: the same install with the far land ticked: finished steps are skipped, only the far land is made
$btnCancel.Add_Click({
    Stop-Child $script:Child; $script:Child = $null
    $btnCancel.Enabled = $false
    Set-Status 'Stopped. Press Install again to continue where it stopped.'
    Refresh-Built
})

$timer = New-Object Windows.Forms.Timer
$timer.Interval = 400
$timer.Add_Tick({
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
            if ($code -eq 0) { $bar.Value = $bar.Maximum; $lblStep.Text = 'Done.'; Set-Status 'Installed. Choose your settings and press Play.' }
            elseif ($code -eq 2) { $lblStep.Text = 'The disc image was not accepted (see the box above).'; Set-Status 'The disc image was not accepted.' }
            else { $lblStep.Text = 'Stopped with an error (see the box above).'; Set-Status "The install stopped with an error. Nothing is lost: press Install to continue. If it happens again, press 'Make bug report'." }
            Refresh-Built
        }
    }
    if ($null -ne $script:Game -and $script:Game.Process.HasExited) {
        $code = $script:Game.Process.ExitCode
        Set-Status "The game closed (exit code $code). Logs: $($script:Game.Out)"
        $script:Game = $null
        Refresh-Built
    }
})
$timer.Start()

$btnPlay.Add_Click({
    try {
        $mode = if ($rbPlayVr.Checked) { 'vr' } else { 'flat' }
        $State.play = $mode; $State.fullscreen = $(if ($rbFull.Checked) { '1' } else { '0' }); Save-State $State
        $r = Start-Play (Read-Choices) $mode $rbFull.Checked $false 0
        $script:Game = $r
        $note = ($r.Launch.Notes -join ' ')
        Set-Status "Started $mode. $note`r`nLogs: $($r.Out)"
        Refresh-Built
    }
    catch { Set-Status ("Cannot start: " + $_.Exception.Message) }
})
$btnReport.Add_Click({
    try {
        $z = New-BugReport $Root ''
        Set-Status "Bug report saved (nothing was sent): $z`r`nPlease send this file to the tester contact."
        Start-Process explorer.exe -ArgumentList "/select,`"$z`""
    }
    catch { Set-Status ("The report failed: " + $_.Exception.Message) }
})
$btnFolder.Add_Click({ Start-Process explorer.exe -ArgumentList "`"$Root`"" })
foreach ($c in @($rbPlayVr, $rbPlayFlat)) { $c.Add_CheckedChanged({ Refresh-Built }) }
$form.Add_FormClosing({
    if ($null -ne $script:Child) {
        $a = [Windows.Forms.MessageBox]::Show('The install is still running. Stop it and close? (You can continue later.)', 'Sky Odyssey beta', 'YesNo', 'Question')
        if ($a -ne 'Yes') { $_.Cancel = $true; return }
        Stop-Child $script:Child
    }
    $timer.Stop()
})

Refresh-Built
Set-Status $(if ((Get-InstallState $Root).VrBuilt -or (Get-InstallState $Root).FlatBuilt) { 'Ready. Choose your settings and press Play.' } else { 'First time here: choose your disc image, then press Install.' })
if ($env:SKYO_BETA_GUITEST) {   # test hook: the window is built and filled, but never shown
    Write-Host ("GUITEST: form '{0}' built with {1} controls; Play enabled={2}; Install enabled={3}; iso box='{4}'; runtime choices={5}; status='{6}'" -f $form.Text, $form.Controls.Count, $btnPlay.Enabled, $btnInstall.Enabled, $txtIso.Text, $cmbRt.Items.Count, $lblStatus.Text)
    Write-Host ("GUITEST: far land box={0} remove-tools box={1} Build-far-land button visible={2} shadows enabled={3}" -f $chkFar.Checked, $chkTools.Checked, $btnFar.Visible, $chkShadows.Enabled)
    Write-Host ("GUITEST: settings boxes: hotas={0} shadows={1} lightning={2} runtime='{3}' resolution='{4}' play={5}" -f $chkHotas.Checked, $chkShadows.Checked, $chkLight.Checked, $cmbRt.Text, $cmbRes.Text, $(if ($rbPlayVr.Checked) { 'vr' } else { 'flat' }))
    if ($env:SKYO_BETA_GUITEST -like '*.png') { $form.Show(); $form.Location = New-Object Drawing.Point(-3000, -3000); $bmp = New-Object Drawing.Bitmap($form.Width, $form.Height); $form.DrawToBitmap($bmp, (New-Object Drawing.Rectangle(0, 0, $form.Width, $form.Height))); $bmp.Save($env:SKYO_BETA_GUITEST); Write-Host "GUITEST: picture $env:SKYO_BETA_GUITEST" }
    $timer.Stop(); $form.Dispose(); exit 0
}
[void]$form.ShowDialog()
