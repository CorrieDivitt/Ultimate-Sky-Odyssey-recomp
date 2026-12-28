# Sky Odyssey beta launcher: everything that is not about controls (dot-sourced by SkyOdysseyBeta.ps1; no Windows Forms, no WPF).
# Takes and returns plain values; progress is reported through a callback. Needs beta_common.ps1, $Root, Write-LLog and Initialize-LauncherCore.
# Plain ASCII, like the other launcher files.

# ------------------------------------------------------------------ paths and state
function Initialize-LauncherCore {
    $script:BetaDir = Join-Path $Root 'build\beta'
    $script:StateFile = Join-Path $BetaDir 'launcher_state.txt'
    $script:IniFile = Join-Path $Root 'saves\skyo_settings.ini'
    $script:CardFile = Join-Path $Root 'saves\skyo_card.ps2'
}
# a window's session: the launcher's memory, the install child, the running game, the changed options
function Start-LauncherSession {
    $script:State = Read-State
    $script:Child = $null
    $script:Game = $null
    $script:Seq = 0
    $script:Dirty = @{}            # option id -> $true: changed in this window and not written yet
    $script:CrashOffered = @{}     # run folder -> offered already (at most once per run)
    $script:PendingCrashRun = ''
    $script:RaUnsentNote = ''        # B166: unlocks the last game run could not send
    $script:FarAll = @($script:Choices['far'])
}

# the launcher's own little memory (disc path, last choices)
function Read-State {
    # a first start (no state file) chooses full screen (borderless, at the desktop's size); a launcher memory that exists keeps its own choice
    $s = @{ iso = ''; play = 'flat'; fullscreen = $(if (Test-Path -LiteralPath $StateFile) { '0' } else { '1' }); build = 'both'; far = '1'; rmtools = '0'; ui = 'new'; uifails = '0'; raaward = '0' }
    if (Test-Path -LiteralPath $StateFile) {
        foreach ($l in (Get-Content -LiteralPath $StateFile)) { $i = $l.IndexOf('='); if ($i -gt 0) { $s[$l.Substring(0, $i)] = $l.Substring($i + 1) } }
    }
    $s
}
function Save-State($s) {
    New-Item -ItemType Directory -Force -Path $BetaDir | Out-Null
    [IO.File]::WriteAllLines($StateFile, @($s.Keys | ForEach-Object { "$_=$($s[$_])" }))
}
# what the window starts with: @{ Iso; FarLand; RemoveTools; Build; Play; Fullscreen }
function Get-InitialChoices {
    $iso = $State.iso
    if ((-not $iso -or -not (Test-Path -LiteralPath $iso)) -and (Test-Path -LiteralPath (Join-Path $Root ('gamefiles\' + $Beta.IsoName)))) { $iso = Join-Path $Root ('gamefiles\' + $Beta.IsoName) }   # an installed copy
    $st = Get-InstallState $Root
    $play = $(if ($State.play -eq 'vr' -or (-not $st.FlatBuilt -and $st.VrBuilt)) { 'vr' } else { 'flat' })
    @{ Iso = $iso; FarLand = ($State.far -ne '0'); RemoveTools = ($State.rmtools -eq '1'); Build = $State.build; Play = $play; Fullscreen = ($State.fullscreen -eq '1') }
}

# ------------------------------------------------------------------ settings: options <-> saves\skyo_settings.ini (option table: beta_common.ps1 Get-BetaOptions)
# Reading: id -> value as the game will see it (an absent file = the low-end values). Writing: only the options that were changed (Save-Options).
function Convert-SetText([string]$text) {   # "far=4000,smooth=1" -> id -> value
    $h = @{}
    foreach ($p in ($text -split '[,;]')) { $i = $p.IndexOf('='); if ($i -gt 0) { $h[$p.Substring(0, $i).Trim()] = $p.Substring($i + 1).Trim() } }
    $h
}

# every choice list: id -> (value, label) pairs. Values are what goes into the settings file.
$script:Choices = @{
    far       = @(@('0', 'STOCK (the game''s own, 2 km)'), @('4000', '4 km'), @('8000', '8 km'), @('12000', '12 km'), @('20000', '20 km'), @('30000', '30 km'), @('smart', 'SMART (needs far land)'), @('max', 'MAX'))
    lightning = @(@('0', 'Off'), @('reduced', 'Low'), @('full', 'Full'))
    clouds    = @(@('0', 'None'), @('1', 'Few'), @('2', 'Normal'), @('3', 'Many'))
    forest    = @(@('0', 'Off'), @('1', 'Light'), @('2', 'Normal'), @('3', 'Full'))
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
# Where value $v sits in the list of $id: @{ Index; Added }. A value the list lacks (typed into the file by hand, or a menu step) is appended and
# stays visible: Added is then its label (the window adds that line to its list).
function Get-ChoiceIndex([string]$id, [string]$v) {
    $list = @($script:Choices[$id])
    $i = -1
    for ($k = 0; $k -lt $list.Count; $k++) { if ([string]$list[$k][0] -eq $v) { $i = $k } }
    $added = $null
    if ($i -lt 0) {
        $added = "$v (from the settings file)"
        $script:Choices[$id] = @($list + , @($v, $added))
        $i = $list.Count
    }
    @{ Index = $i; Added = $added }
}
function Get-ChoiceValue([string]$id, [int]$index) { [string]$script:Choices[$id][$index][0] }
# The draw distance steps to offer. SMART needs the far land: without it the step is not offered (unless it is the one chosen, $keep).
function Get-FarChoiceList([bool]$hasFar, [string]$keep) {
    $list = @($script:FarAll | Where-Object { $hasFar -or $_[0] -ne 'smart' -or $keep -eq 'smart' })
    , $list
}

# The options the user changed since the last write (ids of Get-BetaOptions, and 'res' for the two resolution values)
function Set-Dirty([string]$id) { $script:Dirty[$id] = $true }
function Clear-Dirty { $script:Dirty = @{} }
# $current = dirty id -> the window's value ('res' -> the resolution box's text). Returns what to write (resolution is two options).
function ConvertTo-ChangedValues($current) {
    $h = @{}
    foreach ($id in @($current.Keys)) {
        if ($id -eq 'res') {
            if ([string]$current[$id] -match '^\s*(\d{3,5})\s*[xX]\s*(\d{3,5})\s*$') { $h['resw'] = $Matches[1]; $h['resh'] = $Matches[2] }
            continue
        }
        $h[$id] = $current[$id]
    }
    $h
}
# What to show for every option the user has NOT changed since the last write, from the file (B90: the launcher never overwrites what the game's menu
# wrote since): @{ Values = id -> value; Res = "WxH" or $null }
function Get-SyncValues([string]$mode) {
    $c = Get-AllChoices $IniFile $mode
    $v = @{}
    foreach ($id in @($c.Keys)) {
        if ($script:Dirty.ContainsKey($id)) { continue }
        if ($id -eq 'resw' -or $id -eq 'resh') { continue }
        $v[$id] = [string]$c[$id]
    }
    $res = $null
    if (-not $script:Dirty.ContainsKey('res')) { $res = "$($c['resw'])x$($c['resh'])" }
    @{ Values = $v; Res = $res }
}
# B90: every speed option to its low-end value, marked as changed (written when Play is pressed): @{ Values = id -> value (ordered); Res; Fullscreen }
function Get-LowEndValues($desk, [string[]]$keep = @()) {   # $keep = ids it leaves alone; the intro skip is never part of it
    $low = Get-BetaDefaults
    $v = [ordered]@{}
    foreach ($o in (Get-BetaOptions)) {
        if ($o.Id -eq 'hotas' -or $o.Id -eq 'steamvr' -or $o.Id -eq 'resw' -or $o.Id -eq 'resh' -or $o.Id -eq 'skipintro' -or $o.Id -eq 'borderless' -or $keep -contains $o.Id) { continue }
        $sec = $(if ($o.Sec -eq 'common') { $low.common } elseif ($o.Sec -eq 'flat') { $low.flat } else { $low.vr })
        $v[$o.Id] = [string]$(if ($o.Contains('New')) { $o.Low } else { $sec[$o.Key] })   # B242: a new file gets New, 'Runs on most PCs' gets Low
        Set-Dirty $o.Id
    }
    Set-Dirty 'res'
    @{ Values = $v; Res = "$($desk.W)x$($desk.H)"; Fullscreen = $true }
}
# B91: the old window's note next to the resolution box: a Window size that does not fit gets a smaller one
function Get-DeskText([string]$resText, [bool]$windowMode, $desk) {
    $t = "(desktop $($desk.W)x$($desk.H))"
    if ($windowMode -and $resText -match '^\s*(\d{3,5})\s*[xX]\s*(\d{3,5})\s*$') {
        $f = Get-FlatWindowSize ([int]$Matches[1]) ([int]$Matches[2])
        if (-not $f.Fits) { $t = "window: $($f.W)x$($f.H)" }
    }
    $t
}

# B162: the new window's note under the size: empty when the game's window gets exactly the chosen size
function Get-WindowNote([string]$resText, [bool]$borderless) {
    if ($resText -notmatch '^\s*(\d{3,5})\s*[xX]\s*(\d{3,5})\s*$') { return 'Type a size like 1920x1080.' }
    $f = Get-FlatWindowSize ([int]$Matches[1]) ([int]$Matches[2]) $borderless
    if ($f.Fits) { return '' }
    if ($borderless) { return "Too big: opens at $($f.W)x$($f.H)." }
    "With a title bar it opens at $($f.W)x$($f.H)."
}

# ------------------------------------------------------------------ Quick choice (new window). 'low' = the low-end reset (Get-LowEndValues)
$script:PresetIds = @('far', 'lightning', 'clouds', 'forest', 'smooth', 'ufo', 'shadows', 'cliff', 'texpack', 'discram', 'vrres', 'vrmsaa', 'vraniso', 'flatmsaa', 'flatscale', 'flataniso')
$script:Presets = @{
    balanced = @{ clouds = '2'; forest = '2'; far = '8000'; lightning = 'reduced'; smooth = '1'; ufo = '2'; shadows = '0'; cliff = '0'; texpack = '0'; discram = '0'; vrres = '1.0'; vrmsaa = '2'; vraniso = '4'; flatmsaa = '4'; flatscale = '1.00'; flataniso = '8' }
    best     = @{ clouds = '2'; forest = '3'; far = 'max'; lightning = 'full'; smooth = '1'; ufo = '2'; shadows = '1'; cliff = '1'; texpack = '1'; discram = '1'; vrres = '1.4'; vrmsaa = '4'; vraniso = '16'; flatmsaa = '8'; flatscale = '1.50'; flataniso = '16' }
}
# id -> value of preset 'low' | 'balanced' | 'best'; without the far land the steps that need it are held back
function Get-PresetValues([string]$name, [bool]$farOk) {
    $v = @{}
    if ($name -eq 'low') {
        $low = Get-BetaDefaults
        foreach ($o in (Get-BetaOptions)) {
            if ($script:PresetIds -notcontains $o.Id) { continue }
            $sec = $(if ($o.Sec -eq 'common') { $low.common } elseif ($o.Sec -eq 'flat') { $low.flat } else { $low.vr })
            $v[$o.Id] = [string]$(if ($o.Contains('New')) { $o.Low } else { $sec[$o.Key] })
        }
    }
    else { foreach ($k in $script:PresetIds) { $v[$k] = $script:Presets[$name][$k] } }
    if (-not $farOk) { $v.shadows = '0'; $v.cliff = '0'; $v.forest = '0' }
    $v
}
# which preset the values are ('mine' = none)
function Get-PresetName($values, [bool]$farOk) {
    foreach ($name in 'low', 'balanced', 'best') {
        $p = Get-PresetValues $name $farOk
        $same = $true
        foreach ($k in $script:PresetIds) {
            if (-not $farOk -and ($k -eq 'shadows' -or $k -eq 'cliff' -or $k -eq 'forest')) { continue }   # switched off on screen: the file's value has no effect
            if ([string]$values[$k] -ne [string]$p[$k]) { $same = $false; break }
        }
        if ($same) { return $name }
    }
    'mine'
}

# ------------------------------------------------------------------ the install route (the new window's map)
# Where a build_beta.ps1 step sits between the four stops: 0 = your disc, 1 = tools ready, 2 = game built, 3 = ready to fly
function Get-RoutePosition([string]$id) {
    $at = @{ 'iso' = 0; 'portable' = 0.1; 'extract' = 0.35; 'pnr' = 0.5; 'vulkan' = 0.65; 'openxr' = 0.75; 'numpy' = 0.85; 'setup' = 0.9
             'aot' = 1.0; 'synth' = 1.3; 'farland' = 1.4; 'smartmist' = 1.55; 'heights' = 1.55; 'farobj' = 1.6; 'build-vr' = 1.65; 'build-flat' = 1.85; 'runtime-dll' = 1.9; 'ra' = 1.95; 'stamp' = 2.0; 'plane' = 2.15; 'selftest' = 2.3 }
    if ($at.ContainsKey($id)) { [double]$at[$id] } else { -1.0 }
}

# ------------------------------------------------------------------ which window opens (new WPF window or the old WinForms one)
# A marker file is written before the new window is made and removed once it has drawn. Found again = that start failed.
# Two failed starts in a row: the old window stays until the player asks for the new one again.
function Get-UiMarker { Join-Path $BetaDir 'ui_starting.txt' }
function Save-UiState { try { Save-State $State } catch { Write-LLog "(could not save the window choice: $($_.Exception.Message))" } }
function Add-UiFailure {
    $n = 0; [void][int]::TryParse([string]$State.uifails, [ref]$n)
    $State.uifails = [string]($n + 1); Save-UiState
    Remove-Item -LiteralPath (Get-UiMarker) -Force -ErrorAction SilentlyContinue
}
# @{ Ui = 'new' | 'old'; Why; Button = '' | 'new' | 'retry' }   (Button = what the old window offers)
function Get-UiPlan([bool]$forceOld, [bool]$sta) {
    if ($forceOld) { return @{ Ui = 'old'; Why = ''; Button = '' } }
    if (-not $sta) { return @{ Ui = 'old'; Why = 'The new window cannot run here (this PowerShell is not single-threaded), so this is the old one.'; Button = '' } }
    $why = ''
    $m = Get-UiMarker
    if (Test-Path -LiteralPath $m) {
        $old = 0; [void][int]::TryParse([string](Get-Content -LiteralPath $m -TotalCount 1), [ref]$old)
        if (-not ($old -and (Get-Process -Id $old -ErrorAction SilentlyContinue | Where-Object { $_.ProcessName -eq 'powershell' }))) {
            Add-UiFailure
            $why = 'The new window did not appear the last time, so this is the old one.'
        }
    }
    $n = 0; [void][int]::TryParse([string]$State.uifails, [ref]$n)
    if ($n -ge 2) { return @{ Ui = 'old'; Why = 'The new window failed to start twice in a row, so this one stays.'; Button = 'retry' } }
    if ($why) { return @{ Ui = 'old'; Why = $why; Button = 'retry' } }
    if ($State.ui -eq 'old') { return @{ Ui = 'old'; Why = ''; Button = 'new' } }
    @{ Ui = 'new'; Why = ''; Button = '' }
}
function Set-UiStarting { New-Item -ItemType Directory -Force -Path $BetaDir | Out-Null; Set-Content -LiteralPath (Get-UiMarker) -Value $PID -Encoding ASCII }
function Set-UiShown {
    Remove-Item -LiteralPath (Get-UiMarker) -Force -ErrorAction SilentlyContinue
    if ([string]$State.uifails -ne '0') { $State.uifails = '0'; Save-UiState }
}
# the player's own choice ('new' also forgets old failures)
function Set-UiChoice([string]$ui) { $State.ui = $ui; if ($ui -eq 'new') { $State.uifails = '0' }; Save-UiState }

# ------------------------------------------------------------------ what can be done now
function Test-Installing { $null -ne $script:Child }
function Test-GameRunning { $null -ne $script:Game -and -not $script:Game.Process.HasExited }
function Get-RunningRunDir { if (Test-GameRunning) { $script:Game.Out } else { '' } }
# What the window shows and enables for play mode $mode
function Get-LauncherView([string]$mode) {
    $st = Get-InstallState $Root
    $busy = (Test-Installing) -or (Test-GameRunning)
    $any = $st.VrBuilt -or $st.FlatBuilt
    $upd = $(if ($any) { Get-PendingUpdate $Root } else { $null })
    @{
        Update           = $upd   # B163: $null, or @{ Old; New }
        BuiltText        = $(if ($upd) { "UPDATE READY: press Install. (Play starts the older $($upd.Old).)  " } else { '' }) + ("Installed:  VR {0},  flat {1},  far land {2}.   Version stamp: build\beta\version.txt" -f $(if ($st.VrBuilt) { 'yes' } else { 'no' }), $(if ($st.FlatBuilt) { 'yes' } else { 'no' }), $(if ($st.FarBuilt) { 'yes' } else { 'no (the game runs without it)' }))
        VrBuilt          = $st.VrBuilt
        FlatBuilt        = $st.FlatBuilt
        AnyBuilt         = $any
        PlayEnabled      = [bool]((($mode -eq 'vr' -and $st.VrBuilt) -or ($mode -eq 'flat' -and $st.FlatBuilt)) -and -not $busy)   # B88: no far-land gate: Play works without it
        InstallEnabled   = -not (Test-Installing)
        FarButtonVisible = [bool]($any -and -not $st.FarBuilt)   # B88: add the far land later
        FarButtonEnabled = -not (Test-Installing)
        FarLandOk        = [bool]($st.FarBuilt -or -not $any)   # B88: sun shadows, cliff faces and SMART need the far land
    }
}
# the first status line and the log line of a new window
function Get-StartupTexts {
    $v = Get-LauncherView 'flat'
    @{
        AnyBuilt = [bool]$v.AnyBuilt
        Update   = $v.Update
        Status   = $(if ($v.Update) { "Update ready: $($v.Update.New). The installed game is still $($v.Update.Old). Your saves, settings and buttons stay." } elseif ($v.AnyBuilt) { 'Ready. Choose your settings and press Play.' } else { 'First time here: choose your disc image, then press Install.' })
        Log      = $(if ($v.Update) { "update ready: installed $($v.Update.Old), this launcher $($v.Update.New); " } else { '' }) + ("window built; installed: VR {0}, flat {1}, far land {2}; settings file {3}" -f $v.VrBuilt, $v.FlatBuilt, (Get-InstallState $Root).FarBuilt, $(if (Test-Path -LiteralPath $IniFile) { 'exists' } else { 'not there yet' }))
    }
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
    $cfg = @{ OutDir = $out; Fullscreen = $fullscreen; SteamVr = ($now.steamvr -ne '0'); Ini = $IniFile; Card = $CardFile; SelfTest = $hidden; Frames = $(if ($hidden) { $frames } else { 0 }); RaAward = ([string]$State.raaward -eq '1') }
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
# The Play button: remember the choice, write the changed options, start and watch the game. Returns the status text.
function Start-LauncherPlay([string]$mode, [bool]$fullscreen, $changed) {
    if ($env:SKYO_BETA_FAIL -eq 'handler') { throw 'forced failure in the Play handler (SKYO_BETA_FAIL=handler)' }
    $State.play = $mode; $State.fullscreen = $(if ($fullscreen) { '1' } else { '0' }); Save-State $State
    $r = Start-Play $changed $mode $fullscreen $false 0
    Clear-Dirty
    $script:Game = $r
    $note = ($r.Launch.Notes -join ' ')
    "Started $mode. $note`r`nLogs: $($r.Out)"
}
# B174: right after the game ends another program can still hold its log files for a moment. A run that could not be thinned is tried again every 2 s for a minute
# (after that the next Play does it, Invoke-RunsMaintenance). SKYO_BETA_THIN_RETRY=0 = one try only, as before.
$script:ThinRetry = $null
function Test-RunThinned([string]$dir) { Test-Path -LiteralPath (Join-Path $dir 'logs_thinned.txt') }
function Start-ThinRetry([string]$dir) {
    $script:ThinRetry = $null
    if (-not (Test-BetaSwitch 'SKYO_BETA_THIN_RETRY') -or (Test-RunThinned $dir)) { return }
    if ($env:SKYO_LOG_QUIET -eq '0' -and $env:SKYO_FRAMES_LOG -eq 'full') { return }   # thinning is switched off
    $now = Get-Date
    $script:ThinRetry = @{ Dir = $dir; Since = $now; Next = $now.AddSeconds(2); Tries = 1 }
}
function Update-ThinRetry {
    $t = $script:ThinRetry
    if ($null -eq $t -or (Get-Date) -lt $t.Next) { return }
    $t.Tries++
    $notes = Invoke-RunLogCompaction $t.Dir
    $s = [int]((Get-Date) - $t.Since).TotalSeconds
    if (Test-RunThinned $t.Dir) {
        foreach ($n in $notes) { Write-LLog "log clean-up: $n" }
        Write-LLog "log clean-up: done on try $($t.Tries), $s s after the game ended"
        $script:ThinRetry = $null
    }
    elseif ($s -ge 60) {
        foreach ($n in $notes) { Write-LLog "log clean-up: $n" }
        Write-LLog "log clean-up: given up after $($t.Tries) tries; the next Play tries again"
        $script:ThinRetry = $null
    }
    else { $t.Next = (Get-Date).AddSeconds(2) }
}
# Called by the window's timer. $null while nothing ended; once after the game closed: @{ Code; Out; Status }. A crash to report: Get-PendingCrashRun.
function Update-LauncherGame {
    Update-ThinRetry
    if ($null -eq $script:Game -or -not $script:Game.Process.HasExited) { return $null }
    $code = $script:Game.Process.ExitCode
    Write-LLog "game ended: exit code $code"
    if (Invoke-CrashCheck $script:Game $code) { $script:PendingCrashRun = $script:Game.Out }   # B145
    foreach ($n in (Invoke-RunLogCompaction $script:Game.Out)) { Write-LLog "log clean-up: $n" }; foreach ($n in (Invoke-EngineLogThinning $Root)) { Write-LLog "log clean-up: $n" }   # B126: SKYO_FRAMES_LOG / SKYO_LOG_QUIET
    Start-ThinRetry $script:Game.Out
    $r = @{ Code = $code; Out = $script:Game.Out; Status = "The game closed (exit code $code). Logs: $($script:Game.Out)" }
    $unsent = Read-RaUnsent $Root   # B166: unlocks the game could not send before it closed
    $script:RaUnsentNote = ''
    if ($unsent) {
        $script:RaUnsentNote = "$unsent achievement unlock(s) could not be sent to RetroAchievements before the game closed. They are not kept: earn them again in a later session."
        Write-LLog "achievements: $unsent unlock(s) were not sent"
        $r.Status = "$($script:RaUnsentNote)`r`n$($r.Status)"
    }
    $script:Game = $null
    $r
}
# B166: the count the game left in ra\unsent.txt (a number only); read once
function Read-RaUnsent([string]$root) {
    $f = Join-Path $root 'ra\unsent.txt'
    if (-not (Test-Path -LiteralPath $f)) { return 0 }
    $n = 0
    [void][int]::TryParse(([string](Get-Content -LiteralPath $f -TotalCount 1)).Trim(), [ref]$n)
    Remove-Item -LiteralPath $f -Force -ErrorAction SilentlyContinue
    $n
}
# Called once when the game has closed ($game = what Start-Play returned): $true = offer a bug report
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
function Get-PendingCrashRun { $d = $script:PendingCrashRun; $script:PendingCrashRun = ''; $d }

# ------------------------------------------------------------------ install
# the disc image check: @{ Ok; Message }; a good path is remembered
function Invoke-IsoCheck([string]$path) {
    $p = $path.Trim('"', ' ')
    $t = Test-IsoImage $p
    Write-LLog ("disc image check: " + $(if ($t.Ok) { 'OK' } else { 'REJECTED: ' + $t.Message }))
    if ($t.Ok) { $State.iso = $p; Save-State $State }
    @{ Ok = $t.Ok; Message = $t.Message }
}
# true = the text in the disc box was typed and not checked yet
function Test-IsoNeedsCheck([string]$text) { $text.Trim() -ne '' -and $text.Trim('"', ' ') -ne $State.iso }

# B88: the arguments of build_beta.ps1 for the Install button (and -NoGui -Action Install)
function Get-InstallArgs([string]$iso, [string]$build, [bool]$far, [bool]$rmTools, [bool]$forApp) {
    $a = "-NoProfile -ExecutionPolicy Bypass -File `"$PSScriptRoot\build_beta.ps1`" -Root `"$Root`" -Iso `"$iso`" -Build $build"
    if ($forApp) { $a += ' -ForApp' }
    if (-not $far) { $a += ' -NoFarLand' }
    if ($rmTools) { $a += ' -RemoveTools' }
    $a
}

function Get-Latest-Version { (Get-VersionInfo $Root).Describe }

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

# A file NO_INSTALL.txt in the install folder: nothing is built there, its first line says why (for a test copy whose game folders are links).
function Get-InstallBlock {
    $f = Join-Path $Root 'NO_INSTALL.txt'
    if (-not (Test-Path -LiteralPath $f)) { return '' }
    $why = [string](Get-Content -LiteralPath $f -TotalCount 1)
    if (-not $why) { $why = 'Installing is switched off in this folder (NO_INSTALL.txt).' }
    $why
}
# Starts the install of $build (vr|flat|both) from the checked disc ($State.iso). Returns the status text.
function Start-LauncherInstall([string]$build, [bool]$far, [bool]$rmTools) {
    $block = Get-InstallBlock
    if ($block) { return $block }
    $State.build = $build; $State.far = $(if ($far) { '1' } else { '0' }); $State.rmtools = $(if ($rmTools) { '1' } else { '0' }); Save-State $State
    $ps = "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe"
    $args_ = Get-InstallArgs $State.iso $build $far $rmTools $true
    Write-LLog "install started: build $build, far land $far, remove tools $rmTools"
    $script:Child = Start-Child $ps $args_
    'Installing. You can leave this window open and do something else; it takes a while the first time.'
}
# Called by the window's timer while installing. $onEvent gets one hashtable per event, in order:
#   @{ Type='progress'; Value; Max; Id }   @{ Type='steptext'; Text }   @{ Type='line'; Text }   @{ Type='linesdone' }
#   @{ Type='end'; Code; Ok; StepText; Status }   (Ok: fill the bar and go to the play page)
function Update-LauncherInstall([scriptblock]$onEvent) {
    if ($null -eq $script:Child) { return }
    $lines = Read-ChildOutput $script:Child
    foreach ($l in $lines) {
        if ($l -match '^@beta step (\d+) (\d+) (\S+)') {
            $max = [int]$Matches[2]
            & $onEvent @{ Type = 'progress'; Value = [Math]::Min([int]$Matches[1] - 1, $max); Max = $max; Id = $Matches[3] }
            continue
        }
        if ($l -match '^@') { continue }
        if ($l -match '^\[BETA (\d+)/(\d+)\] (.*)$') { & $onEvent @{ Type = 'steptext'; Text = "Step $($Matches[1]) of $($Matches[2]): $($Matches[3])" } }
        & $onEvent @{ Type = 'line'; Text = (Hide-Private $l) }
    }
    & $onEvent @{ Type = 'linesdone' }
    if ($script:Child.Process.HasExited) {
        Start-Sleep -Milliseconds 300
        $rest = Read-ChildOutput $script:Child
        foreach ($l in $rest) { if ($l -notmatch '^@') { & $onEvent @{ Type = 'line'; Text = (Hide-Private $l) } } }
        $code = $script:Child.Process.ExitCode
        Stop-Child $script:Child; $script:Child = $null
        Write-LLog "install ended with exit code $code"
        $e = @{ Type = 'end'; Code = $code; Ok = ($code -eq 0) }
        if ($code -eq 0) { $e.StepText = 'Done.'; $e.Status = 'Installed. Choose your settings (tab 2) and press Play.' }
        elseif ($code -eq 2) { $e.StepText = 'The disc image was not accepted (see the box above).'; $e.Status = 'The disc image was not accepted.' }
        else { $e.StepText = 'Stopped with an error (see the box above).'; $e.Status = "The install stopped with an error. Nothing is lost: press Install to continue. If it happens again, press 'Copy log' or 'Make bug report'." }
        & $onEvent $e
    }
}
# The Cancel button. Returns the status text.
function Stop-LauncherInstall {
    Stop-Child $script:Child; $script:Child = $null
    Write-LLog 'install cancelled by the user'
    'Stopped. Press Install again to continue where it stopped.'
}

# ------------------------------------------------------------------ bug report and diagnostics
# Makes the zip from $opt (New-BugReport's options): @{ Zip; Private; NoIssue; Status; StatusIssue }
function New-LauncherReport($opt) {
    $z = New-BugReport $Root '' $opt
    Write-LLog "bug report made: $z"
    $priv = $null; if ($opt.ContainsKey('PrivateResult')) { $priv = $opt.PrivateResult }   # B147
    $privLine = ''
    if ($priv) {
        $privLine = $(if ($priv.Zip) { "`r`nPRIVATE zip (do not attach it): $($priv.Zip)" } else { "`r`nThe private zip was not made: $($priv.Error)" })
        Write-LLog $(if ($priv.Zip) { "private quick save zip made: $($priv.Zip)" } else { "private quick save zip NOT made: $($priv.Error)" })
    }
    @{ Zip = $z; Private = $priv; NoIssue = -not (Test-BetaSwitch 'SKYO_BETA_REPORT_ISSUE')
       Status = "Bug report saved (nothing was sent): $z`r`nPlease send this file to the tester contact.$privLine"
       StatusIssue = "Bug report saved (nothing was sent): $z$privLine" }
}
# the GitHub issue link for a report made by New-LauncherReport ($mode = the play mode chosen in the window)
function Get-LauncherIssueUrl($report, $opt, [string]$mode) {
    $desc = @{}; if ($opt.ContainsKey('Description')) { $desc = $opt.Description }
    if ($desc.ContainsKey('Mode')) { $mode = $desc.Mode }
    $i = @{ Happened = [string]$desc['Happened']; Expected = [string]$desc['Expected']; Often = [string]$desc['Often']; Mode = $mode
        Version = (Get-Latest-Version); Gpu = (Get-GpuText); ZipName = [IO.Path]::GetFileName($report.Zip) }
    $priv = $report.Private
    if (Test-BetaSwitch 'SKYO_BETA_REPORT_PRIVATE') { $i.Private = $(if ($priv -and $priv.Zip) { "yes, available on request ($([IO.Path]::GetFileName($priv.Zip)))" } else { 'no' }) }
    New-BetaIssueUrl $i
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
