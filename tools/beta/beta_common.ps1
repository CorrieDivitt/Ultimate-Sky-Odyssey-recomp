# Sky Odyssey beta: shared functions of build_beta.ps1, selftest.ps1 and SkyOdysseyBeta.ps1 (dot-sourced; nothing runs here).
# Plain ASCII on purpose: Windows PowerShell 5.1 reads a file without a byte order mark in the ANSI code page.
#
# Parts adapted from the app of ps2-native-recomp (MIT, Copyright (c) 2026 Samir Nuri, exoteric33; app\app.ps1 New-HomePattern /
# Hide-Home and app\report.ps1 Hide-Private): the "hide the player's name in logs" rules. Licence text: tools\beta\vendor\LICENSE-ps2-native-recomp.txt.

Set-StrictMode -Version 2

# Started from a PowerShell 7 window, Windows PowerShell 5.1 inherits PowerShell 7's module folders and then does not find its own commands
# (Get-FileHash: the install stopped at step 1). Use Windows' own module folders, for this process and its children only. SKYO_BETA_MODPATH_OLD=1 = as before.
if ($PSVersionTable.PSVersion.Major -le 5 -and $env:SKYO_BETA_MODPATH_OLD -ne '1') {
    $mp = [Environment]::GetEnvironmentVariable('PSModulePath', 'Machine')
    if (-not $mp) { $mp = Join-Path $env:SystemRoot 'System32\WindowsPowerShell\v1.0\Modules' }
    $env:PSModulePath = $mp
}

# ---------------------------------------------------------------- what is pinned (one place)
$Beta = @{
    IsoSize   = 2298281984
    IsoMd5    = 'c2c0bc4a5bd51cef46d7aafb1386530f'
    SlusMd5   = '4d042d87f972752766f630f58d5def77'
    IsoName   = 'Sky Odyssey (USA).iso'
    PnrUrl    = 'https://github.com/exoteric33/ps2-native-recomp.git'
    PnrBase   = 'b33a00b495a58476b037090f9ff30070fd18a61c'
    Patches   = @('skyo_trial_and_tap', 'skyo_flat', 'skyo_hitch', 'skyo_f9', 'skyo_flat6', 'skyo_own_range', 'skyo_flat8', 'skyo_land_tag',
                  'skyo_minimap_clamp', 'skyo_speed_cap', 'skyo_hotas_recentre', 'skyo_halt_guard', 'skyo_pad_menu', 'skyo_pause_step', 'skyo_exfat', 'skyo_quicksave', 'skyo_qol', 'skyo_speedrun_search', 'skyo_rumble', 'skyo_diag', 'skyo_report', 'skyo_input_probe', 'skyo_pad_map', 'skyo_hotas_map', 'skyo_listen', 'skyo_borderless', 'skyo_ra_game', 'skyo_linux', 'skyo_vu0_calls', 'skyo_log_lock', 'skyo_night_blend')
    VkTag     = 'v1.4.363'
    VkUrl     = 'https://github.com/KhronosGroup/Vulkan-Headers/archive/refs/tags/v1.4.363.zip'
    VkSha256  = '112c94f35e6ff2f85d4b92b50d0611883a6467dab202a2547312defb87351c16'
    OxrTag    = 'release-1.1.54'
    OxrUrl    = 'https://github.com/KhronosGroup/OpenXR-SDK/archive/refs/tags/release-1.1.54.zip'
    OxrSha256 = '2722e252af11acef581eb746f40d98c772258cfdd35d9f4b9b6e5ac8776407bf'
    NumpyUrl  = 'https://files.pythonhosted.org/packages/45/74/bb9161943fb65caf24e4bb04c788f5c7815e6cb78ac595e7f46781033c82/numpy-2.5.5-cp313-cp313-win_amd64.whl'
    NumpySha256 = 'e0608d1585557b68dcb6a70a41654f7536567960afad79d91752d2863b242b68'
    NumpyFile = 'numpy-2.5.5-cp313-cp313-win_amd64.whl'
    RaTag     = 'v12.5.0'   # rcheevos (MIT), for the launcher's RetroAchievements helper
    RaUrl     = 'https://github.com/RetroAchievements/rcheevos/archive/refs/tags/v12.5.0.zip'
    RaSha256  = 'c2f619e3f113631e1f780361f7ffdbb8c65dc85ff846438b6f2d396b0b830c27'
    VrGame    = 'skyo_beta'
    FlatGame  = 'skyo_flat_beta'
}

# ---------------------------------------------------------------- B145: the tester bug report, its switches (ONE place)
# Every part is ON by default; set the variable to 0 (an environment variable in the window that starts the launcher) to get the earlier behaviour back.
#   SKYO_BETA_REPORT_FORM=0      "Make bug report" makes the zip at once, with no dialog (no description, no pictures, no run list)
#   SKYO_BETA_REPORT_RUNPICK=0   no run list and no "crashed" marks: the zip holds the run folder changed last, only
#   SKYO_BETA_LOG_HEAD=0         a long log is cut to its end only (the first 1000 lines are not kept)
#   SKYO_BETA_CRASH_OFFER=0      no "make a report now?" question after the game crashed
#   SKYO_BETA_REPORT_PRIVACY=0   the earlier name filter only (folder names outside the Windows user folder stay)
#   SKYO_BETA_REPORT_ISSUE=0     no GitHub issue message after the zip is made
#   SKYO_BETA_REPORT_MOMENT=0    no list of in-game reports (F9): the zip takes the newest one in saves\reports, whichever run it is from (6 MB in all)
#   SKYO_BETA_REPORT_PRIVATE=0   no "private zip with the quick save" checkbox and no "Private quick save" line in the report (B147)
# Not switchable (safety): only .txt .log .ini .png .jpg and verified text .inputs files ever go into the zip.
function Test-BetaSwitch([string]$name) { [Environment]::GetEnvironmentVariable($name) -ne '0' }

# Where "Open GitHub issue page" goes. IssueTemplate: leave '' while the issue form is not on GitHub (the link carries title + body);
# set it to 'bug_report.yml' once .github\ISSUE_TEMPLATE\bug_report.yml is on the default branch (the link then fills the form's fields).
$BetaIssueUrl = 'https://github.com/CorrieDivitt/Ultimate-Sky-Odyssey-recomp/issues/new'
$BetaIssueTemplate = 'bug_report.yml'

function Get-BetaRoot {
    # the install folder: the parent of tools\
    $here = Split-Path -Parent $PSCommandPath
    Split-Path -Parent (Split-Path -Parent $here)
}

function ConvertTo-Fwd([string]$path) { $path -replace '\\', '/' }

# ---------------------------------------------------------------- the disc image
# Returns @{ Ok; Message; Md5; Size }. Only the one documented USA image is accepted.
function Test-IsoImage([string]$path, [switch]$SkipMd5) {
    $r = @{ Ok = $false; Message = ''; Md5 = ''; Size = 0 }
    if ([string]::IsNullOrWhiteSpace($path)) { $r.Message = 'No disc image chosen.'; return $r }
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { $r.Message = "The file does not exist: $path"; return $r }
    $item = Get-Item -LiteralPath $path
    $r.Size = [int64]$item.Length
    $ext = $item.Extension.ToLowerInvariant()
    if ($ext -in @('.cue', '.chd', '.cso', '.zso', '.ecm', '.gz', '.zip', '.7z', '.rar', '.nrg', '.mdf', '.ccd', '.img', '.bin', '.dax')) {
        $r.Message = "This is a '$ext' file. The beta needs the plain disc image as a single .iso file (the USA disc, SLUS-20134). Convert it to .iso first."
        return $r
    }
    if ($r.Size -ne $Beta.IsoSize) {
        $r.Message = ("This is not the documented disc image. Its size is {0:N0} bytes; the USA version (SLUS-20134, disc image 'Sky Odyssey (USA).iso') is {1:N0} bytes. " +
            "Other regions, trimmed or compressed images, and a different dump do not work in this beta.") -f $r.Size, $Beta.IsoSize
        return $r
    }
    if ($SkipMd5) { $r.Ok = $true; $r.Message = 'Size matches (MD5 not checked).'; return $r }
    $r.Md5 = (Get-FileHash -LiteralPath $path -Algorithm MD5).Hash.ToLowerInvariant()
    if ($r.Md5 -ne $Beta.IsoMd5) {
        $r.Message = "The size is right but the content is not: MD5 $($r.Md5), expected $($Beta.IsoMd5). This looks like a modified or damaged dump of the disc. Please dump the disc again."
        return $r
    }
    $r.Ok = $true
    $r.Message = "Disc image verified (USA, SLUS-20134, MD5 $($r.Md5))."
    return $r
}

# ---------------------------------------------------------------- settings file (contract with the game: <install>\saves\skyo_settings.ini)
# Sections [common] [flat] [vr], keys = environment variable names (SKYO_*, PS2_*), values as the environment value. env > [mode] section > [common] > built-in.
# The in-game PC OPTIONS menu and this launcher read and write the SAME keys in the SAME section (the menu writes a row into its own section: [common] for
# most rows, [flat] / [vr] for the window and headset rows). The last change wins. B90.
#
# The option table: every option that affects speed or that the launcher manages.
#   Id      short name used by the launcher
#   Key     the environment name in the file
#   Sec     the section the in-game menu writes it to (and the launcher too)
#   Low     the LOW-END value: written into a NEW settings file (vanilla look, cheapest)
#   Built   the value the game uses when an EXISTING file does not have the key (the beta's built-in default); BuiltVr where VR differs
#   New     what a NEW file gets when it is not Low (B242: clouds and forest); the 'Runs on most PCs' choice still uses Low
#   Also    a second key that moves with it: name -> @(off value, on value)
function Get-BetaOptions {
    @(
        @{ Id = 'hotas';     Key = 'SKYO_HOTAS';             Sec = 'common'; Low = '1';      Built = '1' },
        @{ Id = 'steamvr';   Key = 'SKYO_VR_STEAMVR';        Sec = 'vr';     Low = '1';      Built = '1' },
        @{ Id = 'far';       Key = 'SKYO_FAR';               Sec = 'common'; Low = '0';      Built = 'max' },
        @{ Id = 'shadows';   Key = 'SKYO_VR_SHADOW_START';   Sec = 'common'; Low = '0';      Built = '1' },
        @{ Id = 'cliff';     Key = 'SKYO_FAR_SKIRT_SEA';     Sec = 'common'; Low = '0';      Built = '0' },
        @{ Id = 'lightning'; Key = 'SKYO_LIGHTNING';         Sec = 'common'; Low = '0';      Built = 'full'; BuiltVr = 'reduced' },
        @{ Id = 'clouds';    Key = 'SKYO_VR_CLOUD_AMOUNT';   Sec = 'common'; Low = '0';      Built = '2'; New = '2' },   # B239: 0 none, 1 few, 2 normal, 3 many (docs\SKY.md); B242: 0 also skips the cloud memory
        @{ Id = 'forest';    Key = 'SKYO_VR_FOREST_LEVEL';   Sec = 'common'; Low = '0';      Built = '3'; New = '1' },   # B284: the program's own level is 3, a new file starts light; B242: tree crowns, 0 off, 1 light, 2 normal, 3 full (docs\FOREST.md)
        @{ Id = 'smooth';    Key = 'SKYO_VR_SMOOTH';         Sec = 'common'; Low = '0';      Built = '1' },
        @{ Id = 'ufo';       Key = 'SKYO_UFO_LOOK';          Sec = 'common'; Low = '0';      Built = '2'; Also = @{ SKYO_UFO_GLOW = @('0', '1') } },
        @{ Id = 'texpack';   Key = 'SKYO_VR_TEXPACK_START';  Sec = 'common'; Low = '0';      Built = '1' },
        @{ Id = 'discram';   Key = 'SKYO_DISC_RAM';          Sec = 'common'; Low = '0';      Built = '1' },
        @{ Id = 'vrres';     Key = 'SKYO_VR_RES';            Sec = 'vr';     Low = '1.0';    Built = '1.4' },
        @{ Id = 'vrmsaa';    Key = 'SKYO_VR_MSAA';           Sec = 'vr';     Low = '2';      Built = '8' },
        @{ Id = 'vraniso';   Key = 'SKYO_VR_ANISO';          Sec = 'vr';     Low = '4';      Built = '16' },
        @{ Id = 'flatmsaa';  Key = 'SKYO_FLAT_MSAA';         Sec = 'flat';   Low = '2';      Built = '8' },
        @{ Id = 'flatscale'; Key = 'SKYO_FLAT_SCALE';        Sec = 'flat';   Low = '1.00';   Built = '1.00' },
        @{ Id = 'flataniso'; Key = 'SKYO_FLAT_ANISO';        Sec = 'flat';   Low = '4';      Built = '16' },
        @{ Id = 'skipreplay'; Key = 'SKYO_SKIP_REPLAY_SAVE'; Sec = 'common'; Low = '1'; Built = '1' },
        @{ Id = 'skipintro'; Key = 'SKYO_SKIP_INTRO';       Sec = 'common'; Low = '2';      Built = '2' },   # off = 0, on = 2 (docs\INTRO_SKIP.md; on is the game's default)
        @{ Id = 'resw';      Key = 'SKYO_FLAT_W';            Sec = 'flat';   Low = '';       Built = '1600' },
        @{ Id = 'resh';      Key = 'SKYO_FLAT_H';            Sec = 'flat';   Low = '';       Built = '900' },
        @{ Id = 'borderless'; Key = 'SKYO_FLAT_BORDERLESS';  Sec = 'flat';   Low = '0';      Built = '0' }   # B162: Window without title bar and frame, up to the whole monitor
    )
}

# The size of the primary monitor in pixels (the desktop). Needs Windows Forms and a DPI-aware process (the launcher window sets that); falls back to 1920x1080.
function Get-DesktopSize {
    try {
        Add-Type -AssemblyName System.Windows.Forms
        $b = [Windows.Forms.Screen]::PrimaryScreen.Bounds
        if ($b.Width -ge 640 -and $b.Height -ge 480) { return @{ W = [int]$b.Width; H = [int]$b.Height } }
    } catch { }
    @{ W = 1920; H = 1080 }
}

# B91: the folder of the launcher log: the one this launcher run is writing to ($script:LogDir), else <install>\logs, else %LOCALAPPDATA%\SkyOdysseyBeta (the fallback).
function Get-LauncherLogDir([string]$root) {
    $d = ''
    try { $d = [string]$script:LogDir } catch { }
    if ($d -and (Test-Path -LiteralPath $d)) { return $d }
    $a = Join-Path $root 'logs'
    if (Test-Path -LiteralPath (Join-Path $a 'launcher.log')) { return $a }
    $b = Join-Path ([string]$env:LOCALAPPDATA) 'SkyOdysseyBeta'
    if (Test-Path -LiteralPath (Join-Path $b 'launcher.log')) { return $b }
    $a
}

# B91: the size the flat game's WINDOW gets. The game (host/window.cpp, window_size_fits_work_area) turns a "window" into borderless full screen when its client
# size plus the frame (16 x 47 px) does not fit the primary monitor's WORK AREA (the desktop minus the task bar); the launcher's first start wrote the monitor's own
# pixels (e.g. 3440x1440 with a 3440x1400 work area), so Window was always full screen (B90 fault). A requested size that fits is kept; otherwise (B162) the
# largest one of the same shape that fits. $borderless: no frame, so everything up to the whole monitor fits. SKYO_BETA_WINDOW_FIT=0 = off (the requested size goes through as before). Returns @{ W; H; Fits; Work } .
function Get-FlatWindowSize([int]$w, [int]$h, [bool]$borderless = $false) {
    $wa = $null
    try { Add-Type -AssemblyName System.Windows.Forms; $sc = [Windows.Forms.Screen]::PrimaryScreen; $r = $(if ($borderless) { $sc.Bounds } else { $sc.WorkingArea }); if ($r.Width -ge 640 -and $r.Height -ge 480) { $wa = $r } } catch { }
    if ($w -lt 320 -or $h -lt 240) { $w = 1600; $h = 900 }
    if (-not $wa) { return @{ W = $w; H = $h; Fits = $true; Work = 'unknown' } }
    $work = "$($wa.Width)x$($wa.Height)"
    $fw = 16; $fh = 47; if ($borderless) { $fw = 0; $fh = 0 }
    if (($w + $fw) -le $wa.Width -and ($h + $fh) -le $wa.Height) { return @{ W = $w; H = $h; Fits = $true; Work = $work } }
    $room = $(if ($borderless) { 0 } else { 24 })   # a little air, so the centred window does not touch the task bar
    $k = [math]::Min(($wa.Width - $fw) / $w, ($wa.Height - $fh - $room) / $h)
    @{ W = [int]([math]::Floor($w * $k / 2) * 2); H = [int]([math]::Floor($h * $k / 2) * 2); Fits = $false; Work = $work }
}

# The settings of a NEW file (no settings file exists yet): the non-speed settings of the beta plus the LOW-END value of every speed option (B90).
function Get-BetaDefaults {
    $c = [ordered]@{
        SKYO_HOTAS               = '1'
        SKYO_LANDING_GUIDE       = 'any'
        SKYO_OPEN_WORLD          = '1'
        SKYO_VR_LAND_OWN         = '1'
        SKYO_VR_SUN_SHADOWS      = '1'
        SKYO_FLIGHT_CEILING      = '30000'
        SKYO_FLIGHT_DENSITY_HOLD = '1'
        SKYO_SPORTS_MODEL        = '1'
    }
    $f = [ordered]@{}
    $v = [ordered]@{ SKYO_VR_STEAMVR = '1' }
    $d = Get-DesktopSize
    foreach ($o in (Get-BetaOptions)) {
        if ($o.Id -eq 'hotas' -or $o.Id -eq 'steamvr') { continue }
        $low = $(if ($o.Contains('New')) { $o.New } else { $o.Low })
        if ($o.Id -eq 'resw') { $low = [string]$d.W } elseif ($o.Id -eq 'resh') { $low = [string]$d.H }
        $sec = $(if ($o.Sec -eq 'common') { $c } elseif ($o.Sec -eq 'flat') { $f } else { $v })
        $sec[$o.Key] = $low
        if ($o.Contains('Also')) { foreach ($k in $o.Also.Keys) { $sec[$k] = $o.Also[$k][0] } }
    }
    @{ common = $c; flat = $f; vr = $v }
}
# The non-speed settings only (what an EXISTING file gets when it lacks them: a newer version's keys; the speed options of an existing file are never added).
function Get-BetaNonSpeedDefaults {
    $d = Get-BetaDefaults
    $s = @{ common = [ordered]@{}; flat = [ordered]@{}; vr = [ordered]@{} }
    foreach ($k in @('SKYO_HOTAS', 'SKYO_LANDING_GUIDE', 'SKYO_OPEN_WORLD', 'SKYO_VR_LAND_OWN', 'SKYO_VR_SUN_SHADOWS', 'SKYO_FLIGHT_CEILING', 'SKYO_FLIGHT_DENSITY_HOLD', 'SKYO_SPORTS_MODEL')) { $s.common[$k] = $d.common[$k] }
    $s.vr['SKYO_VR_STEAMVR'] = '1'
    $s
}

function Read-SettingsIni([string]$file) {
    $s = @{ common = [ordered]@{}; flat = [ordered]@{}; vr = [ordered]@{} }
    if (-not (Test-Path -LiteralPath $file)) { return $s }
    $sec = 'common'   # the game reads lines before any section header as [common]
    foreach ($line in (Get-Content -LiteralPath $file)) {
        $t = $line.Trim()
        if ($t -eq '' -or $t.StartsWith(';') -or $t.StartsWith('#')) { continue }
        if ($t -match '^\[(\w+)\]$') { $sec = $Matches[1].ToLowerInvariant(); if (-not $s.ContainsKey($sec)) { $s[$sec] = [ordered]@{} }; continue }
        $i = $t.IndexOf('=')
        if ($i -gt 0 -and $sec) { $s[$sec][$t.Substring(0, $i).Trim()] = $t.Substring($i + 1).Trim() }
    }
    $s
}

function Write-SettingsIni([string]$file, $settings) {
    $dir = Split-Path -Parent $file
    if ($dir -and -not (Test-Path -LiteralPath $dir)) { New-Item -ItemType Directory -Force -Path $dir | Out-Null }
    $o = New-Object 'Collections.Generic.List[string]'
    $o.Add('; Sky Odyssey beta settings. Written by the launcher (SkyOdysseyBeta) and by the in-game PC OPTIONS menu. Keys are the game''s environment variable names.')
    $o.Add('; An environment variable of the same name overrides this file; this file overrides the built-in value. Delete a line to get the built-in value.')
    $secs = @('common', 'flat', 'vr') + @($settings.Keys | Where-Object { $_ -notin @('common', 'flat', 'vr') })   # sections of other names are kept
    foreach ($sec in $secs) {
        $o.Add('')
        $o.Add("[$sec]")
        if ($settings.ContainsKey($sec)) { foreach ($k in $settings[$sec].Keys) { $o.Add("$k=$($settings[$sec][$k])") } }
    }
    # ASCII, CRLF lines, no BOM; written to a temporary file and moved over the old one (a crash never leaves half a file)
    $tmp = $file + '.tmp'
    [IO.File]::WriteAllLines($tmp, $o.ToArray(), (New-Object Text.ASCIIEncoding))
    Move-Item -LiteralPath $tmp -Destination $file -Force
}

# The value the game will use for an option in this mode: [mode] section > [common] > the beta's built-in value. $f = Read-SettingsIni result.
function Get-OptionValue($f, $o, [string]$mode) {
    $first = $(if ($o.Sec -eq 'common') { $mode } else { $o.Sec })   # a headset / window option is read from its own section whatever mode is shown
    foreach ($sec in @($first, 'common')) { if ($f.ContainsKey($sec) -and $f[$sec].Contains($o.Key) -and [string]$f[$sec][$o.Key] -ne '') { return [string]$f[$sec][$o.Key] } }
    if ($mode -eq 'vr' -and $o.Contains('BuiltVr')) { return $o.BuiltVr }
    $o.Built
}
# All options as the file says (an absent file = the low-end values, B90). Returns id -> value text.
function Get-AllChoices([string]$file, [string]$mode) {
    $r = @{}
    $exists = Test-Path -LiteralPath $file
    $f = Read-SettingsIni $file
    $low = Get-BetaDefaults
    foreach ($o in (Get-BetaOptions)) {
        if ($exists) { $r[$o.Id] = Get-OptionValue $f $o $mode }
        else {
            $sec = $(if ($o.Sec -eq 'common') { $low.common } elseif ($o.Sec -eq 'flat') { $low.flat } else { $low.vr })
            $r[$o.Id] = $(if ($sec.Contains($o.Key)) { [string]$sec[$o.Key] } else { $o.Low })
        }
    }
    $r
}
# Writes the CHANGED options only (id -> value): a new file starts from the low-end defaults, an existing file keeps every other line and only gets the
# non-speed keys it lacks. A [common] option is also removed from [flat] / [vr] so the value written here wins in both modes (the game reads [mode] after [common]).
function Save-Options([string]$file, $changed) {
    $exists = Test-Path -LiteralPath $file
    $s = Read-SettingsIni $file
    $base = $(if ($exists) { Get-BetaNonSpeedDefaults } else { Get-BetaDefaults })
    foreach ($sec in @('common', 'flat', 'vr')) { foreach ($k in $base[$sec].Keys) { if (-not $s[$sec].Contains($k)) { $s[$sec][$k] = $base[$sec][$k] } } }
    foreach ($o in (Get-BetaOptions)) {
        if (-not $changed.ContainsKey($o.Id)) { continue }
        $v = [string]$changed[$o.Id]
        $s[$o.Sec][$o.Key] = $v
        if ($o.Sec -eq 'common') { foreach ($m in @('flat', 'vr')) { if ($s[$m].Contains($o.Key)) { $s[$m].Remove($o.Key) } } }
        if ($o.Contains('Also')) { foreach ($k in $o.Also.Keys) { $s[$o.Sec][$k] = $(if ($v -eq '0') { $o.Also[$k][0] } else { $o.Also[$k][1] }); if ($o.Sec -eq 'common') { foreach ($m in @('flat', 'vr')) { if ($s[$m].Contains($k)) { $s[$m].Remove($k) } } } } }
    }
    Write-SettingsIni $file $s
}

# Does this install's game code read the settings file? (the source of src\vr is in the install folder; B69 adds SKYO_SETTINGS_FILE to vr_bridge.cpp, the menu is in vr_options.h)
function Test-GameReadsSettingsFile([string]$root) {
    foreach ($n in @('vr_bridge.cpp', 'vr_options.h')) {
        $f = Join-Path $root "src\vr\$n"
        if ((Test-Path -LiteralPath $f) -and (Select-String -LiteralPath $f -SimpleMatch 'SKYO_SETTINGS_FILE' -Quiet)) { return $true }
    }
    $false
}

# ---------------------------------------------------------------- SteamVR
# The OpenXR runtimes the system knows (HKLM\SOFTWARE\Khronos\OpenXR\1\AvailableRuntimes: value names are runtime json paths) and the active one.
function Get-OpenXrRuntimes {
    $r = @{ SteamVr = $null; Active = $null; All = @() }
    try {
        $base = [Microsoft.Win32.RegistryKey]::OpenBaseKey([Microsoft.Win32.RegistryHive]::LocalMachine, [Microsoft.Win32.RegistryView]::Registry64)
        $k = $base.OpenSubKey('SOFTWARE\Khronos\OpenXR\1')
        if ($k) {
            $a = $k.GetValue('ActiveRuntime')
            if ($a) { $r.Active = [string]$a }
            $ar = $k.OpenSubKey('AvailableRuntimes')
            if ($ar) { $r.All = @($ar.GetValueNames() | Where-Object { $_ }) }
        }
    } catch { }
    foreach ($p in $r.All) { if ($p -match 'steamxr' -and (Test-Path -LiteralPath $p)) { $r.SteamVr = $p; break } }
    if (-not $r.SteamVr) {
        $cand = Join-Path ${env:ProgramFiles(x86)} 'Steam\steamapps\common\SteamVR\steamxr_win64.json'
        if (Test-Path -LiteralPath $cand) { $r.SteamVr = $cand }
    }
    $r
}

# ---------------------------------------------------------------- the version stamp
function Get-VersionInfo([string]$root) {
    $v = [ordered]@{ Describe = ''; Source = '' }
    $vf = Join-Path $root 'VERSION.txt'
    if (Test-Path -LiteralPath $vf) {
        foreach ($l in (Get-Content -LiteralPath $vf)) { if ($l -match '^describe=(.*)$') { $v.Describe = $Matches[1] } }
        $v.Source = 'VERSION.txt'
    }
    if (-not $v.Describe -and (Test-Path -LiteralPath (Join-Path $root '.git'))) {
        try { $d = & git -c "safe.directory=$($root -replace '\\','/')" -C $root describe --tags --always --dirty 2>$null; if ($d) { $v.Describe = [string]$d; $v.Source = 'git' } } catch { }
    }
    if (-not $v.Describe) { $v.Describe = 'unknown'; $v.Source = 'none' }
    $v
}

# B163: the zip was unzipped over an older install and the game was not rebuilt yet. Returns the versions, or $null when there is nothing to update
# (nothing stamped, no VERSION.txt, the same version). SKYO_BETA_UPDATE_NOTICE=0 = never say so.
function Get-PendingUpdate([string]$root) {
    if ($env:SKYO_BETA_UPDATE_NOTICE -eq '0') { return $null }
    $stamp = Join-Path $root 'build\beta\version.txt'
    if (-not (Test-Path -LiteralPath $stamp)) { return $null }
    $new = Get-VersionInfo $root
    if ($new.Source -ne 'VERSION.txt') { return $null }
    $first = [string](Get-Content -LiteralPath $stamp -TotalCount 1)
    if ($first -notmatch 'version: (.+) \(from ') { return $null }
    $old = $Matches[1]
    if ($old -eq $new.Describe) { return $null }
    @{ Old = $old; New = $new.Describe }
}

# B164: the launcher's RetroAchievements helper (skyo_ra.exe, built by build_beta.ps1; its data is in <install>\ra, never in a report)
function Get-RaExe([string]$root) { Join-Path $root 'build\beta\ra\skyo_ra.exe' }
function Get-RaVersionNumber([string]$root) { if ((Get-VersionInfo $root).Describe -match '(\d+\.\d+\.\d+)') { $Matches[1] } else { '0.0.0' } }
# B166: the install writes this beside each program it builds: 'yes' (achievements built in), 'no-source' (rcheevos could not be fetched) or
# 'compile-failed'. $pnr = the recompiler source folder.
function Get-RaMarker([string]$pnr, [string]$game) { Join-Path $pnr "games\$game\skyo_ra.txt" }
function Test-RaInGame([string]$pnr, [string]$game) {
    $f = Get-RaMarker $pnr $game
    (Test-Path -LiteralPath $f) -and ([string](Get-Content -LiteralPath $f -TotalCount 1) -eq 'yes')
}

function Get-PatchList([string]$root) {
    $out = New-Object 'Collections.Generic.List[string]'
    foreach ($p in $Beta.Patches) {
        $f = Join-Path $root "tools\pnr_patches\$p.patch"
        if (Test-Path -LiteralPath $f) { $out.Add(('{0}  {1}' -f (Get-FileHash -LiteralPath $f -Algorithm SHA256).Hash.ToLowerInvariant().Substring(0, 16), $p)) } else { $out.Add("(missing)  $p") }
    }
    ,$out.ToArray()
}

function Get-VersionText([string]$root) {
    $v = Get-VersionInfo $root
    $t = New-Object 'Collections.Generic.List[string]'
    $t.Add("Sky Odyssey beta, version: $($v.Describe) (from $($v.Source))")
    $t.Add("ps2-native-recomp base commit: $($Beta.PnrBase)")
    $t.Add('patches (sha256 prefix, name), applied in this order:')
    foreach ($l in (Get-PatchList $root)) { $t.Add("  $l") }
    $t.Add("builds: VR = $($Beta.VrGame), flat = $($Beta.FlatGame)")
    $t.ToArray() -join "`r`n"
}

# ---------------------------------------------------------------- the install: what is built
function Get-InstallState([string]$root) {
    $pnr = Join-Path $root 'external\ps2-native-recomp'
    $s = [ordered]@{
        Root = $root; Pnr = $pnr
        VrExe   = Join-Path $pnr "build\native-$($Beta.VrGame)\ps2run.exe"
        FlatExe = Join-Path $pnr "build\native-$($Beta.FlatGame)\ps2run.exe"
        Farland = Join-Path $root 'build\farland\farland_ring.bin'
        Ini     = Join-Path $root 'saves\skyo_settings.ini'
        Card    = Join-Path $root 'saves\skyo_card.ps2'
    }
    $s.VrBuilt   = (Test-Path -LiteralPath $s.VrExe) -and (Test-Path -LiteralPath (Join-Path $pnr "games\$($Beta.VrGame)\patches.txt"))
    $s.FlatBuilt = (Test-Path -LiteralPath $s.FlatExe) -and (Test-Path -LiteralPath (Join-Path $pnr "games\$($Beta.FlatGame)\patches.txt"))
    # B88: the far land = the ring file, the scenery, the sea-level cliffs and the SMART mist map (farland.bin is no longer made); the terrain heights (landing guide) are separate and always made
    $fd = Join-Path $root 'build\farland'
    $ne = { param($f) (Test-Path -LiteralPath $f) -and ((Get-Item -LiteralPath $f).Length -gt 0) }
    $s.FarBuilt = (& $ne $s.Farland) -and (& $ne (Join-Path $fd 'farobj.bin')) -and (& $ne (Join-Path $fd 'farland_seaskirt.bin')) -and (& $ne (Join-Path $fd 'farland_smartfog2.bin'))
    $s.HeightsBuilt = (& $ne (Join-Path $fd 'heightmap.bin'))
    $s.DataBuilt = $s.FarBuilt
    $s
}

# ---------------------------------------------------------------- the Play tab's Swordfish, drawn from the player's own disc (render_plane.ps1)
$BetaPlaneVersion = '1'   # raise it when SkyoPlane.cs draws differently: the old picture is replaced
function Get-PlanePath([string]$root) { Join-Path $root "build\beta\plane\swordfish_v$BetaPlaneVersion.png" }
function Get-PlaneDiscs([string]$root) {
    $all = @((Join-Path $root ('gamefiles\' + $Beta.IsoName))) + @(foreach ($g in @($Beta.VrGame, $Beta.FlatGame)) { Join-Path $root "external\ps2-native-recomp\games\$g\disc.iso" })
    @($all | Where-Object { Test-Path -LiteralPath $_ -PathType Leaf })
}
# starts the drawing as a hidden process of its own; returns it (one short line on its standard output when it ends)
function Start-PlaneRender([string]$root, [string]$iso = '') {
    $psi = New-Object Diagnostics.ProcessStartInfo
    $psi.FileName = "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe"
    $psi.Arguments = "-NoProfile -NonInteractive -ExecutionPolicy Bypass -File `"$PSScriptRoot\render_plane.ps1`" -Root `"$root`""
    if ($iso) { $psi.Arguments += " -Iso `"$iso`"" }
    $psi.UseShellExecute = $false; $psi.CreateNoWindow = $true; $psi.RedirectStandardOutput = $true; $psi.RedirectStandardError = $true
    [Diagnostics.Process]::Start($psi)
}

# ---------------------------------------------------------------- starting the game
# Builds what Play needs: exe, arguments, working directory, the per-process environment. $Mode = 'vr' | 'flat'.
# $Cfg keys: Fullscreen (bool), SteamVr (bool: VR with SteamVR, else the system default runtime), OutDir, Card, SelfTest (bool), Frames (int).
# Only paths and the runtime go into the environment (XR_RUNTIME_JSON, SKYO_SETTINGS_FILE, log and data paths, SKYO_FLAT = which build mode); the
# settings come from saves\skyo_settings.ini. A game built before the settings file existed cannot read it: then (and only then) the file's lines are
# handed over as environment variables for this one process, and the launch says so.
function New-GameLaunch([string]$root, [string]$mode, $cfg) {
    foreach ($d in @(@('Fullscreen', $false), @('SteamVr', $false), @('OutDir', ''), @('Card', ''), @('Ini', ''), @('SelfTest', $false), @('Frames', 0), @('RaAward', $false))) { if (-not $cfg.ContainsKey($d[0])) { $cfg[$d[0]] = $d[1] } }
    $st = Get-InstallState $root
    $game = if ($mode -eq 'vr') { $Beta.VrGame } else { $Beta.FlatGame }
    $exe  = if ($mode -eq 'vr') { $st.VrExe } else { $st.FlatExe }
    $out  = $cfg.OutDir
    $card = if ($cfg.Card) { $cfg.Card } else { $st.Card }
    $env_ = [ordered]@{}
    $notes = New-Object 'Collections.Generic.List[string]'
    $env_['SKYO_SETTINGS_FILE'] = if ($cfg.Ini) { $cfg.Ini } else { $st.Ini }
    $env_['SKYO_VR_FARLAND_FILE'] = $st.Farland
    $env_['PS2_FRAME_LOG'] = Join-Path $out 'frames.txt'
    $env_['SKYO_RUN_DIR'] = $out   # B126: the game writes pause_nofit_dump.txt here (it used to find the folder through the steer.log path)
    # B126: steer.log (the per-field steering trace, 414 MB of one tester's 500 MB) is OFF in the beta. Opt-in: SKYO_VR_STEER_LOG set (any value but 0) in the environment of the launcher.
    if ($env:SKYO_VR_STEER_LOG -and $env:SKYO_VR_STEER_LOG -ne '0') { $env_['SKYO_VR_STEER_LOG'] = Join-Path $out 'steer.log'; $notes.Add('steer.log is ON (SKYO_VR_STEER_LOG is set): expect about 70 MB per hour') }
    else { $notes.Add('steer.log is off (the beta default); SKYO_VR_STEER_LOG=1 in the launcher environment turns it on') }
    if ($mode -eq 'flat') { $env_['SKYO_FLAT'] = '1' }
    else {
        $rt = Get-OpenXrRuntimes
        if ($cfg.SteamVr -and $rt.SteamVr) { $env_['XR_RUNTIME_JSON'] = $rt.SteamVr; $notes.Add("VR runtime: SteamVR ($($rt.SteamVr)), this process only") }
        elseif ($cfg.SteamVr) { $notes.Add('VR runtime: SteamVR was asked for but is not installed; the system default runtime is used') }
        else { $notes.Add('VR runtime: the system default OpenXR runtime') }
    }
    # B166: the Achievements tab's "Earn achievements while playing" (off by default). Only the switch, the folder and the version are handed
    # over; the game reads the saved (encrypted) login itself. Never in a self-test.
    if ($cfg.RaAward -and -not $cfg.SelfTest) {
        if (Test-RaInGame $st.Pnr $game) {
            $env_['SKYO_RA'] = '1'; $env_['SKYO_RA_DIR'] = Join-Path $root 'ra'; $env_['SKYO_RA_VERSION'] = Get-RaVersionNumber $root
            $notes.Add('achievements: ON (casual mode)')
        }
        else { $notes.Add('achievements: the switch is on, but the installed game was built without them (press UPDATE on the Install tab)') }
    }
    if ($cfg.SelfTest) {
        $env_['PS2_MUTE'] = '1'; $env_['PS2_WINDOW_HIDDEN'] = '1'; $env_['SKYO_SKIP_INTRO'] = '1'
        if ($mode -eq 'vr') { $env_['SKYO_VR'] = '1'; $env_['SKYO_VR_OFFSCREEN'] = '1'; $env_['SKYO_VR_STEER_TEST'] = 'fixed:0,0'; $env_['SKYO_VR_OFF_W'] = '1280'; $env_['SKYO_VR_OFF_H'] = '720' }
    }
    $fileOk = Test-GameReadsSettingsFile $root
    if (-not $fileOk) {
        $notes.Add('NOTE: this build does not read saves\skyo_settings.ini yet; its lines are passed as environment variables for this process (fallback)')
        $ini = Read-SettingsIni $env_['SKYO_SETTINGS_FILE']
        foreach ($sec in @('common', $mode)) { foreach ($k in $ini[$sec].Keys) { if (-not $env_.Contains($k)) { $env_[$k] = $ini[$sec][$k] } } }
    }
    if ($mode -eq 'flat' -and -not $cfg.Fullscreen -and $env:SKYO_BETA_WINDOW_FIT -ne '0') {   # B91: Window = a bordered window that fits the work area
        $ini2 = Read-SettingsIni $env_['SKYO_SETTINGS_FILE']
        $rw = 0; $rh = 0
        [void][int]::TryParse([string]$ini2['flat']['SKYO_FLAT_W'], [ref]$rw); [void][int]::TryParse([string]$ini2['flat']['SKYO_FLAT_H'], [ref]$rh)
        $noFrame = ([string]$ini2['flat']['SKYO_FLAT_BORDERLESS'] -eq '1')
        $fit = Get-FlatWindowSize $rw $rh $noFrame
        $env_['SKYO_FLAT_W'] = [string]$fit.W; $env_['SKYO_FLAT_H'] = [string]$fit.H   # (the shell's own SKYO_* variables are cleared before the start, so this is the only source)
        $notes.Add(("Window mode{6}: asked {0}x{1}, room {2}, the game gets {3}x{4}{5}" -f $rw, $rh, $fit.Work, $fit.W, $fit.H, $(if ($fit.Fits) { ' (as asked)' } else { ' (the largest of this shape that fits)' }), $(if ($noFrame) { ' (borderless)' } else { '' })))
    }
    $win = if ($mode -eq 'flat' -and $cfg.Fullscreen) { '--fullscreen' } else { '--window' }
    $argl = "games/$game/patched/SLUS_201.34 --disc games/$game/disc.iso $win --game-dir games/$game --memcard `"$card`" --patches games/$game/patches.txt"
    if ($cfg.Frames) { $argl += " --frames $($cfg.Frames)" }
    @{ Exe = $exe; Args = $argl; Cwd = $st.Pnr; Env = $env_; Game = $game; Out = $out; Notes = $notes.ToArray(); ReadsFile = $fileOk }
}

# Runs a launch description: clears the SKYO_*/PS2_*/XR_RUNTIME_JSON variables of this process first (a stray variable would override the file), sets the
# per-process ones, starts the game with its output in files, restores the environment. Returns the Process (not waited for).
function Start-GameProcess($launch) {
    New-Item -ItemType Directory -Force -Path $launch.Out | Out-Null
    $saved = @{}
    foreach ($e in @(Get-ChildItem Env:)) { if ($e.Name -like 'SKYO_*' -or $e.Name -like 'PS2_*' -or $e.Name -eq 'XR_RUNTIME_JSON') { $saved[$e.Name] = $e.Value; Remove-Item ("Env:" + $e.Name) } }
    foreach ($k in $launch.Env.Keys) { Set-Item ("Env:" + $k) $launch.Env[$k] }
    try {
        $p = Start-Process -PassThru -FilePath $launch.Exe -WorkingDirectory $launch.Cwd -ArgumentList $launch.Args `
            -RedirectStandardOutput (Join-Path $launch.Out 'stdout.txt') -RedirectStandardError (Join-Path $launch.Out 'stderr.txt')
    }
    finally {
        foreach ($k in $launch.Env.Keys) { Remove-Item ("Env:" + $k) -ErrorAction SilentlyContinue }
        foreach ($k in $saved.Keys) { Set-Item ("Env:" + $k) $saved[$k] }
    }
    $null = $p.Handle   # without this the exit code can come back empty after WaitForExit
    $p
}

function Ensure-Card([string]$card) {
    $dir = Split-Path -Parent $card
    if (-not (Test-Path -LiteralPath $dir)) { New-Item -ItemType Directory -Force -Path $dir | Out-Null }
    if (-not (Test-Path -LiteralPath $card)) { New-Item -ItemType File -Path $card | Out-Null; return $true }
    $false
}

# ---------------------------------------------------------------- keeping the player's name out of reports
function New-HomePattern {
    $homes = New-Object 'Collections.Generic.List[string]'
    $profileDir = [string]$env:USERPROFILE
    $add = {
        param([string]$h)
        $h = $h.TrimEnd('\', '/')
        if ($h.Length -lt 3 -or $h -match '^[A-Za-z]:$' -or $h -notmatch '[\\/]') { return }
        if (-not $homes.Contains($h)) { $homes.Add($h) }
    }
    & $add $profileDir
    if ($homes.Count -eq 0) { return $null }
    try { & $add ((New-Object -ComObject Scripting.FileSystemObject).GetFolder($profileDir).ShortPath) } catch { }
    if ($profileDir -match '^([A-Za-z]):(.*)$') { & $add ('/' + $Matches[1].ToLowerInvariant() + $Matches[2]) }
    $parts = @($homes | Sort-Object Length -Descending | ForEach-Object {
        (($_ -split '[\\/]') | ForEach-Object { [Text.RegularExpressions.Regex]::Escape($_) }) -join '[\\/]'
    })
    $name = '[\w.~$\\/-]'
    $after = '[^\w.~$\\/-]'
    $pattern = '(?<!' + $name + ')(?:' + ($parts -join '|') + ')(?=[\\/]|\z|' + $after + '|\.(?:\z|' + $after + '))'
    New-Object Text.RegularExpressions.Regex($pattern, [Text.RegularExpressions.RegexOptions]'IgnoreCase, CultureInvariant')
}
$script:HomePattern = $null
try { $script:HomePattern = New-HomePattern } catch { }

# B145: the install folder is written as <install> (the parts below it stay: they say which file it was)
$script:RootPattern = $null
function Set-PrivateRoot([string]$root) {
    $script:RootPattern = $null
    if (-not $root) { return }
    try {
        $r = $root.TrimEnd('\', '/')
        if ($r -notmatch '^[A-Za-z]:[\\/].') { return }   # a drive root alone is not replaced
        $forms = New-Object 'Collections.Generic.List[string]'
        $forms.Add($r)
        try { $s = (New-Object -ComObject Scripting.FileSystemObject).GetFolder($r).ShortPath; if ($s -and -not $forms.Contains($s)) { $forms.Add($s) } } catch { }
        foreach ($f in @($forms.ToArray())) { if ($f -match '^([A-Za-z]):(.*)$') { $forms.Add('/' + $Matches[1].ToLowerInvariant() + $Matches[2]) } }
        $parts = @($forms | Sort-Object Length -Descending | ForEach-Object { (($_ -split '[\\/]') | ForEach-Object { [Text.RegularExpressions.Regex]::Escape($_) }) -join '[\\/]{1,2}' })
        $pattern = '(?<![A-Za-z0-9_])(?:' + ($parts -join '|') + ')(?=[\\/]|\z|["''\r\n\t,;:)\]|<>]| --|  )'
        $script:RootPattern = New-Object Text.RegularExpressions.Regex($pattern, [Text.RegularExpressions.RegexOptions]'IgnoreCase, CultureInvariant')
    } catch { }
}

# B145: absolute paths: the folder names are replaced by <folder>; the drive letter and the file name stay. A path under Windows, Program Files or ProgramData stays
# (no personal names there, and it says which driver / runtime file it was); so does everything from "steamapps" on, and the usual folders under ~.
$script:PathExt = 'txt|log|ini|iso|bin|elf|exe|dll|json|ps2|state|inputs|png|jpg|jpeg|bmp|ppm|zip|7z|rar|chd|cso|cue|cmd|bat|ps1|dat|mpd|aim|amd|cxm|irx|cpp|hpp|inc|h|c|py|patch|md|tsv|csv|toml|yml|yaml|xml|pdb|obj|lib|a|o|ok|tmp|cache|ninja|cmake|map|mcd|mc2|mp4|wav|whl|lnk|sum'
$script:PathPattern = $(
    $ch = '[^\\/:*?"<>|\r\n\t]'
    $stop = '(?!, |; |[;,][A-Za-z]:| --|  |''(?=[.,;:)\]]|\s*$|''))'   # where a path written inside a sentence or a command line ends
    $seg = '(?:(?!\.(?:' + $script:PathExt + ')\s| --)' + $ch + ')+'
    $pre = '(?<pre>(?<![A-Za-z0-9_])[A-Za-z]:(?=[\\/])|(?<=^|[\s"''=(])/[a-z](?=/[^/\r\n]+/)|\\\\<server>\\<share>(?=\\)|(?<![\w~.])~(?=[\\/]))'
    $p = $pre + '(?<s>[\\/]{1,2})(?:(?<dir>' + $seg + ')(?<sep>[\\/]{1,2}))*(?<last>(?:' + $stop + $ch + ')*?\.(?:' + $script:PathExt + ')(?!\w|\.\w)|(?:' + $stop + $ch + ')*)'
    New-Object Text.RegularExpressions.Regex($p, [Text.RegularExpressions.RegexOptions]'IgnoreCase, CultureInvariant, Multiline')
)
$script:PathEvaluator = [Text.RegularExpressions.MatchEvaluator]{
    param($m)
    $pre = $m.Groups['pre'].Value
    $sep = $m.Groups['s'].Value
    $dirs = @($m.Groups['dir'].Captures | ForEach-Object { $_.Value })
    $last = $m.Groups['last'].Value
    $tail = ''
    $trim = $last.TrimEnd(' ', '.', ',', ')', ']', '''')
    if ($trim.Length -lt $last.Length) { $tail = $last.Substring($trim.Length); $last = $trim }
    $file = ''
    if ($last -match ('\.(?:' + $script:PathExt + ')$')) { $file = $last } elseif ($last -ne '') { $dirs += $last }
    if ($dirs.Count -eq 0) { return $m.Value }
    $keepHead = 0
    if ($pre -eq '~') {
        while ($keepHead -lt $dirs.Count -and $dirs[$keepHead] -match '^(?:AppData|Local|LocalLow|Roaming|Temp|Desktop|Documents|Downloads|OneDrive|OneDrive - <org>|SkyOdysseyBeta)$') { $keepHead++ }
    }
    elseif ($dirs[0] -match '^(?:Windows|Program Files|Program Files \(x86\)|ProgramData|PROGRA~\d)$') { return $m.Value }
    $keepTail = $dirs.Count
    for ($i = $keepHead; $i -lt $dirs.Count; $i++) { if ($dirs[$i] -eq 'steamapps') { $keepTail = $i; break } }
    $hidden = $keepTail - $keepHead
    if ($hidden -le 0) { return $m.Value }
    $out = New-Object 'Collections.Generic.List[string]'
    for ($i = 0; $i -lt $keepHead; $i++) { $out.Add($dirs[$i]) }
    $out.Add('<folder>'); if ($hidden -gt 1) { $out.Add('...') }
    for ($i = $keepTail; $i -lt $dirs.Count; $i++) { $out.Add($dirs[$i]) }
    if ($file) { $out.Add($file) }
    $j = $sep.Substring(0, 1)
    $pre + $j + ($out.ToArray() -join $j) + $tail
}

function Hide-Private([string]$text) {
    if ([string]::IsNullOrEmpty($text)) { return $text }
    $o = [Text.RegularExpressions.RegexOptions]'IgnoreCase, CultureInvariant'
    $R = [Text.RegularExpressions.Regex]
    $full = Test-BetaSwitch 'SKYO_BETA_REPORT_PRIVACY'
    if ($full -and $null -ne $script:RootPattern) { $text = $script:RootPattern.Replace($text, '<install>') }
    if ($null -ne $script:HomePattern) { $text = $script:HomePattern.Replace($text, '~') }
    $text = $R::Replace($text, '(?<![\w.~$\\/-])[a-z]:[\\/](?:users|documents and settings)[\\/][^\\/\r\n"''<>|:*?]+', '~', $o)
    $text = $R::Replace($text, '(?<![\w.~$\\/-])/(?:[a-z]/users|home|users)/[^/\s"''<>|:*?]+', '~', $o)
    $text = $R::Replace($text, 'OneDrive - [^\\/\r\n"''<>|:*?]+', 'OneDrive - <org>', $o)
    $text = $R::Replace($text, '(?<![\w\\])\\\\[\w.$-]+\\[^\\\s"''<>|]+', '\\<server>\<share>', $o)
    if ($full) { $text = $script:PathPattern.Replace($text, $script:PathEvaluator) }
    # B145: the name is also hidden inside words such as bob_games or bob2 (only a letter on either side keeps it: "Bob" in "Bobsleigh")
    $edge = $(if ($full) { '\p{L}' } else { '\w' })
    foreach ($pair in @(@($env:USERNAME, '<user>'), @($env:USERDOMAIN, '<pc>'), @($env:COMPUTERNAME, '<pc>'))) {
        $word = [string]$pair[0]
        if ($word.Length -ge 3) { $text = $R::Replace($text, "(?<![$edge])" + $R::Escape($word) + "(?![$edge])", $pair[1], $o) }
    }
    $text = $R::Replace($text, '[\w.+-]+@[\w-]+(?:\.[\w-]+)+', '<e-mail>', $o)
    $text = $R::Replace($text, '\bS-1-\d{1,2}(?:-\d+){1,14}\b', '<sid>', $o)
    $text
}

# B145: a recording of the pad (*.inputs) is a text file whose header holds folder names. Only the header lines go through the filter (the frame lines are numbers
# and hashes); returns $null when the file is not such a text file (it then stays out of the report).
function Get-InputsText([string]$path) {
    $t = Read-SharedText $path
    if (-not $t.StartsWith('ps2-inputs ') -or $t.IndexOf([char]0) -ge 0) { return $null }
    $lines = $t -split "`n"
    for ($i = 0; $i -lt $lines.Count; $i++) {
        if ($lines[$i] -notmatch '^(?:h \d+ [0-9a-f]+|p[12] [0-9a-f ]+|e \d+)\r?$' -and $lines[$i] -ne '') { $lines[$i] = Hide-Private $lines[$i] }
    }
    $lines -join "`n"
}

# B125: read a file that another process may hold open for writing (the launcher's own stderr redirection, a running game): FileShare.ReadWrite + Delete. ReadAllText / ReadAllLines ask for FileShare.Read and fail then.
function Read-SharedText([string]$path, [long]$maxBytes = 0) {
    $fs = [IO.File]::Open($path, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]'ReadWrite, Delete')
    try {
        $cut = $false
        if ($maxBytes -gt 0 -and $fs.Length -gt $maxBytes) { [void]$fs.Seek(-$maxBytes, [IO.SeekOrigin]::End); $cut = $true }
        $sr = New-Object IO.StreamReader($fs, [Text.Encoding]::UTF8, $true)
        try { $t = $sr.ReadToEnd() } finally { $sr.Dispose() }
        if ($cut) { $i = $t.IndexOf("`n"); if ($i -ge 0) { $t = $t.Substring($i + 1) } }   # the first line is cut: drop it
        $t
    } finally { $fs.Dispose() }
}
function Read-SharedTail([string]$path, [int]$lines) {   # the last $lines lines (reads at most the last 32 MB)
    $t = Read-SharedText $path 33554432
    $a = $t -split "`r?`n"
    if ($a.Count -gt 0 -and $a[$a.Count - 1] -eq '') { $a = $a[0..($a.Count - 2)] }
    if ($a.Count -gt $lines) { $a = $a[($a.Count - $lines)..($a.Count - 1)] }
    ,@($a)
}

# B145: a long log keeps its beginning too (GPU, driver, effective settings and VR runtime are said there). $lines = how much of the END is kept.
function Read-SharedCut([string]$path, [int]$lines, [int]$head = 1000) {
    if (-not (Test-BetaSwitch 'SKYO_BETA_LOG_HEAD')) { return ,(Read-SharedTail $path $lines) }
    $fs = [IO.File]::Open($path, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]'ReadWrite, Delete')
    $len = $fs.Length
    $first = New-Object 'Collections.Generic.List[string]'
    try {
        if ($len -gt 33554432) {
            $sr = New-Object IO.StreamReader($fs, [Text.Encoding]::UTF8, $true)
            while ($first.Count -lt $head -and $null -ne ($l = $sr.ReadLine())) { $first.Add($l) }
        }
    } finally { $fs.Dispose() }
    if ($len -le 33554432) {
        $a = (Read-SharedText $path) -split "`r?`n"
        if ($a.Count -gt 0 -and $a[$a.Count - 1] -eq '') { $a = @($a | Select-Object -First ($a.Count - 1)) }
        if ($a.Count -le $head + $lines) { return ,@($a) }
        $mark = "[skyo-report] ---- $($a.Count - $head - $lines) lines left out here; above: the first $head lines, below: the last $lines ----"
        return ,@(@($a[0..($head - 1)]) + $mark + @($a[($a.Count - $lines)..($a.Count - 1)]))
    }
    $mark = "[skyo-report] ---- lines left out here (the file is over 32 MB); above: the first $head lines, below: the end of the file ----"
    ,@($first.ToArray() + $mark + (Read-SharedTail $path $lines))
}

# ---------------------------------------------------------------- the runs of this install
$script:CrashPattern = '(?m)^\[crash\](?! stack depth:)|unhandled exception'   # B134: the start-up line "[crash] stack depth: ..." is not a crash

# Did the run in this folder crash? The launcher's note of the exit code (exit_code.txt), else what the game's log says.
function Test-RunCrashed([string]$dir) {
    $ec = Join-Path $dir 'exit_code.txt'
    try { if ((Test-Path -LiteralPath $ec) -and (Read-SharedText $ec).Trim() -notin @('0', '')) { return $true } } catch { }
    foreach ($n in 'stderr.txt', 'stdout.txt') {
        $f = Join-Path $dir $n
        try { if ((Test-Path -LiteralPath $f) -and (Read-SharedText $f 4194304) -match $script:CrashPattern) { return $true } } catch { }
    }
    $false
}

# Notes the exit code in the run folder (the folder's time stays, the run order does not change)
function Save-RunExitCode([string]$dir, [int]$code) {
    try {
        $t = (Get-Item -LiteralPath $dir).LastWriteTime
        [IO.File]::WriteAllText((Join-Path $dir 'exit_code.txt'), "$code`r`n")
        (Get-Item -LiteralPath $dir).LastWriteTime = $t
    } catch { }
}

# The newest $max runs, newest first: @{ Dir; Name; Time; Mode; Crashed; Running }. $runningDir = the run folder of the game this launcher is watching.
function Get-BetaRuns([string]$root, [string]$runningDir = '', [int]$max = 10) {
    $all = @(Get-ChildItem -LiteralPath (Join-Path $root 'runs') -Directory -ErrorAction SilentlyContinue | ForEach-Object {
        $time = $_.LastWriteTime; $mode = '?'
        if ($_.Name -match '^(\d{4}-\d{2}-\d{2}_\d{2}-\d{2}-\d{2})_(vr|flat)$') {
            $mode = $Matches[2]
            $time = [datetime]::ParseExact($Matches[1], 'yyyy-MM-dd_HH-mm-ss', [Globalization.CultureInfo]::InvariantCulture)
        }
        @{ Dir = $_.FullName; Name = $_.Name; Time = $time; Mode = $mode; Crashed = $false; Running = $false }
    } | Sort-Object { $_.Time } -Descending | Select-Object -First $max)
    # a game of this install that this launcher did not start (the launcher was closed and opened again): the newest run without an exit code is that one
    $other = $false
    if (-not $runningDir) {
        try { foreach ($p in @(Get-Process -Name ps2run -ErrorAction SilentlyContinue)) { $pp = ''; try { $pp = [string]$p.Path } catch { }; if ($pp -and $pp.StartsWith($root + '\', [StringComparison]::OrdinalIgnoreCase)) { $other = $true } } } catch { }
    }
    for ($i = 0; $i -lt $all.Count; $i++) {
        $r = $all[$i]
        $r.Running = ($runningDir -and $r.Dir -eq $runningDir) -or ($other -and $i -eq 0 -and -not (Test-Path -LiteralPath (Join-Path $r.Dir 'exit_code.txt')))
        if (-not $r.Running) { $r.Crashed = Test-RunCrashed $r.Dir }
    }
    ,$all
}

# the run a report is about unless the tester picks another: the newest crashed one among the last 3, else the newest. Returns an index, -1 = no runs.
function Get-DefaultRunIndex($runs) {
    if (@($runs).Count -eq 0) { return -1 }
    for ($i = 0; $i -lt [Math]::Min(3, @($runs).Count); $i++) { if (@($runs)[$i].Crashed) { return $i } }
    0
}

# ---------------------------------------------------------------- the in-game reports (B146: F9, or Shift+F9 in VR, writes saves\reports\<date>_<time>_f<frame>)
# The newest $max, newest first: @{ Dir; Name; Time; Mode ('flat', 'vr' or '?'); Picture }
function Get-BetaMoments([string]$root, [int]$max = 10) {
    $all = @(Get-ChildItem -LiteralPath (Join-Path $root 'saves\reports') -Directory -ErrorAction SilentlyContinue | ForEach-Object {
        $time = $_.LastWriteTime
        if ($_.Name -match '^(\d{4}-\d{2}-\d{2}_\d{2}-\d{2}-\d{2})_') { try { $time = [datetime]::ParseExact($Matches[1], 'yyyy-MM-dd_HH-mm-ss', [Globalization.CultureInfo]::InvariantCulture) } catch { } }
        @{ Dir = $_.FullName; Name = $_.Name; Time = $time; Mode = '?'; Picture = $false }
    } | Sort-Object { $_.Time }, { $_.Name } -Descending | Select-Object -First $max)
    foreach ($m in $all) {
        $m.Picture = Test-Path -LiteralPath (Join-Path $m.Dir 'picture.png')
        try { $i = Join-Path $m.Dir 'info.txt'; if ((Test-Path -LiteralPath $i) -and (Read-SharedText $i 262144) -match '(?m)^mode: (flat|VR)\r?$') { $m.Mode = $Matches[1].ToLowerInvariant() } } catch { }
    }
    ,$all
}

# The one to preselect for a run: the newest made between that start of the game and the next one, else -1 ("none"). $runs as Get-BetaRuns gives them.
function Get-DefaultMomentIndex($moments, $runs, [string]$runDir) {
    $run = $null; $until = [datetime]::MaxValue
    for ($i = 0; $i -lt @($runs).Count; $i++) {
        if (@($runs)[$i].Dir -eq $runDir) { $run = @($runs)[$i]; if ($i -gt 0) { $until = @($runs)[$i - 1].Time }; break }
    }
    if (-not $run) { return -1 }
    for ($k = 0; $k -lt @($moments).Count; $k++) {
        $m = @($moments)[$k]
        if ($m.Time -ge $run.Time -and $m.Time -lt $until -and ($m.Mode -eq '?' -or $run.Mode -eq '?' -or $m.Mode -eq $run.Mode)) { return $k }
    }
    -1
}

# ---------------------------------------------------------------- the GitHub issue link (B145; nothing is sent: the tester's browser shows the page, the tester submits)
function Get-GpuText {
    try { $g = @(Get-CimInstance Win32_VideoController -OperationTimeoutSec 5 | ForEach-Object { "$($_.Name), driver $($_.DriverVersion)" }); if ($g.Count) { return ($g -join '; ') } } catch { }
    'unknown'
}

# $i keys: Happened, Expected, Often, Mode, Version, Gpu, ZipName, Private (B147, optional). $template '' = title + body link; 'bug_report.yml' = the issue form's fields.
function New-BetaIssueUrl($i, [int]$maxLength = 6000, [string]$template = $BetaIssueTemplate) {
    $v = @{}
    foreach ($k in 'Happened', 'Expected', 'Often', 'Mode', 'Version', 'Gpu', 'ZipName', 'Private') { $t = ''; if ($i.ContainsKey($k)) { $t = (Hide-Private ([string]$i[$k])).Trim() }; if ($t.Length -gt 4000) { $t = $t.Substring(0, 4000) }; $v[$k] = $t }
    $note = ' (cut here; the full text is in description.txt in the zip)'
    $cut = @{ Happened = $false; Expected = $false }
    while ($true) {
        foreach ($k in @($v.Keys)) { if ($v[$k].Length -gt 0 -and [char]::IsHighSurrogate($v[$k][$v[$k].Length - 1])) { $v[$k] = $v[$k].Substring(0, $v[$k].Length - 1) } }
        $happened = $v.Happened + $(if ($cut.Happened) { $note } else { '' })
        $expected = $v.Expected + $(if ($cut.Expected) { $note } else { '' })
        $firstLine = ($v.Happened -split "[`r`n]+")[0]
        if ($firstLine.Length -gt 70) { $firstLine = $firstLine.Substring(0, 70); if ([char]::IsHighSurrogate($firstLine[69])) { $firstLine = $firstLine.Substring(0, 69) } }
        $title = $(if ($firstLine) { "Bug: $firstLine" } else { "Bug report ($($v.Mode))" })
        $pairs = New-Object 'Collections.Generic.List[object]'
        if ($template) {
            $pairs.Add(@('template', $template)); $pairs.Add(@('title', $title))
            foreach ($p in @(@('what-happened', $happened), @('expected', $expected), @('how-often', $v.Often), @('mode', $v.Mode), @('version', $v.Version), @('gpu', $v.Gpu), @('private-save', $v.Private))) { if ($p[1]) { $pairs.Add($p) } }
        }
        else {
            $body = (@('## What happened', $(if ($happened) { $happened } else { '(please describe it here)' }), '', '## What I expected', $(if ($expected) { $expected } else { '(not filled in)' }), '',
                "How often: $(if ($v.Often) { $v.Often } else { '(not said)' })", "Played in: $($v.Mode)", "Version: $($v.Version)", "Graphics: $($v.Gpu)") +
                $(if ($v.Private) { @("Private quick save: $($v.Private)") } else { @() }) +
                @('', "**Report zip:** drag $($v.ZipName) into this box before you submit.")) -join "`n"
            $pairs.Add(@('title', $title)); $pairs.Add(@('body', $body))
        }
        $url = $BetaIssueUrl + '?' + (($pairs | ForEach-Object { $_[0] + '=' + [Uri]::EscapeDataString($_[1]) }) -join '&')
        if ($url.Length -le $maxLength) { return $url }
        $k = $(if ($v.Happened.Length -ge $v.Expected.Length) { 'Happened' } else { 'Expected' })
        if ($v[$k].Length -gt 20) { $v[$k] = $v[$k].Substring(0, [int]($v[$k].Length * 0.85)); $cut[$k] = $true }
        elseif ($v.Gpu.Length -gt 20) { $v.Gpu = $v.Gpu.Substring(0, [int]($v.Gpu.Length * 0.8)) }
        else { return $url.Substring(0, $maxLength) -replace '%[0-9A-F]?$', '' }
    }
}

# ---------------------------------------------------------------- the third party's "Send a report" button (B145)
# ps2-native-recomp ships its own app (Start.cmd, app\app.ps1) with a "Send a report" button that posts to its author's server. This install does not use that app,
# so it is removed from the downloaded copy. Only a copy made by this beta's set-up (marker .skyo_patched) is touched. Returns lines for the log.
function Remove-ThirdPartySender([string]$root) {
    $pnr = Join-Path $root 'external\ps2-native-recomp'
    if (-not (Test-Path -LiteralPath (Join-Path $pnr '.skyo_patched'))) { return ,@() }
    $notes = New-Object 'Collections.Generic.List[string]'
    foreach ($n in 'Start.cmd', 'app\app.ps1', 'app\report-send.ps1') {
        $f = Join-Path $pnr $n
        if (Test-Path -LiteralPath $f) {
            try { Remove-Item -LiteralPath $f -Force -ErrorAction Stop; $notes.Add("removed the unused third-party app file external\ps2-native-recomp\$n (it could send reports to a third party)") }
            catch { $notes.Add("could not remove external\ps2-native-recomp\${n}: $($_.Exception.Message)") }
        }
    }
    ,$notes.ToArray()
}

# ---------------------------------------------------------------- the bug report: a local zip only, nothing is sent anywhere
$script:ReportTypes = @('.txt', '.log', '.ini', '.png', '.jpg', '.inputs')   # .inputs only when it is verified text (Get-InputsText). No switch: safety.
$script:PictureMax = 5
$script:PictureBytes = 20MB

# '' = the file may be attached, else why not ($have = bytes already attached, $count = pictures already attached)
function Test-ReportPicture([string]$path, [long]$have = 0, [int]$count = 0) {
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { return 'the file does not exist' }
    $f = Get-Item -LiteralPath $path
    if ($f.Extension.ToLowerInvariant() -notin @('.png', '.jpg', '.jpeg')) { return 'only .png and .jpg pictures' }
    if ($count -ge $script:PictureMax) { return "at most $($script:PictureMax) pictures" }
    if ($have + $f.Length -gt $script:PictureBytes) { return ('all pictures together are limited to {0} MB' -f [int]($script:PictureBytes / 1MB)) }
    $b = New-Object byte[] 4
    $s = [IO.File]::Open($f.FullName, 'Open', 'Read', 'ReadWrite, Delete')
    try { [void]$s.Read($b, 0, 4) } finally { $s.Dispose() }
    if (-not (($b[0] -eq 0x89 -and $b[1] -eq 0x50 -and $b[2] -eq 0x4E -and $b[3] -eq 0x47) -or ($b[0] -eq 0xFF -and $b[1] -eq 0xD8 -and $b[2] -eq 0xFF))) { return 'this is not a PNG or JPEG picture' }
    ''
}

# ---------------------------------------------------------------- B147: the PRIVATE second zip (the quick save of one saved moment)
# It holds game memory and the tester's save card: it goes into <reports>\private, is never attached anywhere by the launcher and only exists when the tester ticked the box.
$script:PrivateFiles = @('report.state', 'report.state.ps2', 'recording.inputs', 'recording.inputs.ps2',
    'recording.state', 'recording.state.ps2', 'recording.state.inputs', 'recording.state.inputs.ps2')   # the recording.state.* set: a recording begun by a quick load
$script:PrivateMargin = 100MB   # free space wanted beyond the files themselves: the public report must still fit

# A recording's text, header folder names replaced, line by line. The lines the replay reads stay as they are.
function Copy-PrivateInputs([IO.Stream]$in, [IO.Stream]$out) {
    $sr = New-Object IO.StreamReader($in, (New-Object Text.UTF8Encoding($false)), $true, 65536)
    $sw = New-Object IO.StreamWriter($out, (New-Object Text.UTF8Encoding($false)), 65536)
    $keep = New-Object Text.RegularExpressions.Regex('^(?:(?:h|e|p[12]) \d|ps2-inputs |check-every |pal |pace |start |rtc |card )')
    while ($null -ne ($line = $sr.ReadLine())) {
        if ($line -ne '' -and -not $keep.IsMatch($line)) { $line = Hide-Private $line }
        $sw.Write($line); $sw.Write("`n")
    }
    $sw.Flush()
}

# Returns @{ Zip; Error }: the path of the private zip, or '' and why there is none. Never throws; a failure leaves no partial file.
# $test (checks only): Free = pretend free bytes; FailAfter = throw after that many files.
function New-PrivateSaveZip([string]$root, [string]$momentDir, [string]$outDir, [string]$stamp, [string]$publicName, $test = $null) {
    $open = New-Object 'Collections.Generic.List[object]'
    $part = ''; $fs = $null; $za = $null
    try {
        Add-Type -AssemblyName System.IO.Compression
        if (-not $test) { $test = @{} }
        if (-not (Test-Path -LiteralPath $momentDir -PathType Container)) { throw "the folder of the saved moment is gone" }
        $state = Join-Path $momentDir 'report.state'
        if (-not (Test-Path -LiteralPath $state -PathType Leaf) -or (Get-Item -LiteralPath $state).Length -eq 0) { throw "this moment has no quick save (report.state is missing)" }
        $need = [long]$script:PrivateMargin
        foreach ($n in $script:PrivateFiles) {
            $p = Join-Path $momentDir $n
            if (-not (Test-Path -LiteralPath $p -PathType Leaf)) { continue }
            # FileShare Read: fails while another program is still writing the file, and keeps it unchanged while we read it
            try { $s = [IO.File]::Open($p, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::Read) }
            catch { throw "$n is still being written or cannot be read (try again in a moment)" }
            $open.Add(@{ Name = $n; Stream = $s }); $need += $s.Length
        }
        $dir = Join-Path $outDir 'private'
        New-Item -ItemType Directory -Force -Path $dir | Out-Null
        $free = -1L
        if ($test.ContainsKey('Free')) { $free = [long]$test.Free }
        else { try { $free = (New-Object IO.DriveInfo([IO.Path]::GetPathRoot([IO.Path]::GetFullPath($dir)))).AvailableFreeSpace } catch { } }   # a network folder has no drive: not checked
        if ($free -ge 0 -and $free -lt $need) { throw ('not enough free disk space ({0:N0} MB free, {1:N0} MB wanted)' -f ($free / 1MB), ($need / 1MB)) }

        $zip = Join-Path $dir "PRIVATE_do_not_post_SkyOdysseySave_$stamp.zip"
        $mode = 'unknown'; $frame = 'unknown'
        try {
            $i = Read-SharedText (Join-Path $momentDir 'info.txt') 262144
            if ($i -match '(?m)^mode: (flat|VR)\r?$') { $mode = $Matches[1] }
            if ($i -match '(?m)^(?:state frame|frame):\s+(\d+)') { $frame = $Matches[1] }
        } catch { }
        $readme = @(
            'PRIVATE - DO NOT POST THIS ZIP PUBLICLY (not on a GitHub issue, not in a public chat).', '',
            'It is the quick save of one moment of Sky Odyssey. It holds your memory card (your saved games) and parts of the game.',
            'Keep it on your PC. Send it only to the developer, and only if asked.', '',
            "Belongs to the public report: $publicName",
            "Saved moment: $(Split-Path -Leaf $momentDir); played in: $mode; frame: $frame", '',
            (Get-VersionText $root), '',
            "Files: $((@($open | ForEach-Object { $_.Name })) -join ', ')", '',
            'Names may remain: the save states and memory cards are raw data and are NOT filtered; only the folder names in the header of a',
            'recording (*.inputs) are replaced.', '',
            'For the developer: load the state with  ps2run <program> --load-state report.state  (--memcard = a copy of report.state.ps2).',
            'Replay a recording with  --replay recording.inputs  (--memcard = a copy of recording.inputs.ps2, no --load-state);',
            'recording.state.inputs goes with --load-state recording.state.') -join "`r`n"

        $part = "$zip.part"
        $fs = [IO.File]::Open($part, [IO.FileMode]::Create, [IO.FileAccess]::Write, [IO.FileShare]::None)
        $za = New-Object IO.Compression.ZipArchive($fs, [IO.Compression.ZipArchiveMode]::Create, $true)
        $w = New-Object IO.StreamWriter($za.CreateEntry('README.txt').Open())
        try { $w.Write((Hide-Private $readme)) } finally { $w.Dispose() }
        $done = 0
        foreach ($f in $open) {
            if ($test.ContainsKey('FailAfter') -and $done -ge $test.FailAfter) { throw 'forced write failure (test)' }
            $es = $za.CreateEntry($f.Name, [IO.Compression.CompressionLevel]::Optimal).Open()
            try {
                $head = New-Object byte[] 11; $got = $f.Stream.Read($head, 0, 11); $f.Stream.Position = 0
                if ($f.Name -like '*.inputs' -and $got -eq 11 -and [Text.Encoding]::ASCII.GetString($head) -eq 'ps2-inputs ') { Copy-PrivateInputs $f.Stream $es }
                else { $f.Stream.CopyTo($es, 1048576) }
            } finally { $es.Dispose() }
            $done++
        }
        $za.Dispose(); $za = $null
        $fs.Dispose(); $fs = $null
        if (Test-Path -LiteralPath $zip) { Remove-Item -LiteralPath $zip -Force }
        [IO.File]::Move($part, $zip); $part = ''
        @{ Zip = $zip; Error = '' }
    }
    catch {
        $e = $_.Exception
        while ($e.InnerException) { $e = $e.InnerException }
        @{ Zip = ''; Error = (Hide-Private $e.Message) }
    }
    finally {
        if ($za) { try { $za.Dispose() } catch { } }
        if ($fs) { try { $fs.Dispose() } catch { } }
        foreach ($f in $open) { $f.Stream.Dispose() }
        if ($part -and (Test-Path -LiteralPath $part)) { Remove-Item -LiteralPath $part -Force -ErrorAction SilentlyContinue }
    }
}

# $opt (all optional): RunDir (the run the tester picked), RunningDir (the game being played), Pictures (paths), Description = @{ Happened; Expected; Often; Mode },
# Private (B147: also make the private zip of Moment; the answer comes back in $opt.PrivateResult = @{ Zip; Error }), PrivateTest (checks only)
function New-BugReport([string]$root, [string]$outDir, $opt = $null) {
    Add-Type -AssemblyName System.IO.Compression
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    if (-not $opt) { $opt = @{} }
    Set-PrivateRoot $root
    if (-not $outDir) { $outDir = Join-Path $root 'reports' }
    New-Item -ItemType Directory -Force -Path $outDir | Out-Null
    $stamp = Get-Date -Format 'yyyy-MM-dd_HH-mm-ss'
    $zipPath = Join-Path $outDir "SkyOdysseyBetaReport_$stamp.zip"
    $tmp = Join-Path ([IO.Path]::GetTempPath()) "skyo_report_$stamp"
    if (Test-Path -LiteralPath $tmp) { Remove-Item -LiteralPath $tmp -Recurse -Force }
    New-Item -ItemType Directory -Force -Path $tmp | Out-Null
    try {
        $info = New-Object 'Collections.Generic.List[string]'
        $info.Add("report made: $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')")
        $info.Add((Get-VersionText $root)); $info.Add('')
        $info.Add("Windows: $([Environment]::OSVersion.VersionString), 64-bit: $([Environment]::Is64BitOperatingSystem)")
        try {
            foreach ($g in @(Get-CimInstance Win32_VideoController)) { $info.Add("graphics: $($g.Name), driver $($g.DriverVersion)") }
            $cs = Get-CimInstance Win32_ComputerSystem; $info.Add(('memory: {0:N1} GB' -f ($cs.TotalPhysicalMemory / 1GB)))
            $info.Add("processor: $((Get-CimInstance Win32_Processor | Select-Object -First 1).Name)")
        } catch { $info.Add('(could not read the hardware list)') }
        $rt = Get-OpenXrRuntimes
        $info.Add("OpenXR active runtime: $($rt.Active)"); $info.Add("SteamVR runtime found: $($rt.SteamVr)")
        $st = Get-InstallState $root
        $info.Add("VR build present: $($st.VrBuilt); flat build present: $($st.FlatBuilt); far land present: $($st.FarBuilt); terrain heights present: $($st.HeightsBuilt)")
        $info.Add("game reads saves\skyo_settings.ini: $(Test-GameReadsSettingsFile $root)")
        # B125: every file is read through a FileStream that allows others to read, write and delete (Read-SharedText), one try/catch per file: a file held open by the launcher's own
        # redirection (launcher_stderr.txt is open for writing in cmd.exe's redirect for as long as the launcher lives) or by a running game can still be read, and a file that cannot be read
        # only costs a line in info.txt, never the report.
        $unread = New-Object 'Collections.Generic.List[string]'
        $addText = { param([string]$name, [scriptblock]$get)
            try { [IO.File]::WriteAllText((Join-Path $tmp $name), (Hide-Private ([string](& $get)))) }
            catch { $unread.Add("could not read ${name}: $($_.Exception.Message)") }
        }
        # B145: the tester's own words and pictures
        if ($opt.ContainsKey('Description') -and $opt.Description) {
            $d = $opt.Description
            $say = { param($k) $t = ''; if ($d.ContainsKey($k)) { $t = ([string]$d[$k]).Trim() }; if ($t) { $t } else { '(not filled in)' } }
            & $addText 'description.txt' { @('What happened:', (& $say 'Happened'), '', 'What I expected:', (& $say 'Expected'), '', "How often: $(& $say 'Often')", "Played in: $(& $say 'Mode')") -join "`r`n" }
        }
        if ($opt.ContainsKey('Pictures') -and @($opt.Pictures).Count) {
            $pd = Join-Path $tmp 'pictures'; New-Item -ItemType Directory -Force -Path $pd | Out-Null
            $have = 0L; $n = 0
            foreach ($p in @($opt.Pictures)) {
                try {
                    $why = Test-ReportPicture $p $have $n
                    if ($why) { $unread.Add("left out picture $([IO.Path]::GetFileName($p)): $why"); continue }
                    $n++; $ext = $(if ([IO.Path]::GetExtension($p) -ieq '.png') { '.png' } else { '.jpg' })
                    Copy-Item -LiteralPath $p -Destination (Join-Path $pd "picture_$n$ext")   # renamed: a file name can hold a name
                    $have += (Get-Item -LiteralPath $p).Length
                } catch { $unread.Add("could not read picture $([IO.Path]::GetFileName($p)): $($_.Exception.Message)") }
            }
        }
        if (Test-Path -LiteralPath $st.Ini) { & $addText 'skyo_settings.ini' { Read-SharedText $st.Ini } }
        $vt = Join-Path $root 'build\beta\version.txt'
        if (Test-Path -LiteralPath $vt) { & $addText 'build_version.txt' { Read-SharedText $vt } }
        # the newest build logs and the chosen run folder(s) (text logs; frames.txt cut to its last 3000 lines)
        foreach ($bl in @(Get-ChildItem -LiteralPath (Join-Path $root 'build\beta\logs') -Filter '*.log' -ErrorAction SilentlyContinue | Where-Object { $_.Name -notlike 'launcher*' } | Sort-Object LastWriteTime | Select-Object -Last 2)) { $f = $bl.FullName; & $addText ('build_' + $bl.Name) { (Read-SharedCut $f 4000) -join "`r`n" } }
        # B91: the launcher's own logs (and the older ones, the transcript is left out) and the .cmd's stderr file: <install>\logs, or the fallback folder
        $ll = Get-LauncherLogDir $root
        foreach ($lf in @(Get-ChildItem -LiteralPath $ll -Filter 'launcher*.log' -ErrorAction SilentlyContinue | Where-Object { $_.Name -notlike '*transcript*' } | Sort-Object LastWriteTime | Select-Object -Last 3)) { $f = $lf.FullName; & $addText ('launcher_log_' + $lf.Name) { (Read-SharedCut $f 3000) -join "`r`n" } }
        foreach ($n in 'launcher_stderr.txt', 'launcher_probe.txt') {   # B125: launcher_probe.txt was asked for by BETA_TESTERS.md but left out of the zip
            $f = Join-Path $ll $n
            if (Test-Path -LiteralPath $f) { & $addText $n { Read-SharedText $f } }
        }
        # B145: which runs: the one asked for (or the default), and the newest too when that is another one
        $runDirs = @(); $aboutDir = ''
        if (Test-BetaSwitch 'SKYO_BETA_REPORT_RUNPICK') {
            $running = ''; if ($opt.ContainsKey('RunningDir')) { $running = [string]$opt.RunningDir }
            $runs = Get-BetaRuns $root $running
            if ($runs.Count) {
                $pick = $null
                if ($opt.ContainsKey('RunDir') -and $opt.RunDir) { $pick = @($runs | Where-Object { $_.Dir -eq $opt.RunDir }) | Select-Object -First 1 }
                if (-not $pick) { $pick = $runs[(Get-DefaultRunIndex $runs)] }
                $chosen = @($pick); if ($runs[0].Dir -ne $pick.Dir) { $chosen += $runs[0] }
                $aboutDir = $pick.Dir
                foreach ($r in $chosen) {
                    $info.Add("run included: $($r.Name)$(if ($r.Dir -eq $pick.Dir) { ' (the one the report is about)' } else { ' (the newest)' }): $(if ($r.Running) { 'still running' } elseif ($r.Crashed) { 'CRASHED' } else { 'no crash seen' })")
                    $runDirs += $r.Dir
                }
            }
        }
        else {
            $run = Get-ChildItem -LiteralPath (Join-Path $root 'runs') -Directory -ErrorAction SilentlyContinue | Sort-Object LastWriteTime | Select-Object -Last 1
            if ($run) { $runDirs += $run.FullName; $aboutDir = $run.FullName }
        }
        foreach ($dir in $runDirs) {
            $runName = Split-Path -Leaf $dir
            $rd = Join-Path $tmp ('run_' + $runName); New-Item -ItemType Directory -Force -Path $rd | Out-Null
            foreach ($f0 in @(Get-ChildItem -LiteralPath $dir -File)) {
                if ($f0.Extension -notin @('.txt', '.log', '.ini')) { $info.Add("left out (file type) run_$runName\$($f0.Name) ($($f0.Length) bytes)"); continue }   # no pictures, no cards
                $f = $f0.FullName; $nm = $f0.Name; $cut = if ($nm -eq 'frames.txt') { 3000 } else { 20000 }
                try { [IO.File]::WriteAllText((Join-Path $rd $nm), (Hide-Private ((Read-SharedCut $f $cut) -join "`r`n"))) }
                catch { $unread.Add("could not read run_$runName\${nm}: $($_.Exception.Message)") }
            }
        }
        # B125: the newest in-game report (F9 in flat, Shift+F9 in VR: saves\reports): the newest folder, or the newest group of files, pictures included; at most 6 MB in all, text through the same filter
        try {
            $rep = Join-Path $root 'saves\reports'
            if (Test-Path -LiteralPath $rep) {
                $items = @(Get-ChildItem -LiteralPath $rep -ErrorAction SilentlyContinue | Sort-Object LastWriteTime)
                $newest = $items | Select-Object -Last 1
                # B146: the one the tester picked ('' = none), else the one of the run the report is about
                $byChoice = Test-BetaSwitch 'SKYO_BETA_REPORT_MOMENT'
                if ($byChoice) {
                    $want = ''
                    if ($opt.ContainsKey('Moment')) { $want = [string]$opt.Moment }
                    else {
                        $mm = Get-BetaMoments $root; $k = Get-DefaultMomentIndex $mm (Get-BetaRuns $root) $aboutDir
                        if ($k -ge 0) { $want = $mm[$k].Dir }
                    }
                    $newest = $null
                    if ($want) { $newest = $items | Where-Object { $_.PSIsContainer -and $_.FullName -eq $want } | Select-Object -First 1 }
                    if (-not $newest) { $info.Add("in-game report: none$(if ($opt.ContainsKey('Moment')) { ' chosen' } else { ' from that start of the game' })") }
                }
                if ($newest) {
                    $files = if ($newest.PSIsContainer) { @(Get-ChildItem -LiteralPath $newest.FullName -File -Recurse -ErrorAction SilentlyContinue) } else { @($items | Where-Object { -not $_.PSIsContainer -and ($newest.LastWriteTime - $_.LastWriteTime).TotalSeconds -le 10 }) }
                    $gd = Join-Path $tmp 'ingame_report'; New-Item -ItemType Directory -Force -Path $gd | Out-Null
                    $room = 6MB; $added = 0
                    foreach ($g in $files) {
                        $ext = $g.Extension.ToLowerInvariant()
                        # B145: save states, memory cards, disc images and every other type never go in, whatever their size
                        if ($ext -notin $script:ReportTypes) { $info.Add("left out (file type) ingame_report\$($g.Name) ($($g.Length) bytes)"); continue }
                        $ownRoom = $byChoice -and $g.Name -eq 'picture.png' -and $g.Length -le $script:PictureBytes   # B146: the picture does not use up the 6 MB
                        if (-not $ownRoom -and $g.Length -gt $room) { $unread.Add("left out of ingame_report: $($g.Name) ($($g.Length) bytes, over the size cap)"); continue }
                        try {
                            if ($ext -in @('.txt', '.log', '.ini')) { [IO.File]::WriteAllText((Join-Path $gd $g.Name), (Hide-Private (Read-SharedText $g.FullName))) }
                            elseif ($ext -eq '.inputs') {
                                $t = Get-InputsText $g.FullName
                                if ($null -eq $t) { $info.Add("left out (not a text recording) ingame_report\$($g.Name) ($($g.Length) bytes)"); continue }
                                [IO.File]::WriteAllText((Join-Path $gd $g.Name), $t)
                            }
                            else { $fs = [IO.File]::Open($g.FullName, 'Open', 'Read', 'ReadWrite, Delete'); try { $os = [IO.File]::Create((Join-Path $gd $g.Name)); try { $fs.CopyTo($os) } finally { $os.Dispose() } } finally { $fs.Dispose() } }
                            if (-not $ownRoom) { $room -= $g.Length }; $added++
                        } catch { $unread.Add("could not read ingame_report\$($g.Name): $($_.Exception.Message)") }
                    }
                    $info.Add("in-game report included: $($newest.Name) ($added of $($files.Count) files)")
                }
            } else { $info.Add('in-game report: none (saves\reports does not exist)') }
        } catch { $unread.Add("could not read saves\reports: $($_.Exception.Message)") }
        foreach ($u in $unread) { $info.Add($u) }
        # B147: the private zip comes first, so that the public report can say whether there is one; it never throws
        $priv = $null; $test = $null; $sayPrivate = Test-BetaSwitch 'SKYO_BETA_REPORT_PRIVATE'
        if ($sayPrivate -and (Test-BetaSwitch 'SKYO_BETA_REPORT_MOMENT') -and $opt.ContainsKey('Private') -and $opt.Private -and $opt.ContainsKey('Moment') -and $opt.Moment) {
            if ($opt.ContainsKey('PrivateTest')) { $test = $opt.PrivateTest }
            $priv = New-PrivateSaveZip $root ([string]$opt.Moment) $outDir $stamp (Split-Path -Leaf $zipPath) $test
            $opt['PrivateResult'] = $priv
        }
        $plain = $info.ToArray()
        if ($sayPrivate) { $info.Add("Private quick save: $(if ($priv -and $priv.Zip) { "yes, available on request ($(Split-Path -Leaf $priv.Zip))" } else { 'no' })") }
        [IO.File]::WriteAllText((Join-Path $tmp 'info.txt'), (Hide-Private ($info -join "`r`n")))
        # the last gate: nothing of another type leaves this PC
        foreach ($x in @(Get-ChildItem -LiteralPath $tmp -File -Recurse)) { if ($x.Extension.ToLowerInvariant() -notin $script:ReportTypes) { Remove-Item -LiteralPath $x.FullName -Force } }
        if (Test-Path -LiteralPath $zipPath) { Remove-Item -LiteralPath $zipPath -Force }
        try {
            if ($priv -and $priv.Zip -and $test -and $test.ContainsKey('FailPublic')) { throw 'forced failure of the public zip (test)' }
            [IO.Compression.ZipFile]::CreateFromDirectory($tmp, $zipPath)
        }
        catch {
            if (-not ($priv -and $priv.Zip)) { throw }
            # B147: the public report comes first: give the private zip's space back and try once more
            Remove-Item -LiteralPath $priv.Zip -Force -ErrorAction SilentlyContinue
            Remove-Item -LiteralPath $zipPath -Force -ErrorAction SilentlyContinue
            $priv.Zip = ''; $priv.Error = 'removed again to make room for the public report'
            [IO.File]::WriteAllText((Join-Path $tmp 'info.txt'), (Hide-Private ((@($plain) + 'Private quick save: no') -join "`r`n")))
            [IO.Compression.ZipFile]::CreateFromDirectory($tmp, $zipPath)
        }
    }
    finally { Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue }
    $zipPath
}

# ---------------------------------------------------------------- reading a run's log (self-test, and the launcher's hidden start)
# Returns a list of problems (empty = fine) and fills $info with one-line facts.
function Test-RunLog([string]$out, [string]$mode, $launch, [int]$exitCode, $info) {
    $fail = New-Object 'Collections.Generic.List[string]'
    $text = ''
    foreach ($f in 'stdout.txt', 'stderr.txt') { $fp = Join-Path $out $f; if (Test-Path -LiteralPath $fp) { $text += [IO.File]::ReadAllText($fp) + "`n" } }
    if ($exitCode -ne 0) { $fail.Add("exit code $exitCode (expected 0)") }
    $tag = if ($mode -eq 'vr') { 'skyo-vr' } else { 'skyo-flat' }
    $m = [regex]::Match($text, "(?m)^\[$tag\] effective settings[^\r\n]*")
    if (-not $m.Success) { $fail.Add("no '[$tag] effective settings' line in the log") }
    else {
        $line = $m.Value
        $nFile = [regex]::Matches($line, '[(]file[)]').Count; $nEnv = [regex]::Matches($line, '[(]env[)]').Count; $nDef = [regex]::Matches($line, '[(]default').Count
        $info.Add("effective-settings line: $($line.Length) characters; marked file: $nFile, env: $nEnv, default: $nDef")
        $hot = '1'; try { $ini_ = Read-SettingsIni $launch.Env['SKYO_SETTINGS_FILE']; if ($ini_.common.Contains('SKYO_HOTAS')) { $hot = $ini_.common['SKYO_HOTAS'] } } catch { }
        foreach ($tok in @("SKYO_HOTAS=$hot", 'SKYO_VR_SEA_FOAM_STYLE=1')) { if ($line -notmatch [regex]::Escape($tok)) { $fail.Add("the settings line lacks $tok") } }
        if ($launch.ReadsFile -and $line -notmatch '[(]file[)]') { $fail.Add('the game reads the settings file but no value is marked (file)') }
    }
    $v = [regex]::Match($text, '(?m)^\[vu\] compiled in: (\d+) VU1 programs, (\d+) VU0 programs')
    if (-not $v.Success) { $fail.Add("no '[vu] compiled in' line") }
    else { $info.Add($v.Value); if ([int]$v.Groups[1].Value -lt 100) { $fail.Add('fewer than 100 VU1 programs compiled in (the vector program set is incomplete)') } }
    if ($text -match $script:CrashPattern) { $fail.Add('the log reports a crash') }
    ,$fail
}

# ---------------------------------------------------------------- B126: small logs on the player's drive
# What the beta keeps per run folder (runs\<stamp>_<vr|flat>):
#   steer.log   not written at all (the per-field steering trace, 414 MB of 500 MB in one tester's 6 hours). Opt-in: set SKYO_VR_STEER_LOG (any value but 0) in the launcher's environment.
#   frames.txt  SKYO_FRAMES_LOG=compact (default; full = untouched): after the run it is cut to per-minute summary + every frame over 100 ms + the last 3000 frames in full.
#   stderr.txt  SKYO_LOG_QUIET=1 (default; 0 = untouched): lines that repeat (same text, digits ignored, more than 30 times) are thinned to the first 3 and every 20th; one-off lines,
#               warnings / errors / crash lines and the first 300 and last 400 lines stay in full. A table of what was thinned is written at the top of the file.
#   pause_nofit_dump.txt  capped by the game at 200 KB (SKYO_PAUSE_NOFIT_DUMP_KB, 0 = no cap).
#   runs\       the newest SKYO_BETA_KEEP_RUNS (default 10) run folders stay; older ones that match the stamp pattern are deleted at the next launch.
# The thinning runs on a FINISHED run (when the launcher sees the game close, and at the next launch for runs it missed), never on a run that is still being written.
# The dev launchers (tools\play_skyo_*.ps1) do not call any of this: their logs stay full.
function Initialize-LogCompact {
    if ('SkyoLogCompact' -as [type]) { return }
    Add-Type -TypeDefinition @'
using System;
using System.IO;
using System.Text;
using System.Collections.Generic;
using System.Globalization;
public static class SkyoLogCompact {
    static readonly Encoding L1 = Encoding.GetEncoding(28591);
    static void Swap(string tmp, string path) { if (File.Exists(path)) File.Delete(path); File.Move(tmp, path); }
    // frames.txt: header, per-minute summary, every frame over hitchMs (up to maxHitch), the last tailN frames in full
    public static string Frames(string path, double hitchMs, int tailN, int maxHitch) {
        long before = new FileInfo(path).Length;
        string header = null; long frames = 0; int hitchTotal = 0;
        List<string> hitches = new List<string>();
        Queue<string> tail = new Queue<string>();
        List<string> tailHit = new List<string>();
        double minuteAcc = 0, minuteSum = 0, minuteMax = 0; int minuteN = 0, minuteH33 = 0, minuteH100 = 0, minuteIdx = 0;
        List<string> mins = new List<string>();
        using (StreamReader sr = new StreamReader(path, L1)) {
            string line;
            while ((line = sr.ReadLine()) != null) {
                if (header == null) { header = line; continue; }
                if (line.Length == 0) continue;
                frames++;
                string[] f = line.Split(' ');
                double wall;
                if (f.Length < 2 || !double.TryParse(f[1], NumberStyles.Float, CultureInfo.InvariantCulture, out wall)) wall = 0;
                minuteAcc += wall; minuteSum += wall; minuteN++;
                if (wall > minuteMax) minuteMax = wall;
                if (wall > 33.4) minuteH33++;
                bool hit = wall > hitchMs;
                if (hit) { minuteH100++; hitchTotal++; if (hitches.Count < maxHitch) hitches.Add(line); }
                tail.Enqueue(line);
                if (tail.Count > tailN) tail.Dequeue();
                if (minuteAcc >= 60000.0) {
                    mins.Add(string.Format(CultureInfo.InvariantCulture, "{0} {1} {2:F2} {3:F1} {4} {5}", minuteIdx, minuteN, minuteSum / minuteN, minuteMax, minuteH33, minuteH100));
                    minuteIdx++; minuteAcc = 0; minuteSum = 0; minuteMax = 0; minuteN = 0; minuteH33 = 0; minuteH100 = 0;
                }
            }
        }
        if (minuteN > 0) mins.Add(string.Format(CultureInfo.InvariantCulture, "{0} {1} {2:F2} {3:F1} {4} {5} (partial)", minuteIdx, minuteN, minuteSum / minuteN, minuteMax, minuteH33, minuteH100));
        // hitches that are also in the tail block are not written twice
        long firstTail = long.MaxValue;
        if (tail.Count > 0) { string t0 = tail.Peek(); int sp = t0.IndexOf(' '); long.TryParse(sp > 0 ? t0.Substring(0, sp) : t0, out firstTail); }
        string tmp = path + ".tmp";
        using (StreamWriter w = new StreamWriter(tmp, false, L1)) {
            w.Write("# frames.txt, compact (SKYO_FRAMES_LOG=compact; full = every frame): thinned by the launcher after the run. Original: " + frames + " frames, " + (before / 1024) + " KB.\n");
            w.Write((header ?? "") + "\n");
            w.Write("# per-minute summary of the game's frame time (wall time, minute index counted from the first frame): minute frames mean_ms max_ms frames_over_33ms frames_over_" + hitchMs.ToString("F0", CultureInfo.InvariantCulture) + "ms\n");
            foreach (string m in mins) w.Write("m " + m + "\n");
            w.Write("# every frame over " + hitchMs.ToString("F0", CultureInfo.InvariantCulture) + " ms, in full, before the last block (" + hitchTotal + " in the run" + (hitchTotal > maxHitch ? ", only the first " + maxHitch + " written" : "") + ")\n");
            foreach (string h in hitches) {
                int sp = h.IndexOf(' '); long fr; if (sp > 0 && long.TryParse(h.Substring(0, sp), out fr) && fr >= firstTail) continue;
                w.Write(h + "\n");
            }
            w.Write("# the last " + tail.Count + " frames, in full\n");
            foreach (string t in tail) w.Write(t + "\n");
        }
        Swap(tmp, path);
        return "frames.txt " + (before / 1024) + " KB -> " + (new FileInfo(path).Length / 1024) + " KB (" + frames + " frames, " + hitchTotal + " over " + hitchMs.ToString("F0", CultureInfo.InvariantCulture) + " ms)";
    }
    static string KeyOf(string line) {
        StringBuilder sb = new StringBuilder(64);
        bool inDigits = false;
        int n = Math.Min(line.Length, 72);
        for (int i = 0; i < n; i++) {
            char c = line[i];
            if (c >= '0' && c <= '9') { if (!inDigits) sb.Append('#'); inDigits = true; }
            else { inDigits = false; sb.Append(c); }
        }
        return sb.ToString();
    }
    static readonly string[] Important = { "error", "warn", "fail", "cannot", "crash", "fatal", "exception", "abort", "memory cap", "unhandled", "effective settings", "not found", "overflow", "out of" };
    static bool IsImportant(string line) {
        string l = line.ToLowerInvariant();
        for (int i = 0; i < Important.Length; i++) if (l.IndexOf(Important[i], StringComparison.Ordinal) >= 0) return true;
        return false;
    }
    // B134: lines that must stay whole whatever their count: the moon's per-minute summary, the crash report, thread names, shader / pipeline lines
    static bool NeverThin(string line) {
        return line.StartsWith("[skyo-moon] last 60 s", StringComparison.Ordinal) || line.StartsWith("[crash]", StringComparison.Ordinal) ||
               line.StartsWith("[threads]", StringComparison.Ordinal) || line.StartsWith("[skyo-pipe]", StringComparison.Ordinal);
    }
    // stderr.txt: lines that repeat are thinned; everything else stays
    public static string Stderr(string path, int noisyOver, int every, int headN, int tailN) {
        long before = new FileInfo(path).Length;
        List<string> lines = new List<string>();
        using (StreamReader sr = new StreamReader(path, L1)) { string line; while ((line = sr.ReadLine()) != null) lines.Add(line); }
        Dictionary<string, int> count = new Dictionary<string, int>();
        string[] keys = new string[lines.Count];
        for (int i = 0; i < lines.Count; i++) {
            string k = KeyOf(lines[i]); keys[i] = k;
            int c; count.TryGetValue(k, out c); count[k] = c + 1;
        }
        Dictionary<string, int> seen = new Dictionary<string, int>();
        Dictionary<string, int> kept = new Dictionary<string, int>();
        List<string> outLines = new List<string>();
        for (int i = 0; i < lines.Count; i++) {
            string k = keys[i]; int total = count[k];
            int s; seen.TryGetValue(k, out s); s++; seen[k] = s;
            bool keep = true;
            if (total > noisyOver && i >= headN && i < lines.Count - tailN && !NeverThin(lines[i])) {   // B131: the moon's per-minute summary is never thinned; B134: nor the crash, thread and pipeline lines
                int ev = IsImportant(lines[i]) ? Math.Max(1, every / 4) : every;
                keep = s <= 3 || s % ev == 0;
            }
            if (keep) { outLines.Add(lines[i]); int kc; kept.TryGetValue(k, out kc); kept[k] = kc + 1; }
        }
        List<string> tab = new List<string>();
        foreach (KeyValuePair<string, int> kv in count) {
            int kc; kept.TryGetValue(kv.Key, out kc);
            if (kv.Value > kc) tab.Add(string.Format(CultureInfo.InvariantCulture, "{0,7} -> {1,5}  {2}", kv.Value, kc, kv.Key));
        }
        tab.Sort(delegate(string a, string b) { return string.CompareOrdinal(b, a); });
        string tmp = path + ".tmp";
        using (StreamWriter w = new StreamWriter(tmp, false, L1)) {
            w.Write("[skyo-log] stderr.txt, quiet (SKYO_LOG_QUIET=1; 0 = every line): thinned by the launcher after the run. Original " + lines.Count + " lines, " + (before / 1024) + " KB; lines that repeat more than " + noisyOver + " times (digits ignored) keep their first 3 and every " + every + "th (every " + Math.Max(1, every / 4) + "th when they look like a warning); the first " + headN + " and the last " + tailN + " lines and every other line are kept.\n");
            w.Write("[skyo-log] thinned lines: original count -> kept, text (digits as #):\n");
            int shown = 0; foreach (string t in tab) { if (shown++ >= 60) break; w.Write("[skyo-log]   " + t + "\n"); }
            foreach (string o in outLines) w.Write(o + "\n");
        }
        Swap(tmp, path);
        return "stderr.txt " + (before / 1024) + " KB -> " + (new FileInfo(path).Length / 1024) + " KB (" + lines.Count + " -> " + outLines.Count + " lines)";
    }
}
'@
}

function Get-BetaKeepRuns { $n = 0; if ([int]::TryParse([string]$env:SKYO_BETA_KEEP_RUNS, [ref]$n) -and $n -ge 1) { $n } else { 10 } }

# Thins the logs of one FINISHED run folder. Returns the lines to put in the launcher log. Never throws.
function Invoke-RunLogCompaction([string]$runDir) {
    $notes = New-Object 'Collections.Generic.List[string]'
    try {
        $marker = Join-Path $runDir 'logs_thinned.txt'
        if (Test-Path -LiteralPath $marker) { return ,@() }
        $quiet = ($env:SKYO_LOG_QUIET -ne '0'); $frames = ($env:SKYO_FRAMES_LOG -ne 'full')
        if (-not $quiet -and -not $frames) { return ,@() }
        Initialize-LogCompact
        $dirTime = (Get-Item -LiteralPath $runDir).LastWriteTime   # restored below: the bug report takes the newest run folder by this time
        $f = Join-Path $runDir 'frames.txt'; $e = Join-Path $runDir 'stderr.txt'
        $sizeBefore = 0; foreach ($x in @($f, $e)) { if (Test-Path -LiteralPath $x) { $sizeBefore += (Get-Item -LiteralPath $x).Length } }
        # B174: a try that stopped half way (stderr.txt in use) left a thinned frames.txt: never thin a file twice
        $isThin = { param($p) $r = New-Object IO.StreamReader($p); try { [string]$l = $r.ReadLine() } finally { $r.Dispose() }; $l.StartsWith('# frames.txt, compact') -or $l.StartsWith('[skyo-log]') }
        if ($frames -and (Test-Path -LiteralPath $f) -and -not (& $isThin $f)) { $notes.Add('log thinning: ' + [SkyoLogCompact]::Frames($f, 100.0, 3000, 3000)) }
        if ($quiet -and (Test-Path -LiteralPath $e) -and -not (& $isThin $e)) { $notes.Add('log thinning: ' + [SkyoLogCompact]::Stderr($e, 30, 20, 300, 400)) }
        [IO.File]::WriteAllText($marker, ("logs thinned by the launcher at {0} (SKYO_FRAMES_LOG={1}, SKYO_LOG_QUIET={2}); frames.txt + stderr.txt were {3} KB`r`n" -f (Get-Date -Format 'yyyy-MM-dd HH:mm:ss'), $(if ($frames) { 'compact' } else { 'full' }), $(if ($quiet) { '1' } else { '0' }), [int]($sizeBefore / 1024)) + ($notes -join "`r`n") + "`r`n")
        (Get-Item -LiteralPath $runDir).LastWriteTime = $dirTime
    } catch { $notes.Add("log thinning of $runDir failed (the logs stay as they are): $($_.Exception.Message)") }
    ,$notes.ToArray()
}

# At a launch: delete the old run folders beyond the newest ($keep - 1: the new run makes the $keep-th) and thin the finished ones that were not thinned yet.
# Only folders of the install's own runs\ whose name is <yyyy-MM-dd_HH-mm-ss>_<vr|flat> are touched. Returns the lines for the launcher log. Never throws.
function Invoke-RunsMaintenance([string]$root, [int]$keep = 0) {
    $notes = New-Object 'Collections.Generic.List[string]'
    try {
        if ($keep -lt 1) { $keep = Get-BetaKeepRuns }
        $runsDir = Join-Path $root 'runs'
        if (-not (Test-Path -LiteralPath $runsDir)) { return ,@() }
        $runsFull = [IO.Path]::GetFullPath($runsDir).TrimEnd('\') + '\'
        $dirs = @(Get-ChildItem -LiteralPath $runsDir -Directory -ErrorAction SilentlyContinue | Where-Object { $_.Name -match '^\d{4}-\d{2}-\d{2}_\d{2}-\d{2}-\d{2}_(vr|flat)$' -and -not ($_.Attributes -band [IO.FileAttributes]::ReparsePoint) } | Sort-Object { $_.Name.Substring(0, 19) } -Descending)
        # a game of this install that is running: nothing is thinned (its folder is being written)
        $running = $false
        try { foreach ($p in @(Get-Process -Name ps2run -ErrorAction SilentlyContinue)) { $pp = ''; try { $pp = [string]$p.Path } catch { }; if ($pp -and $pp.StartsWith($root, [StringComparison]::OrdinalIgnoreCase)) { $running = $true } } } catch { }
        $kept = [Math]::Max(0, $keep - 1)
        $i = 0; $deleted = 0; $freed = 0L
        foreach ($d in $dirs) {
            $i++
            if ($i -le $kept) {
                if (-not $running -and ((Get-Date) - $d.LastWriteTime).TotalMinutes -gt 2) { foreach ($n in (Invoke-RunLogCompaction $d.FullName)) { $notes.Add("$($d.Name): $n") } }
                continue
            }
            if ($running -or ((Get-Date) - $d.LastWriteTime).TotalMinutes -le 2) { continue }
            $full = [IO.Path]::GetFullPath($d.FullName)
            if (-not $full.StartsWith($runsFull, [StringComparison]::OrdinalIgnoreCase)) { continue }
            try {
                $sz = 0L; foreach ($x in @(Get-ChildItem -LiteralPath $full -Recurse -File -ErrorAction SilentlyContinue)) { $sz += $x.Length }
                Remove-Item -LiteralPath $full -Recurse -Force -ErrorAction Stop
                $deleted++; $freed += $sz
            } catch { $notes.Add("old run folder not deleted: $($d.Name): $($_.Exception.Message)") }
        }
        $notes.Insert(0, ("old runs: keeping the newest {0} run folders (setting SKYO_BETA_KEEP_RUNS, default 10, the new run counts); {1} found, {2} deleted ({3:N1} MB freed)" -f $keep, $dirs.Count, $deleted, ($freed / 1MB)))
    } catch { $notes.Add("old-run clean-up failed (nothing else is affected): $($_.Exception.Message)") }
    ,$notes.ToArray()
}

# B126: the engine keeps its own copy of the log, saves\logs\ps2run_<stamp>.log (the newest 10, each a full copy of stderr.txt: up to 14 MB each in one tester's runs). Same thinning as stderr.txt (SKYO_LOG_QUIET).
# A file is thinned once (its first line then starts with "[skyo-log]"); never while a game of this install runs. Returns lines for the launcher log. Never throws.
function Invoke-EngineLogThinning([string]$root) {
    $notes = New-Object 'Collections.Generic.List[string]'
    try {
        if ($env:SKYO_LOG_QUIET -eq '0') { return ,@() }
        $dir = Join-Path $root 'saves\logs'
        if (-not (Test-Path -LiteralPath $dir)) { return ,@() }
        foreach ($p in @(Get-Process -Name ps2run -ErrorAction SilentlyContinue)) { $pp = ''; try { $pp = [string]$p.Path } catch { }; if ($pp -and $pp.StartsWith($root, [StringComparison]::OrdinalIgnoreCase)) { return ,@() } }
        Initialize-LogCompact
        foreach ($f in @(Get-ChildItem -LiteralPath $dir -Filter 'ps2run_*.log' -File -ErrorAction SilentlyContinue)) {
            if ($f.Length -lt 200KB -or ((Get-Date) - $f.LastWriteTime).TotalMinutes -le 2) { continue }
            $first = ''; try { $sr = New-Object IO.StreamReader($f.FullName); try { $first = [string]$sr.ReadLine() } finally { $sr.Dispose() } } catch { continue }
            if ($first.StartsWith('[skyo-log]')) { continue }
            $t = $f.LastWriteTime
            $notes.Add("engine log $($f.Name): " + [SkyoLogCompact]::Stderr($f.FullName, 30, 20, 300, 400))
            $f.LastWriteTime = $t
        }
    } catch { $notes.Add("thinning the engine logs failed (they stay as they are): $($_.Exception.Message)") }
    ,$notes.ToArray()
}
