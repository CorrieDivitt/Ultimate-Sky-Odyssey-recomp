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
                  'skyo_minimap_clamp', 'skyo_speed_cap', 'skyo_hotas_recentre', 'skyo_halt_guard', 'skyo_pad_menu', 'skyo_pause_step', 'skyo_exfat', 'skyo_quicksave', 'skyo_qol', 'skyo_speedrun_search')
    VkTag     = 'v1.4.363'
    VkUrl     = 'https://github.com/KhronosGroup/Vulkan-Headers/archive/refs/tags/v1.4.363.zip'
    VkSha256  = '112c94f35e6ff2f85d4b92b50d0611883a6467dab202a2547312defb87351c16'
    OxrTag    = 'release-1.1.54'
    OxrUrl    = 'https://github.com/KhronosGroup/OpenXR-SDK/archive/refs/tags/release-1.1.54.zip'
    OxrSha256 = '2722e252af11acef581eb746f40d98c772258cfdd35d9f4b9b6e5ac8776407bf'
    NumpyUrl  = 'https://files.pythonhosted.org/packages/45/74/bb9161943fb65caf24e4bb04c788f5c7815e6cb78ac595e7f46781033c82/numpy-2.5.5-cp313-cp313-win_amd64.whl'
    NumpySha256 = 'e0608d1585557b68dcb6a70a41654f7536567960afad79d91752d2863b242b68'
    NumpyFile = 'numpy-2.5.5-cp313-cp313-win_amd64.whl'
    VrGame    = 'skyo_beta'
    FlatGame  = 'skyo_flat_beta'
}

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
#   Also    a second key that moves with it: name -> @(off value, on value)
function Get-BetaOptions {
    @(
        @{ Id = 'hotas';     Key = 'SKYO_HOTAS';             Sec = 'common'; Low = '1';      Built = '1' },
        @{ Id = 'steamvr';   Key = 'SKYO_VR_STEAMVR';        Sec = 'vr';     Low = '1';      Built = '1' },
        @{ Id = 'far';       Key = 'SKYO_FAR';               Sec = 'common'; Low = '0';      Built = 'max' },
        @{ Id = 'shadows';   Key = 'SKYO_VR_SHADOW_START';   Sec = 'common'; Low = '0';      Built = '1' },
        @{ Id = 'cliff';     Key = 'SKYO_FAR_SKIRT_SEA';     Sec = 'common'; Low = '0';      Built = '0' },
        @{ Id = 'lightning'; Key = 'SKYO_LIGHTNING';         Sec = 'common'; Low = '0';      Built = 'full'; BuiltVr = 'reduced' },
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
        @{ Id = 'resw';      Key = 'SKYO_FLAT_W';            Sec = 'flat';   Low = '';       Built = '1600' },
        @{ Id = 'resh';      Key = 'SKYO_FLAT_H';            Sec = 'flat';   Low = '';       Built = '900' }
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
# pixels (e.g. 3440x1440 with a 3440x1400 work area), so Window was always full screen (B90 fault). A requested size that fits is kept; otherwise 80 % of the
# work area. SKYO_BETA_WINDOW_FIT=0 = off (the requested size goes through as before). Returns @{ W; H; Fits; Work } .
function Get-FlatWindowSize([int]$w, [int]$h) {
    $wa = $null
    try { Add-Type -AssemblyName System.Windows.Forms; $r = [Windows.Forms.Screen]::PrimaryScreen.WorkingArea; if ($r.Width -ge 640 -and $r.Height -ge 480) { $wa = $r } } catch { }
    if ($w -lt 320 -or $h -lt 240) { $w = 1600; $h = 900 }
    if (-not $wa) { return @{ W = $w; H = $h; Fits = $true; Work = 'unknown' } }
    $work = "$($wa.Width)x$($wa.Height)"
    if (($w + 16) -le $wa.Width -and ($h + 47) -le $wa.Height) { return @{ W = $w; H = $h; Fits = $true; Work = $work } }
    @{ W = [int]([math]::Floor($wa.Width * 0.8 / 2) * 2); H = [int]([math]::Floor($wa.Height * 0.8 / 2) * 2); Fits = $false; Work = $work }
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
        $low = $o.Low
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

# ---------------------------------------------------------------- starting the game
# Builds what Play needs: exe, arguments, working directory, the per-process environment. $Mode = 'vr' | 'flat'.
# $Cfg keys: Fullscreen (bool), SteamVr (bool: VR with SteamVR, else the system default runtime), OutDir, Card, SelfTest (bool), Frames (int).
# Only paths and the runtime go into the environment (XR_RUNTIME_JSON, SKYO_SETTINGS_FILE, log and data paths, SKYO_FLAT = which build mode); the
# settings come from saves\skyo_settings.ini. A game built before the settings file existed cannot read it: then (and only then) the file's lines are
# handed over as environment variables for this one process, and the launch says so.
function New-GameLaunch([string]$root, [string]$mode, $cfg) {
    foreach ($d in @(@('Fullscreen', $false), @('SteamVr', $false), @('OutDir', ''), @('Card', ''), @('Ini', ''), @('SelfTest', $false), @('Frames', 0))) { if (-not $cfg.ContainsKey($d[0])) { $cfg[$d[0]] = $d[1] } }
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
    $env_['SKYO_VR_STEER_LOG'] = Join-Path $out 'steer.log'
    if ($mode -eq 'flat') { $env_['SKYO_FLAT'] = '1' }
    else {
        $rt = Get-OpenXrRuntimes
        if ($cfg.SteamVr -and $rt.SteamVr) { $env_['XR_RUNTIME_JSON'] = $rt.SteamVr; $notes.Add("VR runtime: SteamVR ($($rt.SteamVr)), this process only") }
        elseif ($cfg.SteamVr) { $notes.Add('VR runtime: SteamVR was asked for but is not installed; the system default runtime is used') }
        else { $notes.Add('VR runtime: the system default OpenXR runtime') }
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
        $fit = Get-FlatWindowSize $rw $rh
        $env_['SKYO_FLAT_W'] = [string]$fit.W; $env_['SKYO_FLAT_H'] = [string]$fit.H   # (the shell's own SKYO_* variables are cleared before the start, so this is the only source)
        $notes.Add(("Window mode: asked {0}x{1}, work area {2}, the game gets {3}x{4}{5}" -f $rw, $rh, $fit.Work, $fit.W, $fit.H, $(if ($fit.Fits) { ' (as asked)' } else { ' (80 % of the work area: the asked size does not fit, which would make the game start in full screen)' })))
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

function Hide-Private([string]$text) {
    if ([string]::IsNullOrEmpty($text)) { return $text }
    $o = [Text.RegularExpressions.RegexOptions]'IgnoreCase, CultureInvariant'
    $R = [Text.RegularExpressions.Regex]
    if ($null -ne $script:HomePattern) { $text = $script:HomePattern.Replace($text, '~') }
    $text = $R::Replace($text, '(?<![\w.~$\\/-])[a-z]:[\\/](?:users|documents and settings)[\\/][^\\/\r\n"''<>|:*?]+', '~', $o)
    $text = $R::Replace($text, '(?<![\w.~$\\/-])/(?:[a-z]/users|home|users)/[^/\s"''<>|:*?]+', '~', $o)
    $text = $R::Replace($text, 'OneDrive - [^\\/\r\n"''<>|:*?]+', 'OneDrive - <org>', $o)
    $text = $R::Replace($text, '(?<![\w\\])\\\\[\w.$-]+\\[^\\\s"''<>|]+', '\\<server>\<share>', $o)
    foreach ($pair in @(@($env:USERNAME, '<user>'), @($env:USERDOMAIN, '<pc>'), @($env:COMPUTERNAME, '<pc>'))) {
        $word = [string]$pair[0]
        if ($word.Length -ge 3) { $text = $R::Replace($text, '(?<![\w])' + $R::Escape($word) + '(?![\w])', $pair[1], $o) }
    }
    $text = $R::Replace($text, '[\w.+-]+@[\w-]+(?:\.[\w-]+)+', '<e-mail>', $o)
    $text = $R::Replace($text, '\bS-1-\d{1,2}(?:-\d+){1,14}\b', '<sid>', $o)
    $text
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

# ---------------------------------------------------------------- the bug report: a local zip only, nothing is sent anywhere
function New-BugReport([string]$root, [string]$outDir) {
    Add-Type -AssemblyName System.IO.Compression
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    if (-not $outDir) { $outDir = Join-Path $root 'reports' }
    New-Item -ItemType Directory -Force -Path $outDir | Out-Null
    $stamp = Get-Date -Format 'yyyy-MM-dd_HH-mm-ss'
    $zipPath = Join-Path $outDir "SkyOdysseyBetaReport_$stamp.zip"
    $tmp = Join-Path ([IO.Path]::GetTempPath()) "skyo_report_$stamp"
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
        if (Test-Path -LiteralPath $st.Ini) { & $addText 'skyo_settings.ini' { Read-SharedText $st.Ini } }
        $vt = Join-Path $root 'build\beta\version.txt'
        if (Test-Path -LiteralPath $vt) { & $addText 'build_version.txt' { Read-SharedText $vt } }
        # the newest build logs and the newest run folder (its text logs; frames.txt cut to its last 3000 lines)
        foreach ($bl in @(Get-ChildItem -LiteralPath (Join-Path $root 'build\beta\logs') -Filter '*.log' -ErrorAction SilentlyContinue | Where-Object { $_.Name -notlike 'launcher*' } | Sort-Object LastWriteTime | Select-Object -Last 2)) { $f = $bl.FullName; & $addText ('build_' + $bl.Name) { (Read-SharedTail $f 4000) -join "`r`n" } }
        # B91: the launcher's own logs (and the older ones, the transcript is left out) and the .cmd's stderr file: <install>\logs, or the fallback folder
        $ll = Get-LauncherLogDir $root
        foreach ($lf in @(Get-ChildItem -LiteralPath $ll -Filter 'launcher*.log' -ErrorAction SilentlyContinue | Where-Object { $_.Name -notlike '*transcript*' } | Sort-Object LastWriteTime | Select-Object -Last 3)) { $f = $lf.FullName; & $addText ('launcher_log_' + $lf.Name) { (Read-SharedTail $f 3000) -join "`r`n" } }
        foreach ($n in 'launcher_stderr.txt', 'launcher_probe.txt') {   # B125: launcher_probe.txt was asked for by BETA_TESTERS.md but left out of the zip
            $f = Join-Path $ll $n
            if (Test-Path -LiteralPath $f) { & $addText $n { Read-SharedText $f } }
        }
        $run = Get-ChildItem -LiteralPath (Join-Path $root 'runs') -Directory -ErrorAction SilentlyContinue | Sort-Object LastWriteTime | Select-Object -Last 1
        if ($run) {
            $rd = Join-Path $tmp ('run_' + $run.Name); New-Item -ItemType Directory -Force -Path $rd | Out-Null
            foreach ($f0 in @(Get-ChildItem -LiteralPath $run.FullName -File)) {
                if ($f0.Extension -notin @('.txt', '.log', '.ini')) { continue }   # no pictures, no cards
                $f = $f0.FullName; $nm = $f0.Name; $cut = if ($nm -eq 'frames.txt') { 3000 } else { 20000 }
                try { [IO.File]::WriteAllText((Join-Path $rd $nm), (Hide-Private ((Read-SharedTail $f $cut) -join "`r`n"))) }
                catch { $unread.Add("could not read run_$($run.Name)\${nm}: $($_.Exception.Message)") }
            }
        }
        # B125: the newest in-game report (F9 in flat, Shift+F9 in VR: saves\reports): the newest folder, or the newest group of files, pictures included; at most 6 MB in all, text through the same filter
        try {
            $rep = Join-Path $root 'saves\reports'
            if (Test-Path -LiteralPath $rep) {
                $items = @(Get-ChildItem -LiteralPath $rep -ErrorAction SilentlyContinue | Sort-Object LastWriteTime)
                $newest = $items | Select-Object -Last 1
                if ($newest) {
                    $files = if ($newest.PSIsContainer) { @(Get-ChildItem -LiteralPath $newest.FullName -File -Recurse -ErrorAction SilentlyContinue) } else { @($items | Where-Object { -not $_.PSIsContainer -and ($newest.LastWriteTime - $_.LastWriteTime).TotalSeconds -le 10 }) }
                    $gd = Join-Path $tmp 'ingame_report'; New-Item -ItemType Directory -Force -Path $gd | Out-Null
                    $room = 6MB
                    foreach ($g in $files) {
                        if ($g.Length -gt $room) { $unread.Add("left out of ingame_report: $($g.Name) ($($g.Length) bytes, over the size cap)"); continue }
                        try {
                            if ($g.Extension -in @('.txt', '.log', '.ini')) { [IO.File]::WriteAllText((Join-Path $gd $g.Name), (Hide-Private (Read-SharedText $g.FullName))) }
                            else { $fs = [IO.File]::Open($g.FullName, 'Open', 'Read', 'ReadWrite, Delete'); try { $os = [IO.File]::Create((Join-Path $gd $g.Name)); try { $fs.CopyTo($os) } finally { $os.Dispose() } } finally { $fs.Dispose() } }
                            $room -= $g.Length
                        } catch { $unread.Add("could not read ingame_report\$($g.Name): $($_.Exception.Message)") }
                    }
                    $info.Add("in-game report included: $($newest.Name) ($($files.Count) files)")
                }
            } else { $info.Add('in-game report: none (saves\reports does not exist)') }
        } catch { $unread.Add("could not read saves\reports: $($_.Exception.Message)") }
        foreach ($u in $unread) { $info.Add($u) }
        [IO.File]::WriteAllText((Join-Path $tmp 'info.txt'), (Hide-Private ($info -join "`r`n")))
        if (Test-Path -LiteralPath $zipPath) { Remove-Item -LiteralPath $zipPath -Force }
        [IO.Compression.ZipFile]::CreateFromDirectory($tmp, $zipPath)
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
    if ($text -match '(?m)^\[crash\]|unhandled exception') { $fail.Add('the log reports a crash') }
    ,$fail
}
