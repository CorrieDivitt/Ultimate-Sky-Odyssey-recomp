# Sky Odyssey beta launcher: the Controls tab of the new window (page in launcher_window.xaml). Dot-sourced by launcher_wpf.ps1; only functions and tables here.
# The launcher does not read controllers itself: it runs the installed game as "ps2run --input-listen" (no window, sound, disc or card) while the tab is open.
# That program finds the devices, captures presses and writes saves\skyo_gamepad.ini, skyo_hotas.ini and keys.ini with the game's own code.
# SKYO_BETA_CONTROLS=0: no tab, the Play page as before. Plain ASCII.

function Test-WCtlOn { $env:SKYO_BETA_CONTROLS -ne '0' }

# PC keyboard scan codes (position on the keyboard, whatever is printed on it) -> SDL scancode numbers, as keys.ini names keys
$script:WScan = @{
    0x01 = 41; 0x02 = 30; 0x03 = 31; 0x04 = 32; 0x05 = 33; 0x06 = 34; 0x07 = 35; 0x08 = 36; 0x09 = 37; 0x0A = 38; 0x0B = 39; 0x0C = 45; 0x0D = 46; 0x0E = 42; 0x0F = 43
    0x10 = 20; 0x11 = 26; 0x12 = 8; 0x13 = 21; 0x14 = 23; 0x15 = 28; 0x16 = 24; 0x17 = 12; 0x18 = 18; 0x19 = 19; 0x1A = 47; 0x1B = 48; 0x1C = 40; 0x1D = 224
    0x1E = 4; 0x1F = 22; 0x20 = 7; 0x21 = 9; 0x22 = 10; 0x23 = 11; 0x24 = 13; 0x25 = 14; 0x26 = 15; 0x27 = 51; 0x28 = 52; 0x29 = 53; 0x2A = 225; 0x2B = 49
    0x2C = 29; 0x2D = 27; 0x2E = 6; 0x2F = 25; 0x30 = 5; 0x31 = 17; 0x32 = 16; 0x33 = 54; 0x34 = 55; 0x35 = 56; 0x36 = 229; 0x37 = 85; 0x38 = 226; 0x39 = 44; 0x3A = 57
    0x3B = 58; 0x3C = 59; 0x3D = 60; 0x3E = 61; 0x3F = 62; 0x40 = 63; 0x41 = 64; 0x42 = 65; 0x43 = 66; 0x44 = 67; 0x45 = 72; 0x46 = 71
    0x47 = 95; 0x48 = 96; 0x49 = 97; 0x4A = 86; 0x4B = 92; 0x4C = 93; 0x4D = 94; 0x4E = 87; 0x4F = 89; 0x50 = 90; 0x51 = 91; 0x52 = 98; 0x53 = 99
    0x56 = 100; 0x57 = 68; 0x58 = 69; 0x64 = 104; 0x65 = 105; 0x66 = 106; 0x67 = 107; 0x68 = 108; 0x69 = 109; 0x6A = 110; 0x6B = 111; 0x6C = 112; 0x6D = 113; 0x6E = 114; 0x73 = 135; 0x76 = 115; 0x7D = 137
}
$script:WScanExt = @{   # keys Windows marks "extended"
    0x1C = 88; 0x1D = 228; 0x35 = 84; 0x36 = 229; 0x37 = 70; 0x38 = 230; 0x45 = 83; 0x47 = 74; 0x48 = 82; 0x49 = 75; 0x4B = 80; 0x4D = 79; 0x4F = 77; 0x50 = 81; 0x51 = 78; 0x52 = 73; 0x53 = 76
    0x5B = 227; 0x5C = 231; 0x5D = 101
}
function Convert-WScanCode([int]$scan, [bool]$extended) {
    $t = $(if ($extended) { $script:WScanExt } else { $script:WScan })
    if ($t.ContainsKey($scan)) { [int]$t[$scan] } else { 0 }
}
# keys the game or the port already answer to: allowed, with a note
$script:WKeyWarn = @{
    60 = 'F3 also locks the horizon in VR'; 61 = 'F4 also locks the pitch in VR'; 63 = 'F6 also changes smooth motion'; 64 = 'F7 also hides cockpit parts in VR'
    67 = 'F10 also switches the texture pack'; 69 = 'F12 also switches the landing guide'; 74 = 'Home also changes the picture or sea'; 77 = 'End also changes the picture or sea'
    75 = 'Page Up also changes the clock'; 78 = 'Page Down also changes the clock'; 73 = 'Insert also changes the clock'; 76 = 'Delete also changes the clock'
    84 = 'Numpad / also works the speedrun timer'; 85 = 'Numpad * also works the speedrun timer'
}
$script:WPs2Words = 'SQUARE|CROSS|CIRCLE|TRIANGLE|SELECT|START|L1\+R1|L1|R1|L2|R2'
$script:WActNames = @{
    pad = @{ modifier = 'Zoom (hold)'; new_picture = 'Birds, rain and new sea'; quick_load = 'Quick load (hold)' }
    hotas = @{ modifier = 'Zoom (hold)'; new_picture = 'Birds, rain and new sea'; quick_load = 'Quick load (hold)' }
    key = @{ square = 'Increase throttle'; cross = 'Lower throttle / confirm'; triangle = 'Landing gear / back'; circle = 'Action button'; l1 = 'Rudder left'; r1 = 'Rudder right'
             l2 = 'Radar on / off'; r2 = 'Instruments on / off'; select = 'Change camera'; start = 'Pause menu'; l3 = 'Zoom (hold)'; r3 = 'Reset the view'
             left_up = 'Stick up'; left_down = 'Stick down'; left_left = 'Stick left'; left_right = 'Stick right'
             right_up = 'Camera up'; right_down = 'Camera down'; right_left = 'Camera left'; right_right = 'Camera right'
             dpad_up = 'Up'; dpad_down = 'Down'; dpad_left = 'Left'; dpad_right = 'Right'; roll = 'Both sticks sideways (hold)'; rage = 'Zoom and reset together' }
}
$script:WKeyOrder = @('left_up', 'left_down', 'left_left', 'left_right', 'square', 'cross', 'l1', 'r1', 'triangle', 'circle', 'select', 'start', 'l2', 'r2',
    'right_up', 'right_down', 'right_left', 'right_right', 'dpad_up', 'dpad_down', 'dpad_left', 'dpad_right', 'l3', 'r3', 'roll', 'rage')
$script:WRoleNames = @{ roll = 'Roll'; pitch = 'Pitch'; throttle = 'Throttle'; rudder = 'Rudder'; camera_x = 'Camera sideways'; camera_y = 'Camera up/down' }
$script:WPadShort = @{ a = 'A'; b = 'B'; x = 'X'; y = 'Y'; back = 'Back'; guide = 'Guide'; start = 'Start'; ls = 'Left stick'; rs = 'Right stick'; lb = 'LB'; rb = 'RB'
    dup = 'D-pad up'; ddown = 'D-pad down'; dleft = 'D-pad left'; dright = 'D-pad right'; misc = 'Share'; p1 = 'Paddle 1'; p2 = 'Paddle 2'; p3 = 'Paddle 3'; p4 = 'Paddle 4'
    touchpad = 'Touchpad'; lt = 'LT'; rt = 'RT'; none = 'None' }

# ------------------------------------------------------------------ words
function Get-WPadText([string]$mask) { (@($mask -split '\+' | ForEach-Object { if ($script:WPadShort.ContainsKey($_)) { $script:WPadShort[$_] } else { $_ } }) -join ' + ') }
function Get-WHotText([string]$t) {
    if ($t -eq 'NONE' -or $t -eq '') { return 'None' }
    $t = $t -creplace 'BTN (\d+)', 'Button $1' -creplace 'AXIS (\d+)', 'Axis $1' -creplace 'HAT(\d*) UP', 'Hat$1 up' -creplace 'HAT(\d*) DOWN', 'Hat$1 down'
    $t -creplace 'HAT(\d*) LEFT', 'Hat$1 left' -creplace 'HAT(\d*) RIGHT', 'Hat$1 right'
}
function Get-WActName([string]$kind, [string]$key) {
    if ($kind -eq 'axis') { if ($script:WRoleNames.ContainsKey($key)) { return $script:WRoleNames[$key] }; return $key }
    if ($script:WActNames[$kind].ContainsKey($key)) { return $script:WActNames[$kind][$key] }
    $label = $key
    foreach ($a in $script:WCtl.Acts[$kind]) { if ($a.Key -eq $key) { $label = $a.Label; break } }
    $s = ($label -replace "^MENUS: ", '' -replace " \((?:$($script:WPs2Words))\)$", '').ToLowerInvariant()
    $s = $s.Substring(0, 1).ToUpperInvariant() + $s.Substring(1)
    $s -replace 'D-pad', 'D-pad' -replace '\bvr\b', 'VR'
}
function Get-WBinding($st, [string]$kind, [string]$key) {
    if ($null -eq $st) { return '' }
    switch ($kind) {
        'pad' { if ($st.pad.ContainsKey($key)) { return Get-WPadText $st.pad[$key][0] } }
        'hotas' { if ($st.hotas.ContainsKey($key)) { return Get-WHotText $st.hotas[$key] } }
        'key' { if ($st.key.ContainsKey($key)) { $t = $st.key[$key][1]; if ($t -eq 'none') { return 'None' }; return $t } }
        'axis' { if ($st.axis.ContainsKey($key)) { $a = $st.axis[$key]; if ([int]$a[1] -le 0) { return 'None' }
                    return $(if ($script:WCtl.JoyCount -gt 1 -and [int]$a[0] -gt 0) { "D$($a[0]) axis $($a[1])" } else { "Axis $($a[1])" }) } }
    }
    ''
}

# the words ON a button: short and whole ("Hat up", "D2: 2", "LS + Left", "Space +2"); the tooltip has the full text
function Get-WShortHot([string]$full, [int]$devices) {
    if ($full -eq 'None' -or $full -eq '') { return $full }
    $items = @($full -split ', ')
    $dev = ''
    $parts = @(foreach ($p in ($items[0] -split ' \+ ')) {
        if ($p -match '^D(\d+) (.+)$') { if ($devices -gt 1) { $dev = "D$($Matches[1]): " }; $p = $Matches[2] }
        $p -creplace '^Button (\d+)$', '$1' })
    $t = $dev + ($parts -join ' + ')
    if ($items.Count -gt 1) { $t += " +$($items.Count - 1)" }
    $t
}
function Get-WShortPad([string]$full) {
    if ($full -notlike '* + *') { return $full }
    $short = @{ 'Left stick' = 'LS'; 'Right stick' = 'RS'; 'D-pad up' = 'Up'; 'D-pad down' = 'Down'; 'D-pad left' = 'Left'; 'D-pad right' = 'Right' }
    (@($full -split ' \+ ' | ForEach-Object { if ($short.ContainsKey($_)) { $short[$_] } else { $_ } }) -join ' + ')
}
function Get-WShortKey([string]$full) {
    $items = @($full -split ', ')
    if ($items.Count -gt 1) { "$($items[0]) +$($items.Count - 1)" } else { $full }
}

# ------------------------------------------------------------------ the listener program
function Get-WCtlExe {
    $st = Get-InstallState $Root
    $mode = Get-WMode
    if ($mode -eq 'vr' -and -not $st.VrBuilt) { $mode = 'flat' }
    if ($mode -eq 'flat' -and -not $st.FlatBuilt) { $mode = 'vr' }
    if (($mode -eq 'vr' -and -not $st.VrBuilt) -or ($mode -eq 'flat' -and -not $st.FlatBuilt)) { return $null }
    @{ Mode = $mode; Exe = $(if ($mode -eq 'vr') { $st.VrExe } else { $st.FlatExe }); Game = $(if ($mode -eq 'vr') { $Beta.VrGame } else { $Beta.FlatGame }); Pnr = $st.Pnr }
}
function Get-WExeStamp([string]$exe) { try { "$exe|$((Get-Item -LiteralPath $exe).LastWriteTimeUtc.Ticks)" } catch { $exe } }
function New-WHelper($x, [string]$arguments) {
    $psi = New-Object Diagnostics.ProcessStartInfo
    $psi.FileName = $x.Exe; $psi.Arguments = $arguments; $psi.WorkingDirectory = $x.Pnr
    $psi.UseShellExecute = $false; $psi.CreateNoWindow = $true
    $psi.RedirectStandardInput = $true; $psi.RedirectStandardOutput = $true; $psi.RedirectStandardError = $true
    $psi.StandardOutputEncoding = [Text.Encoding]::UTF8
    # like the game: a stray variable of this process does not reach it (the two PS2_ ones are for tests: virtual controllers only)
    foreach ($k in @($psi.EnvironmentVariables.Keys)) { if ($k -match '^(SKYO_|PS2_|XR_RUNTIME)' -and $k -notmatch '^(PS2_REAL_PADS|PS2_PAD_SCRIPT)$') { $psi.EnvironmentVariables.Remove($k) } }
    $psi.EnvironmentVariables['SKYO_SETTINGS_FILE'] = $IniFile
    $psi.EnvironmentVariables['SKYO_LANDING_GUIDE'] = '0'
    $p = New-Object Diagnostics.Process
    $p.StartInfo = $psi
    [void]$p.Start()
    $p
}
function Stop-WHelper($p) {
    if ($null -eq $p) { return }
    try { $p.StandardInput.Close() } catch { }   # the end of its input ends it
    try { if (-not $p.WaitForExit(700)) { $p.Kill(); [void]$p.WaitForExit(2000) } } catch { }
}
function Start-WListener {
    $x = Get-WCtlExe
    if (-not $x) { return }
    $c = $script:WCtl
    $c.Ready = $false; $c.Header = $false; $c.St = $null; $c.NewSt = $null; $c.Cap = $null; $c.Before = $null; $c.Asked = $null; $c.Warn = @(); $c.PendKey = $null
    $c.Devs = @(); $c.Ports = @(); $c.JoyCount = 0; $c.Msg = ''
    $c.Exe = $x
    try {
        $c.Proc = New-WHelper $x ('--input-listen --saves "{0}" --game-dir games/{1}' -f (Join-Path $Root 'saves'), $x.Game)
        $c.Err = $c.Proc.StandardError.ReadToEndAsync()
        $c.Task = $c.Proc.StandardOutput.ReadLineAsync()
        $c.Since = [DateTime]::UtcNow
        $c.Timer.Start()
        Write-LLog "controls: reading started ($($x.Mode))"
    }
    catch {
        Write-LLog "controls: could not start: $($_.Exception.Message)"
        $c.Proc = $null
        Add-WListenerFail
    }
}
function Stop-WListener {
    if ($null -eq $script:WCtl) { return }
    $c = $script:WCtl
    $c.Cap = $null; $c.Asked = $null; $c.PendKey = $null
    if ($c.List) { $l = $c.List; $c.List = $null; Stop-WHelper $l.Proc }   # a listing still running (a program that hangs must not stay behind)
    if ($null -eq $c.Proc) { return }
    $p = $c.Proc; $c.Proc = $null; $c.Task = $null; $c.Ready = $false
    $c.Timer.Stop()
    Stop-WHelper $p
    Write-LLog 'controls: reading stopped'
}
function Add-WListenerFail {
    $c = $script:WCtl
    $now = [DateTime]::UtcNow
    $c.Fails = @(@($c.Fails | Where-Object { ($now - $_).TotalSeconds -lt 60 }) + $now)
    if ($c.Fails.Count -ge 3) { $c.Broken = $true }
}
# the program ended or stopped answering while the tab wants it
function Restart-WListener([string]$why) {
    $c = $script:WCtl
    $p = $c.Proc; $c.Proc = $null; $c.Task = $null; $c.Ready = $false; $c.Cap = $null; $c.Asked = $null
    $c.Timer.Stop()
    $code = $null
    if ($p) { try { if (-not $p.WaitForExit(500)) { $p.Kill(); [void]$p.WaitForExit(2000) }; $code = $p.ExitCode } catch { } }
    $tail = ''
    try { if ($c.Err -and $c.Err.Wait(500)) { $t = [string]$c.Err.Result; $tail = $t.Substring([Math]::Max(0, $t.Length - 600)) } } catch { }
    Write-LLog "controls: reader $why (exit code $code). Last output: $($tail -replace '\s+', ' ')"
    if (-not $c.Header -and $code -eq 2) { $c.OldExe = Get-WExeStamp $c.Exe.Exe }   # an exe from before the listen mode prints its usage and ends
    else { Add-WListenerFail; $c.Again = 'The controller reader stopped and was started again.' }
    Update-WCtl
}
function Send-WCtl([string]$line) {
    $c = $script:WCtl
    if ($null -eq $c.Proc) { return $false }
    try {
        $b = [Text.Encoding]::UTF8.GetBytes($line + "`n")   # written to the stream itself: a text writer may put a byte-order mark first
        $c.Proc.StandardInput.BaseStream.Write($b, 0, $b.Length); $c.Proc.StandardInput.BaseStream.Flush()
        $true
    }
    catch { Restart-WListener 'did not take a command'; $false }
}
# one command that answers with "done": remembered so that a silent program is noticed
function Send-WCommand([string]$line) {
    if ($null -eq $script:WCtl.Before) { $script:WCtl.Before = $script:WCtl.St }
    if (Send-WCtl $line) { $script:WCtl.Asked = [DateTime]::UtcNow }
}

# the timer (50 ms, only while the program runs): every line that has arrived, then the time-outs
function Invoke-WCtlPump {
    $c = $script:WCtl
    $n = 0
    while ($c.Proc -and $c.Task -and $c.Task.IsCompleted -and $n -lt 1000) {
        $n++
        $line = $null
        try { $line = $c.Task.Result } catch { }
        if ($null -eq $line) { Restart-WListener 'stopped'; return }
        Receive-WLine ($line -split "`t")
        if ($c.Proc) { $c.Task = $c.Proc.StandardOutput.ReadLineAsync() }
    }
    if (-not $c.Proc) { return }
    $now = [DateTime]::UtcNow
    if ($c.PendKey -and ($now - $c.PendKey.At).TotalMilliseconds -ge 60) { $k = $c.PendKey.Code; $c.PendKey = $null; Complete-WKey $k }
    if (-not $c.Ready -and ($now - $c.Since).TotalSeconds -gt 12) { Restart-WListener 'did not start in time'; return }
    if ($c.Cap) {
        $limit = $(if ($c.Cap.Kind -eq 'key') { 8 } else { 15 })
        if (($now - $c.Cap.At).TotalSeconds -gt $limit) {
            if ($c.Cap.Kind -eq 'key') { $c.Cap = $null; Set-WCtlMsg 'Nothing was pressed. Nothing changed.'; Update-WCtlRows $false } else { Restart-WListener 'did not answer'; return }
        }
    }
    if ($c.Asked -and ($now - $c.Asked).TotalSeconds -gt 8) { Restart-WListener 'did not answer'; return }
    # a slider that has come to rest
    foreach ($k in @($c.Slide.Keys)) {
        if (($now - $c.Slide[$k].At).TotalMilliseconds -lt 250 -or [Windows.Input.Mouse]::LeftButton -eq 'Pressed') { continue }
        Send-WSlide $k
    }
}
function Send-WSlide([string]$k) {
    $c = $script:WCtl
    $s = $c.Slide[$k]; $v = $s.Value; $c.Slide.Remove($k)
    $inv = [Globalization.CultureInfo]::InvariantCulture
    switch ($k) {
        'slDead' { Send-WCommand ('stick dead {0}' -f [int]$v) }
        'slSpeed' { Send-WCommand ('mouse speed ' + ([Math]::Round($v, 1)).ToString($inv)) }
        'slMsDead' { Send-WCommand ('mouse deadzone {0}' -f [int]$v) }
        'slAxisDz' { Send-WCommand ('axis dz {0} {1}' -f $s.Axis, [int]$v) }
    }
}

# one line from the program (fields split at tabs)
function Receive-WLine([string[]]$f) {
    $c = $script:WCtl
    switch ($f[0]) {
        'skyo-listen' { $c.Header = $true; $c.Flat = ($f[2] -eq 'flat'); $c.Acts = @{ pad = @(); hotas = @(); key = @() }; $c.Roles = @() }
        'act' { $c.Acts[$f[1]] += , @{ Key = $f[2]; Group = [int]$f[3]; Only = [int]$f[4]; Label = $f[5] } }
        'role' { $c.Roles += $f[1] }
        'warn' { $c.Warn += $f[1] }
        'devs' {
            if ($f[1] -eq 'begin') { $c.NewDevs = @(); $c.NewPorts = @() }
            else {
                $c.Devs = @($c.NewDevs); $c.Ports = @($c.NewPorts)
                $c.JoyCount = @($c.Devs | Where-Object { $_.Used }).Count
                $c.Names = @{ pad = @($c.Devs | Where-Object { $_.Kind -eq 'gamepad' } | ForEach-Object { $_.Name }); hot = @($c.Devs | Where-Object { $_.Used } | ForEach-Object { $_.Name }) }
                Update-WCtlCards; Update-WCtlDevices; Update-WDevLines
                if ($c.Ready) { Update-WCtlRows $false; Update-WCtlSide }
            }
        }
        'dev' { $c.NewDevs += , @{ N = [int]$f[1]; Id = $f[2]; Kind = $f[3]; Used = ($f[4] -eq '1'); Name = $f[8] } }
        'port' { $c.NewPorts += , $f[2] }
        'state' {
            if ($f[1] -eq 'begin') { $c.NewSt = @{ pad = @{}; hotas = @{}; key = @{}; axis = @{}; sticks = @('0', '0', '0', '0'); throttle = 'full'; mouse = @('off', '1', 'off', '0') } }
            elseif ($c.NewSt) { $c.St = $c.NewSt; $c.NewSt = $null; if ($c.Ready) { Update-WCtlRows $false; Update-WCtlSide } }
        }
        'pad' { if ($c.NewSt) { $c.NewSt.pad[$f[1]] = @($f[2], $f[3]) } }
        'hotas' { if ($c.NewSt) { $c.NewSt.hotas[$f[1]] = $f[2] } }
        'key' { if ($c.NewSt) { $c.NewSt.key[$f[1]] = @($f[2], $f[3]) } }
        'axis' { if ($c.NewSt) { $c.NewSt.axis[$f[1]] = @($f[2], $f[3], $f[4], $f[5]) } }
        'sticks' { if ($c.NewSt) { $c.NewSt.sticks = @($f[1], $f[2], $f[3], $f[4]) } }
        'throttle' { if ($c.NewSt) { $c.NewSt.throttle = $f[1] } }
        'mouse' { if ($c.NewSt) { $c.NewSt.mouse = @($f[1], $f[2], $f[3], $f[4]) } }
        'ready' {
            $c.Ready = $true
            $damaged = @($c.Warn | Select-Object -Unique | ForEach-Object { @{ pad = 'skyo_gamepad.ini'; hotas = 'skyo_hotas.ini'; keys = 'keys.ini' }[$_] })
            if ($damaged.Count) { $c.Msg = "Part of $($damaged -join ', ') could not be read: the default settings are used for it." }
            elseif ($c.Again) { $c.Msg = $c.Again }
            $c.Again = ''
            Initialize-WAxisRows
            Update-WCtlTab
        }
        'waiting' { }
        'padst' { Update-WPadArt $f[1] }
        'stick' { Update-WPadSticks $f }
        'roles' { Update-WAxisBars $f }
        'result' { Complete-WCapture $f }
        'done' { Complete-WCommand $f }
        'error' { Write-LLog ('controls: the reader refused: ' + ($f -join ' ')); $c.Asked = $null; $c.Cap = $null; $c.Before = $null; if ($c.Ready) { Update-WCtlRows $false; Update-WCtlHint } }
    }
}

# ------------------------------------------------------------------ results, in plain words
function Get-WSwapText([string]$kind, $before, $after, [string]$target) {
    $out = @()
    foreach ($a in $script:WCtl.Acts[$kind]) {
        if ($a.Key -eq $target) { continue }
        $o = Get-WBinding $before $kind $a.Key; $n = Get-WBinding $after $kind $a.Key
        if ($o -ne $n) { $out += $(if ($n -eq 'None') { "$(Get-WActName $kind $a.Key) has none now" } else { "$(Get-WActName $kind $a.Key) is now $n" }) }
    }
    if ($out.Count -gt 3) { $out = @($out[0..2]) + "$($out.Count - 3) more changed" }
    $out -join '; '
}
function Set-WCtlMsg([string]$m) { $script:WCtl.Msg = $m; Update-WCtlHint }
function Complete-WCapture([string[]]$f) {
    $c = $script:WCtl
    $kind = $f[1]; $key = $f[2]; $code = $f[3]
    $name = Get-WActName $kind $key
    $m = switch ($code) {
        'timeout' { 'Nothing was pressed. Nothing changed.' }
        'cancel' { 'Cancelled. Nothing changed.' }
        'refused' { $(if ($kind -eq 'pad') { 'Not changed: Change camera and Pause menu must keep a button that every gamepad has.' } else { 'Not changed: that does not work for this action.' }) }
        default {
            $new = Get-WBinding $c.St $kind $key
            $s = $(if ($kind -eq 'axis') { "$name is now $new. Check Invert with the bar." } else { "$name is now $new." })
            if ($code -eq 'swapped') { $w = Get-WSwapText $kind $c.Before $c.St $key; if ($w) { $s += " Swapped: $w." } }
            $s
        }
    }
    $c.Cap = $null; $c.Before = $null
    Update-WCtlRows $false; Update-WCtlSide
    Set-WCtlMsg $m
}
function Complete-WCommand([string[]]$f) {
    $c = $script:WCtl
    $c.Asked = $null
    $op = $f[1]; $kind = $f[2]; $key = $f[3]; $code = $f[4]; $detail = $(if ($f.Count -gt 5) { $f[5] } else { '' })
    $m = ''
    if ($code -eq 'error') { $m = 'The file could not be written. Is it open in another program, or the folder read-only?' }
    elseif ($op -eq 'key') {
        if ($code -eq 'refused') { $m = $detail }
        else {
            $m = "$(Get-WActName 'key' $key): $(Get-WBinding $c.St 'key' $key)."
            if ($code -eq 'swapped') { $w = Get-WSwapText 'key' $c.Before $c.St $key; if ($w) { $m += " Swapped: $w." } }
            if ($kind -eq 'assign' -and $c.LastKey -and $script:WKeyWarn.ContainsKey($c.LastKey)) { $m += " Note: $($script:WKeyWarn[$c.LastKey]), so it does both." }
        }
    }
    elseif ($op -eq 'clear') { $m = $(if ($code -eq 'refused') { 'Not cleared: Change camera and Pause menu must keep a button.' } else { "$(Get-WActName $kind $key) cleared." }) }
    elseif ($op -eq 'reset') { $m = 'Defaults restored.' }
    $c.Before = $null
    Update-WCtlRows $false; Update-WCtlSide
    Set-WCtlMsg $m
}

# ------------------------------------------------------------------ capture
function Get-WKind { @{ Pad = 'pad'; Hot = 'hotas'; Key = 'key' }[$script:WCtl.Dev] }
function Start-WCapture([string]$kind, [string]$key) {
    $c = $script:WCtl
    if (-not $c.Ready) { return }
    if ($c.Cap -and $c.Cap.Kind -ne 'key') { return }   # one press at a time: Cancel first
    if ($kind -eq 'axis') { Select-WAxis $key }
    $c.Cap = @{ Kind = $kind; Key = $key; At = [DateTime]::UtcNow }
    $c.Before = $c.St; $c.Msg = ''; $c.PendKey = $null
    if ($kind -ne 'key') { if (-not (Send-WCtl "capture $kind $key")) { return } }
    Update-WCtlRows $false; Update-WCtlSide; Update-WCtlHint
}
function Stop-WCapture {
    $c = $script:WCtl
    if (-not $c.Cap) { return }
    if ($c.Cap.Kind -eq 'key') { $c.Cap = $null; $c.PendKey = $null; $c.Before = $null; Update-WCtlRows $false; Set-WCtlMsg 'Cancelled. Nothing changed.' }
    else { [void](Send-WCtl 'cancel') }
}
# a key or mouse button for the keyboard page ($code: SDL scancode, 1000..1004 mouse, 1010/1011 wheel)
function Complete-WKey([int]$code) {
    $c = $script:WCtl
    if (-not $c.Cap -or $c.Cap.Kind -ne 'key') { return }
    if ($code -eq 41 -and $c.Cap.Key -ne 'start') { Stop-WCapture; return }   # Esc cancels, as in the game's own page; for Pause menu it is the key itself
    if ($code -eq 227 -or $code -eq 231) { Set-WCtlMsg 'The Windows key belongs to Windows. Press another key.'; return }
    $key = $c.Cap.Key
    $c.Cap = $null; $c.LastKey = $code
    Send-WCommand "key assign $key $code"
}
# WM_KEYDOWN / WM_SYSKEYDOWN of this window while a key is wanted
function Receive-WKeyMessage([long]$lParam) {
    $c = $script:WCtl
    if (-not $c.Cap -or $c.Cap.Kind -ne 'key') { return $false }
    if (($lParam -shr 30) -band 1) { return $true }   # auto-repeat
    $code = Convert-WScanCode ([int](($lParam -shr 16) -band 0xFF)) ([bool](($lParam -shr 24) -band 1))
    if ($code -eq 0) { Set-WCtlMsg 'That key cannot be used. Press another.'; return $true }
    if ($code -eq 224) { $c.PendKey = @{ Code = 224; At = [DateTime]::UtcNow }; return $true }   # AltGr sends Left Ctrl first
    $c.PendKey = $null
    Complete-WKey $code
    $true
}

# ------------------------------------------------------------------ drawing
function Get-WCtlLock {
    $c = $script:WCtl
    if (Test-GameRunning) { return @{ Text = 'The game is running. Change buttons in the game (PC OPTIONS > CONTROLS), or close the game first.'; Act = ''; Label = '' } }
    if (Test-Installing) { return @{ Text = 'The install is running. Come back when it has finished.'; Act = 'ins'; Label = 'Go to Install' } }
    $x = Get-WCtlExe
    if (-not $x) { return @{ Text = 'Install the game first: the controls are set with the installed game.'; Act = 'ins'; Label = 'Go to Install' } }
    if ($c.OldExe -and $c.OldExe -eq (Get-WExeStamp $x.Exe)) { return @{ Text = 'Update the game on the Install page to use this.'; Act = 'ins'; Label = 'Go to Install' } }
    if ($c.Broken) { return @{ Text = 'The controller reader keeps stopping. The in-game pages (PC OPTIONS > CONTROLS) still work. Help > Make bug report saves the details.'; Act = 'retry'; Label = 'Try again' } }
    $null
}
# start or stop the program so that it runs exactly while the tab is open and usable
function Update-WCtl {
    if (-not (Test-WCtlOn) -or $null -eq $script:WCtl) { return }
    $c = $script:WCtl; $e = $script:W.E
    if (-not $c.Active -or $e.pgCtl.Visibility -ne 'Visible') { Stop-WListener; return }
    $lock = Get-WCtlLock
    if ($lock) {
        Stop-WListener
        $e.tLock.Text = $lock.Text
        $e.btnLockAct.Content = $lock.Label; $e.btnLockAct.Tag = $lock.Act
        $e.btnLockAct.Visibility = Show-WWhen ($lock.Act -ne '')
        $e.pcLock.Visibility = [Windows.Visibility]::Visible; $e.pcMain.Visibility = [Windows.Visibility]::Collapsed
        Update-WCtlCards
        return
    }
    $e.pcLock.Visibility = [Windows.Visibility]::Collapsed; $e.pcMain.Visibility = [Windows.Visibility]::Visible
    $x = Get-WCtlExe
    if ($c.Proc -and $c.Exe.Exe -ne $x.Exe) { Stop-WListener }   # the play mode changed
    if (-not $c.Proc) { Start-WListener; Update-WCtlTab }
}
function Update-WCtlCards {
    if ($null -eq $script:WCtl) { return }
    $c = $script:WCtl; $e = $script:W.E
    $live = [bool]($c.Proc -and $c.Ready)
    $green = Get-WBrush '#2FA84F'; $grey = Get-WBrush '#9DB4C8'
    foreach ($d in @(@('Pad', 'pad', 'No gamepad found', 'controllers'), @('Hot', 'hot', 'No joystick found', 'devices'))) {
        $names = @($c.Names[$d[1]])
        $on = $(if ($d[0] -eq 'Pad') { [bool]$e.swGamepad.IsChecked } else { [bool]$e.swHotas.IsChecked })
        $text = $(if ($names.Count -eq 0) { $d[2] } elseif ($names.Count -eq 1) { $names[0] } else { "$($names.Count) $($d[3])" })
        if (-not $live -and $names.Count -eq 0) { $text = '' }
        if (-not $on) { $text = "Off. $text".Trim() }
        $t = $e["tCard$($d[0])"]; $t.Text = $text; $t.ToolTip = $(if ($names.Count) { $names -join "`n" } else { $null })
        $e["dCard$($d[0])"].Fill = $(if ($on -and $names.Count) { $green } else { $grey })
    }
    $e.tCardKey.Text = 'Always on'; $e.dCardKey.Fill = $green
}
# the page for the chosen device card: titles, the group words, the rows and the right-hand panel
function Update-WCtlTab {
    $c = $script:WCtl; $e = $script:W.E
    $e.tCtlTitle.Text = $(if ($c.Dev -eq 'Key') { 'Keys' } else { 'Buttons' })
    $e.tSideTitle.Text = @{ Pad = 'Sticks'; Hot = 'Axes'; Key = 'Mouse' }[$c.Dev]
    $e.grp1.Content = @{ Pad = $(if ($c.Flat) { 'Camera and view' } else { 'Camera and VR' }); Hot = 'In menus'; Key = 'Menus' }[$c.Dev]
    $e.btnCtlReset.Content = 'Restore defaults'   # of the device shown
    foreach ($k in 'Pad', 'Hot', 'Key') { $e["side$k"].Visibility = Show-WWhen ($k -eq $c.Dev) }
    Update-WCtlCards
    Update-WCtlDevices
    Update-WCtlRows $true
    Update-WCtlSide
    Update-WCtlHint
}
function Update-WCtlHint {
    $c = $script:WCtl; $e = $script:W.E
    $t = if (-not $c.Ready) { 'Looking for your controllers...' }
    elseif ($c.Cap -and $c.Msg) { $c.Msg }   # why the last key was not taken
    elseif ($c.Cap) {
        switch ($c.Cap.Kind) {
            'pad' { "Press it now on the gamepad. Hold B or press Esc to cancel." }
            'hotas' { 'Press it now on the stick or throttle. Esc cancels.' }
            'axis' { 'Move that axis all the way and hold it. Esc cancels.' }
            'key' { if ($c.Cap.Key -eq 'start') { 'Press a key or mouse button (Esc is taken as the key). Cancel stops.' } else { 'Press a key or mouse button. Esc cancels.' } }
        }
    }
    elseif ($c.Msg) { $c.Msg }
    elseif ($c.Dev -eq 'Key') { 'Click a key, then press the one you want. A key works in flight and in menus.' }
    else { 'Click a button here, then press the one you want.' }
    $e.tCtlHint.Text = $t; $e.tCtlHint.ToolTip = $t
    $e.btnCtlCancel.Visibility = Show-WWhen ($null -ne $c.Cap)
    $e.btnCtlReset.IsEnabled = [bool]($c.Ready -and -not $c.Cap)
}
function New-WText([string]$text, [double]$size, [string]$color = '#0E2A47') {
    $t = New-Object Windows.Controls.TextBlock
    $t.Text = $text; $t.FontSize = $size; $t.Foreground = Get-WBrush $color; $t.FontWeight = 'SemiBold'; $t.VerticalAlignment = 'Center'
    $t
}
function New-WKeyButton([string]$tag, [double]$width) {
    $b = New-Object Windows.Controls.Button
    $b.Style = $script:W.Win.FindResource('Key'); $b.Width = $width; $b.Tag = $tag
    $t = New-Object Windows.Controls.TextBlock
    $t.TextWrapping = 'NoWrap'; $t.TextTrimming = 'CharacterEllipsis'
    $b.Content = $t
    $b.Add_Click({ param($s, $a) Invoke-Handler 'Binding' { param($tag) $p = $tag -split '\|'; Start-WCapture $p[0] $p[1] } ([string]$s.Tag) })
    $b
}
function New-WCross([string]$tag) {
    $b = New-Object Windows.Controls.Button
    $b.Style = $script:W.Win.FindResource('Cross'); $b.Tag = $tag; $b.Margin = New-Object Windows.Thickness 2, 0, 0, 0
    $b.Add_Click({ param($s, $a) Invoke-Handler 'Clear a binding' { param($tag)
        if (-not $script:WCtl.Ready -or $script:WCtl.Cap) { return }
        $p = $tag -split '\|'
        Send-WCommand $(if ($p[0] -eq 'key') { "key none $($p[1])" } else { "clear $($p[0]) $($p[1])" }) } ([string]$s.Tag) })
    $b
}
function Set-WKeyText($button, [string]$kind, [string]$key) {
    $c = $script:WCtl
    $waiting = [bool]($c.Cap -and $c.Cap.Kind -eq $kind -and $c.Cap.Key -eq $key)
    $full = Get-WBinding $c.St $kind $key
    $text = if ($waiting) { 'Press it now' }
            elseif ($kind -eq 'pad') { Get-WShortPad $full }
            elseif ($kind -eq 'key') { Get-WShortKey $full }
            else { Get-WShortHot $full $c.JoyCount }
    $button.Content.Text = $text
    # a long word gets smaller letters before it gets cut
    $size = 13.0
    do { $button.Content.FontSize = $size; $button.Content.Measure((New-Object Windows.Size ([double]::PositiveInfinity), ([double]::PositiveInfinity))); $size -= 0.5 } while ($button.Content.DesiredSize.Width -gt ($button.Width - 12) -and $size -ge 10.5)
    $button.ToolTip = $(if ($waiting) { $null } else { $full })
    $button.Background = Get-WBrush $(if ($waiting) { '#DCEEFB' } else { '#FFFFFF' })
    $button.BorderBrush = Get-WBrush $(if ($waiting) { '#1470C8' } else { '#8DB7D8' })
    $button.Foreground = Get-WBrush $(if ($waiting) { '#0F5CA8' } else { '#0E2A47' })
}
# rebuild = the list itself (device or group chosen); else only the texts
function Update-WCtlRows([bool]$rebuild) {
    $c = $script:WCtl; $e = $script:W.E
    $kind = Get-WKind
    if ($rebuild) {
        $e.ugRows.Children.Clear(); $c.Rows = @{}
        if ($c.Ready) {
            $acts = @($c.Acts[$kind] | Where-Object { $_.Group -eq $c.Group })
            if ($kind -eq 'key') { $acts = @(foreach ($k in $script:WKeyOrder) { $acts | Where-Object { $_.Key -eq $k } }) }
            foreach ($a in $acts) {
                $g = New-Object Windows.Controls.Grid
                $g.Margin = New-Object Windows.Thickness 0, 0, 14, 8; $g.MinHeight = 32
                foreach ($w in 'Star', 'Auto', 'Auto') {
                    $cd = New-Object Windows.Controls.ColumnDefinition
                    if ($w -eq 'Auto') { $cd.Width = [Windows.GridLength]::Auto }
                    $g.ColumnDefinitions.Add($cd)
                }
                $name = Get-WActName $kind $a.Key
                if ($a.Only -eq 1) { $name += ' (VR)' } elseif ($a.Only -eq 2) { $name += ' (flat)' }
                $t = New-WText $name 13; $t.TextWrapping = 'Wrap'; $t.Margin = New-Object Windows.Thickness 0, 0, 4, 0
                [void]$g.Children.Add($t)
                $b = New-WKeyButton "$kind|$($a.Key)" 100
                [Windows.Controls.Grid]::SetColumn($b, 1); [void]$g.Children.Add($b)
                $x = New-WCross "$kind|$($a.Key)"
                [Windows.Controls.Grid]::SetColumn($x, 2); [void]$g.Children.Add($x)
                [void]$e.ugRows.Children.Add($g)
                $c.Rows[$a.Key] = $b
            }
            $e.svRows.ScrollToTop()
        }
    }
    foreach ($k in @($c.Rows.Keys)) { Set-WKeyText $c.Rows[$k] $kind $k }
}
# the six axis rows of the HOTAS page, made once: the four flying axes, then (below the lever and the dead zone) the two camera axes
function Initialize-WAxisRows {
    $c = $script:WCtl; $e = $script:W.E
    $e.spAxes.Children.Clear(); $e.spAxes2.Children.Clear(); $c.AxisRows = @{}
    foreach ($r in $c.Roles) {
        $row = [Windows.Markup.XamlReader]::Parse(@'
<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" Margin="-6,0,0,3" Background="#00FFFFFF">
  <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition Width="Auto"/><ColumnDefinition Width="Auto"/><ColumnDefinition Width="Auto"/></Grid.ColumnDefinitions>
  <Border x:Name="sel" Grid.ColumnSpan="4" CornerRadius="7" Background="#00FFFFFF"/>
  <StackPanel VerticalAlignment="Center" Margin="6,2,10,3">
    <TextBlock x:Name="n" FontSize="13" FontWeight="SemiBold" Foreground="#0E2A47" TextWrapping="NoWrap"/>
    <Grid Width="130" Height="10" HorizontalAlignment="Left" Margin="0,3,0,0">
      <Border Height="8" CornerRadius="4" Background="#CFE4F4"/>
      <Canvas><Border x:Name="f" Canvas.Top="1" Height="8" Width="0" CornerRadius="4" Background="#1470C8"/><Rectangle Canvas.Left="64" Width="2" Height="10" Fill="#45627F"/></Canvas>
    </Grid>
  </StackPanel>
</Grid>
'@)
        $row.FindName('n').Text = Get-WActName 'axis' $r
        $b = New-WKeyButton "axis|$r" 92
        [Windows.Controls.Grid]::SetColumn($b, 1); [void]$row.Children.Add($b)
        $x = New-WCross "axis|$r"
        [Windows.Controls.Grid]::SetColumn($x, 2); [void]$row.Children.Add($x)
        $inv = New-Object Windows.Controls.CheckBox
        $inv.Style = $script:W.Win.FindResource('Switch'); $inv.Tag = $r; $inv.Margin = New-Object Windows.Thickness 6, 0, 6, 0; $inv.ToolTip = 'Invert'
        [Windows.Controls.Grid]::SetColumn($inv, 3); [void]$row.Children.Add($inv)
        $row.Tag = $r
        $row.Add_PreviewMouseLeftButtonDown({ param($s, $a) Invoke-Handler 'Axis row' { param($role) Select-WAxis $role } ([string]$s.Tag) })
        $inv.Add_Click({ param($s, $a) Invoke-Handler 'Invert axis' { param($box) Select-WAxis ([string]$box.Tag); if ($script:WCtl.Ready) { Send-WCommand ("axis invert {0} {1}" -f $box.Tag, [int][bool]$box.IsChecked) } } $s })
        $list = $(if ($r -like 'camera*') { $e.spAxes2 } else { $e.spAxes })
        [void]$list.Children.Add($row)
        $c.AxisRows[$r] = @{ Row = $row; Button = $b; Fill = $row.FindName('f'); Inv = $inv; Sel = $row.FindName('sel') }
    }
    $e.tCamAxes.Visibility = Show-WWhen ($e.spAxes2.Children.Count -gt 0)
}
# the axis whose dead zone the slider shows
function Select-WAxis([string]$role) {
    $c = $script:WCtl
    if ($c.Axis -ne $role) {
        if ($c.Slide.ContainsKey('slAxisDz')) { Send-WSlide 'slAxisDz' }   # a slider still moving belongs to the old axis
        $c.Axis = $role
    }
    Update-WAxisDz
}
function Update-WAxisDz {
    $c = $script:WCtl; $e = $script:W.E
    if (-not $c.AxisRows.ContainsKey($c.Axis) -or $null -eq $c.St -or -not $c.St.axis.ContainsKey($c.Axis)) { return }
    foreach ($r in @($c.AxisRows.Keys)) { $c.AxisRows[$r].Sel.Background = Get-WBrush $(if ($r -eq $c.Axis) { '#E3F2FD' } else { '#00FFFFFF' }) }
    $dz = [int][Math]::Round(100 * [double]::Parse($c.St.axis[$c.Axis][3], [Globalization.CultureInfo]::InvariantCulture))
    $e.tAxisDzName.Text = "Dead zone: $(Get-WActName 'axis' $c.Axis)"
    $e.tAxisDz.Text = "Ignores small movement: $dz %"
    if (-not $c.Slide.ContainsKey('slAxisDz')) { $was = $c.Loading; $c.Loading = $true; $e.slAxisDz.Value = $dz; $c.Loading = $was }
}
# HOTAS panel: which number each device has, and game controllers the player may use as joysticks
function Update-WCtlDevices {
    $c = $script:WCtl; $e = $script:W.E
    $e.spDevs.Children.Clear()
    if (-not $c.Ready) { return }
    if ($c.JoyCount -gt 1) {
        foreach ($d in @($c.Devs | Where-Object { $_.Used })) { $t = New-WText "D$($d.N): $($d.Name)" 12 '#45627F'; $t.TextTrimming = 'CharacterEllipsis'; [void]$e.spDevs.Children.Add($t) }
    }
    foreach ($d in @($c.Devs | Where-Object { $_.Kind -eq 'gamepad' })) {
        $p = New-Object Windows.Controls.DockPanel
        $p.Margin = New-Object Windows.Thickness 0, 8, 0, 0
        $sw = New-Object Windows.Controls.CheckBox
        $sw.Style = $script:W.Win.FindResource('Switch'); $sw.IsChecked = [bool]$d.Used; $sw.Tag = $d.Id
        [Windows.Controls.DockPanel]::SetDock($sw, 'Right')
        $sw.Add_Click({ param($s, $a) Invoke-Handler 'Treat as joystick' { param($id) Send-WCommand "treat $id" } ([string]$s.Tag) })
        [void]$p.Children.Add($sw)
        $t = New-WText "Use $($d.Name) as a joystick" 13; $t.TextWrapping = 'Wrap'; $t.Margin = New-Object Windows.Thickness 0, 0, 8, 0
        [void]$p.Children.Add($t)
        [void]$e.spDevs.Children.Add($p)
    }
}
function Update-WCtlSide {
    $c = $script:WCtl; $e = $script:W.E
    $on = [bool]($c.Ready -and $null -ne $c.St)
    foreach ($k in 'sidePad', 'sideHot', 'sideKey') { $e[$k].IsEnabled = $on }
    if (-not $on) { return }
    $inv = [Globalization.CultureInfo]::InvariantCulture
    $c.Loading = $true
    try {
        $s = $c.St.sticks
        if ($s[0] -eq '1') { $e.stRight.IsChecked = $true } else { $e.stLeft.IsChecked = $true }
        $e.swInvX.IsChecked = ($s[1] -eq '1'); $e.swInvY.IsChecked = ($s[2] -eq '1')
        if (-not $c.Slide.ContainsKey('slDead')) { $e.slDead.Value = [double]$s[3] }
        $e.tDead.Text = "Ignores small stick movement: $($s[3]) %"
        foreach ($r in @($c.AxisRows.Keys)) {
            $a = $c.St.axis[$r]; $row = $c.AxisRows[$r]
            Set-WKeyText $row.Button 'axis' $r
            $row.Inv.IsChecked = ($a[2] -eq '1')
        }
        Update-WAxisDz
        if ($c.St.throttle -eq 'centred') { $e.thCentre.IsChecked = $true } else { $e.thFull.IsChecked = $true }
        $m = $c.St.mouse
        @{ off = $e.msOff; right = $e.msCam; left = $e.msFly }[$m[0]].IsChecked = $true
        $speed = [double]::Parse($m[1], $inv)
        if (-not $c.Slide.ContainsKey('slSpeed')) { $e.slSpeed.Value = $speed }
        $e.tSpeed.Text = '{0:0.0}' -f $speed
        $e.swMsX.IsChecked = ($m[2] -eq 'x' -or $m[2] -eq 'both'); $e.swMsY.IsChecked = ($m[2] -eq 'y' -or $m[2] -eq 'both')
        if (-not $c.Slide.ContainsKey('slMsDead')) { $e.slMsDead.Value = [double]$m[3] }
        $e.tMsDead.Text = "$($m[3]) %"
    }
    finally { $c.Loading = $false }
}
function Update-WPadArt([string]$mask) {
    $e = $script:W.E
    $down = @($mask -split '\+')
    foreach ($n in 'a', 'b', 'x', 'y', 'back', 'start', 'guide', 'lb', 'rb', 'lt', 'rt', 'dup', 'ddown', 'dleft', 'dright', 'ls', 'rs') {
        $s = $e["p_$n"]
        if (-not $s) { continue }
        if (-not $script:WCtl.Art.ContainsKey($n)) { $script:WCtl.Art[$n] = $s.Fill }
        $s.Fill = $(if ($down -contains $n) { Get-WBrush '#FFC928' } else { $script:WCtl.Art[$n] })
    }
}
function Update-WPadSticks([string[]]$f) {
    $e = $script:W.E
    [Windows.Controls.Canvas]::SetLeft($e.p_ls, 62 + 7 * [double]$f[1] / 32767); [Windows.Controls.Canvas]::SetTop($e.p_ls, 46 + 7 * [double]$f[2] / 32767)
    [Windows.Controls.Canvas]::SetLeft($e.p_rs, 140 + 7 * [double]$f[3] / 32767); [Windows.Controls.Canvas]::SetTop($e.p_rs, 76 + 7 * [double]$f[4] / 32767)
}
function Update-WAxisBars([string[]]$f) {
    $c = $script:WCtl
    $i = 0
    foreach ($r in $c.Roles) {
        $i++
        if (-not $c.AxisRows.ContainsKey($r) -or $i -ge $f.Count) { continue }
        $v = [double]::Parse($f[$i], [Globalization.CultureInfo]::InvariantCulture)
        $fill = $c.AxisRows[$r].Fill
        if ($r -eq 'throttle') { [Windows.Controls.Canvas]::SetLeft($fill, 0); $fill.Width = [Math]::Max(0, [Math]::Min(130, 65 * ($v + 1))) }
        else { [Windows.Controls.Canvas]::SetLeft($fill, $(if ($v -lt 0) { 65 + 65 * $v } else { 65 })); $fill.Width = [Math]::Min(65, 65 * [Math]::Abs($v)) }
    }
}

# ------------------------------------------------------------------ the on / off switches (written at once, both pages read them)
function Get-WGamepadOn([string]$mode) {
    $f = Read-SettingsIni $IniFile
    foreach ($sec in $mode, 'common') { if ($f.ContainsKey($sec) -and $f[$sec].Contains('SKYO_GAMEPAD')) { return ([string]$f[$sec]['SKYO_GAMEPAD'] -ne '0') } }
    $true
}
function Set-WGamepadOn([bool]$on) {
    Save-Options $IniFile @{}   # a file that is not there yet is made with the usual first-start values
    $f = Read-SettingsIni $IniFile
    $f.common['SKYO_GAMEPAD'] = $(if ($on) { '1' } else { '0' })
    foreach ($m in 'flat', 'vr') { if ($f[$m].Contains('SKYO_GAMEPAD')) { $f[$m].Remove('SKYO_GAMEPAD') } }
    Write-SettingsIni $IniFile $f
    Write-LLog "controls: gamepad $(if ($on) { 'on' } else { 'off' })"
}
function Sync-WCtlSwitches {
    if (-not (Test-WCtlOn) -or $null -eq $script:WCtl) { return }
    $e = $script:W.E
    $e.swGamepad.IsChecked = Get-WGamepadOn (Get-WMode)
    $e.swHotasCtl.IsChecked = $e.swHotas.IsChecked
    Update-WCtlCards; Update-WDevLines
}

# ------------------------------------------------------------------ the device lines of the Play page
function Update-WDevLines {
    if (-not (Test-WCtlOn) -or $null -eq $script:WCtl) { return }
    $c = $script:WCtl; $e = $script:W.E
    $show = [bool]$c.Listed
    foreach ($d in @(@('Pad', 'pad', 'Gamepad off', 'No gamepad', $e.swGamepad), @('Hot', 'hot', 'HOTAS off', 'No HOTAS or joystick', $e.swHotas))) {
        $names = @($c.Names[$d[1]]); $on = [bool]$d[4].IsChecked
        $e["tDev$($d[0])"].Text = $(if (-not $on) { $d[2] } elseif ($names.Count) { $names -join ', ' } else { $d[3] })
        $e["dDev$($d[0])"].Fill = Get-WBrush $(if ($on -and $names.Count) { '#2FA84F' } else { '#9DB4C8' })
        $e["rDev$($d[0])"].Visibility = Show-WWhen ($show -or -not $on)
    }
}
# a one-off list of names ("--input-list" opens no device); never waited for
function Start-WDevList {
    if (-not (Test-WCtlOn) -or $null -eq $script:WCtl) { return }
    $c = $script:WCtl
    if ($c.List -or $c.Proc -or (Test-GameRunning) -or (Test-Installing)) { return }
    $x = Get-WCtlExe
    if (-not $x -or ($c.OldExe -and $c.OldExe -eq (Get-WExeStamp $x.Exe))) { return }
    try {
        $p = New-WHelper $x '--input-list'
        $c.List = @{ Proc = $p; Out = $p.StandardOutput.ReadToEndAsync(); Err = $p.StandardError.ReadToEndAsync(); Since = [DateTime]::UtcNow; Exe = $x.Exe }
    }
    catch { Write-LLog "controls: could not list the controllers: $($_.Exception.Message)" }
}
function Update-WDevList {
    if (-not (Test-WCtlOn) -or $null -eq $script:WCtl -or -not $script:WCtl.List) { return }
    $c = $script:WCtl; $l = $c.List
    if (-not $l.Proc.HasExited -or -not $l.Out.IsCompleted) {
        if (([DateTime]::UtcNow - $l.Since).TotalSeconds -gt 10) { try { $l.Proc.Kill() } catch { }; $c.List = $null; Write-LLog 'controls: listing the controllers took too long' }
        return
    }
    $c.List = $null
    $lines = @(([string]$l.Out.Result) -split "`r?`n")
    if ($lines[0] -notlike "skyo-list*") { if ($l.Proc.ExitCode -eq 2) { $c.OldExe = Get-WExeStamp $l.Exe }; return }
    $devs = @($lines | Where-Object { $_ -like "dev`t*" } | ForEach-Object { , ($_ -split "`t") })
    $c.Names = @{ pad = @($devs | Where-Object { $_[1] -eq 'gamepad' } | ForEach-Object { $_[2] }); hot = @($devs | Where-Object { $_[1] -eq 'joystick' } | ForEach-Object { $_[2] }) }
    $c.Listed = $true
    Update-WDevLines
}

# ------------------------------------------------------------------ wiring
function Initialize-WControls {
    $script:WCtl = @{ Active = $true; Proc = $null; Task = $null; Err = $null; Exe = $null; Ready = $false; Header = $false; Flat = $false; St = $null; NewSt = $null; Before = $null
                   Acts = @{ pad = @(); hotas = @(); key = @() }; Roles = @(); Devs = @(); Ports = @(); NewDevs = @(); NewPorts = @(); Names = @{ pad = @(); hot = @() }; JoyCount = 0
                   Dev = 'Pad'; Group = 0; Rows = @{}; AxisRows = @{}; Cap = $null; Asked = $null; Msg = ''; Again = ''; Warn = @(); Loading = $false; Slide = @{}
                   Fails = @(); Broken = $false; OldExe = ''; Since = [DateTime]::UtcNow; Timer = $null; Filter = $null; PendKey = $null; LastKey = 0; Art = @{}; List = $null; Listed = $false; Axis = 'roll' }
    $e = $script:W.E
    if (-not (Test-WCtlOn)) { $script:WCtl = $null; $e.nCtl.Visibility = [Windows.Visibility]::Collapsed; return }
    $e.pDevices.Visibility = [Windows.Visibility]::Visible; $e.pHotasRow.Visibility = [Windows.Visibility]::Collapsed
    $script:WCtl.Timer = New-Object Windows.Threading.DispatcherTimer
    $script:WCtl.Timer.Interval = [TimeSpan]::FromMilliseconds(50)
    $script:WCtl.Timer.Add_Tick({ Invoke-Handler 'Controls' { Invoke-WCtlPump } })
    foreach ($k in 'Pad', 'Hot', 'Key') {
        $e["dev$k"].Tag = $k
        $e["dev$k"].Add_Checked({ param($s, $a) if ($a.OriginalSource -ne $s) { return }   # the card's own switch raises Checked too
            Invoke-Handler 'Device' { param($d)
            if ($script:WCtl.Cap) { Stop-WCapture }
            $script:WCtl.Dev = $d; $script:WCtl.Group = 0; $script:WCtl.Msg = ''; $script:W.E.grp0.IsChecked = $true; Update-WCtlTab } ([string]$s.Tag) })
    }
    foreach ($i in 0..2) {
        $e["grp$i"].Tag = $i
        $e["grp$i"].Add_Checked({ param($s, $a) Invoke-Handler 'Group' { param($n) if ($script:WCtl.Cap) { Stop-WCapture }; $script:WCtl.Group = $n; Update-WCtlRows $true } ([int]$s.Tag) })
    }
    $e.swGamepad.Add_Click({ Invoke-Handler 'Gamepad switch' { Set-WGamepadOn ([bool]$script:W.E.swGamepad.IsChecked); Update-WCtlCards; Update-WDevLines } })
    $e.swHotasCtl.Add_Click({ Invoke-Handler 'HOTAS switch' {
        $on = [bool]$script:W.E.swHotasCtl.IsChecked
        $script:W.E.swHotas.IsChecked = $on
        Save-Options $IniFile @{ hotas = $(if ($on) { '1' } else { '0' }) }
        Write-LLog "controls: HOTAS $(if ($on) { 'on' } else { 'off' })"
        Update-WCtlCards; Update-WDevLines } })
    $e.btnCtlCancel.Add_Click({ Invoke-Handler 'Cancel a binding' { Stop-WCapture } })
    $e.btnCtlReset.Add_Click({ Invoke-Handler 'Reset controls' {
        if (-not $script:WCtl.Ready -or $script:WCtl.Cap) { return }
        $what = @{ Pad = 'gamepad buttons and stick settings'; Hot = 'HOTAS buttons and axes'; Key = 'keys' }[$script:WCtl.Dev]
        if (Confirm-WCtlReset "Restore the default ${what}? Your own changes to them are lost.") { Send-WCommand ('reset ' + @{ Pad = 'pad'; Hot = 'hotas'; Key = 'keys' }[$script:WCtl.Dev]) } } })
    $e.btnLockAct.Add_Click({ Invoke-Handler 'Controls button' {
        if ($script:W.E.btnLockAct.Tag -eq 'retry') { $script:WCtl.Broken = $false; $script:WCtl.Fails = @(); Update-WCtl } else { Show-WPage 'nIns' } } })
    $e.stLeft.Add_Click({ Invoke-Handler 'Sticks' { Send-WCommand 'stick swap 0' } })
    $e.stRight.Add_Click({ Invoke-Handler 'Sticks' { Send-WCommand 'stick swap 1' } })
    $e.swInvY.Add_Click({ Invoke-Handler 'Invert' { Send-WCommand ('stick invy {0}' -f [int][bool]$script:W.E.swInvY.IsChecked) } })
    $e.swInvX.Add_Click({ Invoke-Handler 'Invert' { Send-WCommand ('stick invx {0}' -f [int][bool]$script:W.E.swInvX.IsChecked) } })
    $e.thFull.Add_Click({ Invoke-Handler 'Throttle lever' { Send-WCommand 'throttle full' } })
    $e.thCentre.Add_Click({ Invoke-Handler 'Throttle lever' { Send-WCommand 'throttle centred' } })
    $e.msOff.Add_Click({ Invoke-Handler 'Mouse' { Send-WCommand 'mouse stick off' } })
    $e.msCam.Add_Click({ Invoke-Handler 'Mouse' { Send-WCommand 'mouse stick right' } })
    $e.msFly.Add_Click({ Invoke-Handler 'Mouse' { Send-WCommand 'mouse stick left' } })
    foreach ($k in 'swMsX', 'swMsY') {
        $e[$k].Add_Click({ Invoke-Handler 'Mouse invert' {
            $x = [bool]$script:W.E.swMsX.IsChecked; $y = [bool]$script:W.E.swMsY.IsChecked
            Send-WCommand ('mouse invert ' + $(if ($x -and $y) { 'both' } elseif ($x) { 'x' } elseif ($y) { 'y' } else { 'off' })) } })
    }
    foreach ($k in 'slDead', 'slSpeed', 'slMsDead', 'slAxisDz') {
        $e[$k].Tag = $k
        $e[$k].Add_ValueChanged({ param($s, $a) Invoke-Handler 'Slider' { param($box) if (-not $script:WCtl.Loading -and $script:WCtl.Ready) { $script:WCtl.Slide[[string]$box.Tag] = @{ Value = [double]$box.Value; At = [DateTime]::UtcNow; Axis = $script:WCtl.Axis } } } $s })
    }

    $win = $script:W.Win
    # the keyboard page takes keys by their place on the keyboard: the scan code of the Windows message, not the letter. The filter sees the
    # message before WPF does, so Space, Enter or Tab do not work a button while a key is wanted.
    $script:WCtl.Filter = [Windows.Interop.ThreadMessageEventHandler] {
        param([ref]$msg, [ref]$handled)
        if ($null -eq $script:WCtl -or -not $script:WCtl.Cap -or $script:WCtl.Cap.Kind -ne 'key') { return }
        $m = $msg.Value.message
        if ($m -ne 0x100 -and $m -ne 0x104) { return }
        try { if (Receive-WKeyMessage $msg.Value.lParam.ToInt64()) { $handled.Value = $true } } catch { Write-LLog "controls: key: $($_.Exception.Message)" }
    }
    [Windows.Interop.ComponentDispatcher]::add_ThreadFilterMessage($script:WCtl.Filter)
    $win.Add_Closed({ if ($script:WCtl -and $script:WCtl.Filter) { [Windows.Interop.ComponentDispatcher]::remove_ThreadFilterMessage($script:WCtl.Filter); $script:WCtl.Filter = $null } })
    $win.Add_PreviewKeyDown({ param($s, $a) Invoke-Handler 'Esc' { param($a)
        if ($script:WCtl.Cap -and $script:WCtl.Cap.Kind -ne 'key' -and $a.Key -eq 'Escape') { Stop-WCapture; $a.Handled = $true } } $a })
    $win.Add_PreviewMouseDown({ param($s, $a) Invoke-Handler 'Mouse button' { param($a)
        if (-not $script:WCtl.Cap -or $script:WCtl.Cap.Kind -ne 'key') { return }
        if ($script:W.E.btnCtlCancel.IsMouseOver) { return }
        foreach ($n in $script:WPages.Keys) { if ($script:W.E[$n].IsMouseOver) { Stop-WCapture; return } }   # leaving the tab, not a key
        $code = @{ Left = 1000; Middle = 1001; Right = 1002; XButton1 = 1003; XButton2 = 1004 }[[string]$a.ChangedButton]
        if ($code) { $a.Handled = $true; Complete-WKey $code } } $a })
    $win.Add_PreviewMouseWheel({ param($s, $a) Invoke-Handler 'Mouse wheel' { param($a)
        if (-not $script:WCtl.Cap -or $script:WCtl.Cap.Kind -ne 'key') { return }
        $a.Handled = $true; Complete-WKey $(if ($a.Delta -gt 0) { 1010 } else { 1011 }) } $a })
    $win.Add_Deactivated({ Invoke-Handler 'Window left' { if ($script:WCtl.Cap -and $script:WCtl.Cap.Kind -eq 'key') { Stop-WCapture } } })
}
function Confirm-WCtlReset([string]$text) { Show-WQuestion 'Sky Odyssey beta' 'Restore defaults' $text }
# the tab was opened
function Open-WControls {
    if (-not (Test-WCtlOn) -or $null -eq $script:WCtl) { return }
    $c = $script:WCtl
    $c.Msg = ''; $c.Broken = $false; $c.Fails = @()
    Sync-WCtlSwitches
    Update-WCtl
}
