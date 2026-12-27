# Sky Odyssey beta launcher: the new window (WPF; layout in launcher_window.xaml). Dot-sourced by SkyOdysseyBeta.ps1; only functions here.
# Everything that is not about controls is in launcher_core.ps1; the report and question dialogs are in launcher_dialogs.ps1.
# The Controls tab is in launcher_controls.ps1.
# Show-NewWindow returns @{ Ui = 'exit' | 'old'; Why; Button }. Plain ASCII, like the other launcher files.

# shorter words than the old window's lists (a value not named here keeps the core's label)
$script:WLabels = @{
    far       = @{ '0' = 'Original (2 km)'; 'smart' = 'Smart (needs far land)'; 'max' = 'Maximum' }
    vrres     = @{ '1.0' = "1.0 (headset's own size)" }
    flatscale = @{ '1.00' = '1.00 (window size)' }
}
$script:WCombos = @{ far = 'cmbFar'; lightning = 'cmbLightning'; clouds = 'cmbClouds'; forest = 'cmbForest'; vrres = 'cmbVrres'; vrmsaa = 'cmbVrmsaa'; vraniso = 'cmbVraniso'; flatmsaa = 'cmbFlatmsaa'; flatscale = 'cmbFlatscale'; flataniso = 'cmbFlataniso'; steamvr = 'cmbRt' }
$script:WSwitches = @{ smooth = 'swSmooth'; ufo = 'swUfo'; shadows = 'swShadows'; cliff = 'swCliff'; texpack = 'swTexpack'; discram = 'swDiscram' }   # two-value options
$script:WFlags = @{ hotas = 'swHotas'; skipreplay = 'swSkipreplay'; skipintro = 'swSkipintro'; borderless = 'swBorder' }   # anything but '0' = on
$script:WFlagOn = @{ skipintro = '2' }   # what "on" is written as when it is not '1' (a 1 in the file stays until the switch is changed)
$script:WPages = [ordered]@{ nIns = 'pgIns'; nPlay = 'pgPlay'; nCtl = 'pgCtl'; nGfx = 'pgGfx'; nAch = 'pgAch'; nHelp = 'pgHelp' }   # the order of the tabs
. (Join-Path $PSScriptRoot 'launcher_controls.ps1')
. (Join-Path $PSScriptRoot 'launcher_dialogs.ps1')
. (Join-Path $PSScriptRoot 'launcher_ra.ps1')
$script:WRa = $null
$script:WCtl = $null

# ------------------------------------------------------------------ small helpers
function Get-WBrush([string]$c) { New-Object Windows.Media.SolidColorBrush ([Windows.Media.ColorConverter]::ConvertFromString($c)) }
function Show-WWhen([bool]$on) { if ($on) { [Windows.Visibility]::Visible } else { [Windows.Visibility]::Collapsed } }
function Update-WRender { try { $script:W.Win.Dispatcher.Invoke([Action] { }, [Windows.Threading.DispatcherPriority]::Render) } catch { } }
function Set-WStatus([string]$text) {
    $e = $script:W.E
    $e.tStatus.Text = $text
    $e.statusBar.ToolTip = $(if ($text) { $text } else { $null })
    $e.statusBar.Visibility = $(if ($text) { [Windows.Visibility]::Visible } else { [Windows.Visibility]::Hidden })
    Update-WRender
}
function Show-WPage([string]$nav) {
    foreach ($k in $script:WPages.Keys) { $script:W.E[$script:WPages[$k]].Visibility = Show-WWhen ($k -eq $nav) }
    if (-not $script:W.E[$nav].IsChecked) { $script:W.E[$nav].IsChecked = $true }
    if ($nav -eq 'nCtl') { Open-WControls } else { Stop-WListener }
    if ($nav -eq 'nAch') { Open-WAch }
    if ($nav -eq 'nPlay' -and $script:W.Rendered) { Start-WDevList }
}
function Get-WPage { foreach ($k in $script:WPages.Keys) { if ($script:W.E[$k].IsChecked) { return $k } }; 'nPlay' }
function Get-WMode { if ($script:W.E.cVr.IsChecked) { 'vr' } else { 'flat' } }
function Get-WBuild { if ($script:W.E.iVr.IsChecked) { 'vr' } elseif ($script:W.E.iFlat.IsChecked) { 'flat' } else { 'both' } }
# the owner window of the WinForms dialogs
function Get-WOwner {
    if (-not $script:W.Owner) {
        $n = New-Object Windows.Forms.NativeWindow
        $n.AssignHandle((New-Object Windows.Interop.WindowInteropHelper $script:W.Win).EnsureHandle())
        $script:W.Owner = $n
    }
    $script:W.Owner
}

# ------------------------------------------------------------------ options <-> controls
function Get-WLabel([string]$id, $pair) {
    $v = [string]$pair[0]
    if ($id -eq 'steamvr') { return [string]$pair[1] }
    if ($script:WLabels.ContainsKey($id) -and $script:WLabels[$id].ContainsKey($v) -and ([string]$pair[1]) -notlike '*(from the settings file)') { return $script:WLabels[$id][$v] }
    [string]$pair[1]
}
function Set-WList([string]$id) {
    $c = $script:W.E[$script:WCombos[$id]]
    $c.Items.Clear()
    foreach ($p in @($script:Choices[$id])) { [void]$c.Items.Add((Get-WLabel $id $p)) }
}
function Set-WOption([string]$id, [string]$v) {
    $e = $script:W.E
    if ($script:WFlags.ContainsKey($id)) { $e[$script:WFlags[$id]].IsChecked = ($v -ne '0'); return }
    if ($script:WSwitches.ContainsKey($id)) {
        $list = @($script:Choices[$id])
        $script:W.Raw[$id] = $v
        $e[$script:WSwitches[$id]].IsChecked = ($v -eq [string]$list[1][0])
        $note = $e["n_$id"]
        $odd = ($v -ne [string]$list[0][0] -and $v -ne [string]$list[1][0])
        $note.Text = $(if ($odd) { "$v (from the settings file)" } else { '' })
        $note.Visibility = Show-WWhen $odd
        return
    }
    if (-not $script:WCombos.ContainsKey($id)) { return }   # resw, resh
    if ($id -eq 'steamvr') { $e.cmbRt.SelectedIndex = $(if ($v -ne '0') { 0 } else { 1 }); return }
    $c = $e[$script:WCombos[$id]]
    $r = Get-ChoiceIndex $id $v
    if ($r.Added) { [void]$c.Items.Add($r.Added) }
    $c.SelectedIndex = $r.Index
}
function Get-WOption([string]$id) {
    $e = $script:W.E
    if ($script:WFlags.ContainsKey($id)) { return $(if (-not $e[$script:WFlags[$id]].IsChecked) { '0' } elseif ($script:WFlagOn.ContainsKey($id)) { $script:WFlagOn[$id] } else { '1' }) }
    if ($script:WSwitches.ContainsKey($id)) { return [string]$script:W.Raw[$id] }
    if ($id -eq 'steamvr') { return $(if ($e.cmbRt.SelectedIndex -eq 0) { '1' } else { '0' }) }
    Get-ChoiceValue $id $e[$script:WCombos[$id]].SelectedIndex
}
function Get-WDirtyValues {
    $cur = @{}
    foreach ($id in @($script:Dirty.Keys)) { $cur[$id] = $(if ($id -eq 'res') { $script:W.E.cmbRes.Text } else { Get-WOption $id }) }
    ConvertTo-ChangedValues $cur
}
function Set-WRes([string]$text) { $script:W.Res = $text; $script:W.E.cmbRes.Text = $text }
function Update-WDesk {   # B162: full screen always uses the whole desktop, so the size and Borderless are shown for Window only
    $e = $script:W.E
    $win = [bool]$e.rbWin.IsChecked
    $e.rRes.Visibility = Show-WWhen $win; $e.rBorder.Visibility = Show-WWhen $win
    $e.tDesk.Text = $(if ($win) { Get-WindowNote $e.cmbRes.Text ([bool]$e.swBorder.IsChecked) } else { "Fills your screen: $($script:W.Desk.W)x$($script:W.Desk.H)" })
    $e.tDesk.Visibility = Show-WWhen ($e.tDesk.Text -ne '')
}
function Update-WQuick {
    $v = @{}
    foreach ($id in $script:PresetIds) { $v[$id] = Get-WOption $id }
    $name = Get-PresetName $v $script:W.FarOk
    $b = @{ low = 'qLow'; balanced = 'qBal'; best = 'qBest'; mine = 'qMine' }[$name]
    $script:W.E[$b].IsChecked = $true
}
function Sync-WFromFile {
    $s = Get-SyncValues (Get-WMode)
    $script:W.Loading = $true
    try {
        foreach ($id in @($s.Values.Keys)) { Set-WOption $id $s.Values[$id] }
        if ($null -ne $s.Res) { Set-WRes $s.Res }
    }
    finally { $script:W.Loading = $false }
    Update-WDesk
    Update-WQuick
    Sync-WCtlSwitches
}
function Set-WPreset([string]$name) {
    $e = $script:W.E
    $script:W.Loading = $true
    try {
        if ($name -eq 'low') {   # the low-end reset, as in the old window: also the resolution and full screen
            $low = Get-LowEndValues $script:W.Desk @('skipreplay')   # the switches of the Play tab are not Graphics choices
            foreach ($id in @($low.Values.Keys)) { Set-WOption $id $low.Values[$id] }
            if (-not $script:W.FarOk) { Set-WOption 'shadows' '0'; Set-WOption 'cliff' '0'; Set-WOption 'forest' '0' }
            Set-WRes $low.Res
            $e.rbFull.IsChecked = $low.Fullscreen
        }
        else {
            $v = Get-PresetValues $name $script:W.FarOk
            foreach ($id in $script:PresetIds) { Set-WOption $id $v[$id]; Set-Dirty $id }
        }
    }
    finally { $script:W.Loading = $false }
    Update-WDesk
    Update-WQuick
    Set-WStatus 'Graphics set. They are saved when you press Play.'
}
function Update-WFarList([bool]$hasFar) {
    $c = $script:W.E.cmbFar
    $keep = $(if ($c.SelectedIndex -ge 0) { Get-WOption 'far' } else { '' })
    $list = Get-FarChoiceList $hasFar $keep
    if ($list.Count -eq @($script:Choices['far']).Count -and $c.Items.Count -eq $list.Count) { return }
    $was = $script:W.Loading
    $script:W.Loading = $true
    try {
        $script:Choices['far'] = $list
        Set-WList 'far'
        if ($keep -ne '') { Set-WOption 'far' $keep }
    }
    finally { $script:W.Loading = $was }
}

# ------------------------------------------------------------------ what is enabled and shown
function Update-WSide {
    $e = $script:W.E
    $vr = [bool]$e.gVr.IsChecked
    foreach ($n in 'Scale', 'msaa', 'aniso') {
        $f = @{ Scale = @('cmbFlatscale', 'cmbVrres'); msaa = @('cmbFlatmsaa', 'cmbVrmsaa'); aniso = @('cmbFlataniso', 'cmbVraniso') }[$n]
        $e[$f[0]].Visibility = Show-WWhen (-not $vr)
        $e[$f[1]].Visibility = Show-WWhen $vr
    }
}
function Update-WView {
    $e = $script:W.E
    $mode = Get-WMode
    $v = Get-LauncherView $mode
    # a mode that is not installed cannot stay chosen while the other one is installed
    if (($mode -eq 'vr' -and -not $v.VrBuilt -and $v.FlatBuilt) -or ($mode -eq 'flat' -and -not $v.FlatBuilt -and $v.VrBuilt)) {
        if ($mode -eq 'vr') { $e.cFlat.IsChecked = $true } else { $e.cVr.IsChecked = $true }
        return   # the card's handler comes back here
    }
    $installing = Test-Installing
    $running = Test-GameRunning
    $e.cFlat.IsEnabled = $v.FlatBuilt
    $e.cVr.IsEnabled = $v.VrBuilt
    $e.tFlatSub.Text = $(if ($v.FlatBuilt) { 'Play on your monitor' } else { 'Not installed. See Install.' })
    $e.tVrSub.Text = $(if ($v.VrBuilt) { 'Play through your headset' } else { 'Not installed. See Install.' })
    $e.btnPlay.IsEnabled = $v.PlayEnabled
    $e.tState.Text = $(if ($installing) { 'Installing...' } elseif ($running) { 'The game is running' } elseif ($v.PlayEnabled -and $v.Update) { 'Update ready. See Install.' } elseif ($v.PlayEnabled) { 'Installed and ready' } else { 'Not installed yet. See Install.' })
    $e.dState.Fill = Get-WBrush $(if ($v.PlayEnabled -and $v.Update) { '#E0A100' } elseif ($v.PlayEnabled) { '#2FA84F' } else { '#9DB4C8' })
    $e.btnPlay.ToolTip = $(if ($v.Update) { "Starts the older version ($($v.Update.Old)). Update it in the Install tab first." } else { $null })
    $e.btnInstall.IsEnabled = $v.InstallEnabled
    $e.btnInstall.Content = $(if ($v.Update) { 'UPDATE' } else { 'INSTALL' })
    $e.btnCancel.Visibility = Show-WWhen $installing
    $e.btnFar.Visibility = Show-WWhen $v.FarButtonVisible
    $e.btnFar.IsEnabled = $v.FarButtonEnabled
    $yn = { param($b) if ($b) { 'yes' } else { 'no' } }
    $e.tInstalled.Text = $(if ($v.Update) { "Version $($v.Update.Old). Press UPDATE for $($v.Update.New). Your saves, settings and buttons stay." } elseif ($v.AnyBuilt) { "Flat screen: $(& $yn $v.FlatBuilt).  VR: $(& $yn $v.VrBuilt).  Far land: $(if ($v.FarButtonVisible) { 'no (the game runs without it)' } else { 'yes' })." } else { 'Nothing yet. The first install takes 10 to 60 minutes.' })
    $script:W.FarOk = $v.FarLandOk
    $e.swShadows.IsEnabled = $v.FarLandOk
    $e.cmbForest.IsEnabled = $v.FarLandOk
    $e.swCliff.IsEnabled = $v.FarLandOk
    $e.dShadows.Text = $(if ($v.FarLandOk) { 'Mountains cast shadows.' } else { 'Needs the far land (see Install).' })
    $e.dCliff.Text = $(if ($v.FarLandOk) { 'Detail on far cliffs.' } else { 'Needs the far land (see Install).' })
    Update-WFarList $v.FarLandOk
    $isFlat = ($mode -eq 'flat')
    $e.pFlatOpts.Visibility = Show-WWhen $isFlat
    $e.pVrOpts.Visibility = Show-WWhen (-not $isFlat)
    $e.btnOldUi.IsEnabled = -not $installing
    Update-WSide
    Update-WCtl
}

# ------------------------------------------------------------------ install: the disc, the map, the log
function Set-WIsoText([string]$text, [string]$colour) { $script:W.E.tIso.Text = $text; $script:W.E.tIso.ToolTip = $text; $script:W.E.tIso.Foreground = Get-WBrush $colour }
function Test-WIso {
    $e = $script:W.E
    Set-WIsoText 'Checking... (about 10 seconds)' '#0E2A47'
    $script:W.Win.Cursor = [Windows.Input.Cursors]::Wait; Update-WRender
    try { $t = Invoke-IsoCheck $e.txtIso.Text } finally { $script:W.Win.Cursor = $null }
    Set-WIsoText $t.Message $(if ($t.Ok) { '#1F7A39' } else { '#A8321C' })
    $script:W.DiscOk = $t.Ok
    if ($t.Ok) { Start-WPlane }   # B159: the Swordfish from the disc just accepted, before the install has copied it
    if (-not (Test-Installing)) { Set-WIdleMap }
    $t.Ok
}
# the route from stop to stop: $pos 0..3 (Get-RoutePosition), shown on the drawn path
function Set-WMap([double]$pos) {
    $w = $script:W; $e = $w.E
    $pos = [Math]::Max(0.0, [Math]::Min(3.0, $pos))
    $i = [Math]::Min(2, [int][Math]::Floor($pos))
    $f = $w.Stops[$i] + ($w.Stops[$i + 1] - $w.Stops[$i]) * ($pos - $i)
    $pt = New-Object Windows.Point; $tan = New-Object Windows.Point
    $pts = New-Object Windows.Media.PointCollection
    $n = [int][Math]::Ceiling($f * 80)
    for ($k = 0; $k -le $n; $k++) {
        $w.Route.GetPointAtFractionLength($(if ($n) { $f * $k / $n } else { 0.0 }), [ref]$pt, [ref]$tan)
        $pts.Add($pt)
    }
    $e.routeDone.Points = $pts
    $w.Route.GetPointAtFractionLength($f, [ref]$pt, [ref]$tan)
    $e.planeMove.X = $pt.X; $e.planeMove.Y = $pt.Y
    $e.planeTurn.Angle = [Math]::Atan2($tan.Y, $tan.X) * 180 / [Math]::PI
    $done = @(($w.DiscOk -or $pos -gt 0), ($pos -ge 1), ($pos -ge 2), ($pos -ge 3))
    for ($k = 0; $k -lt 4; $k++) { $e["stop$($k + 1)"].Fill = Get-WBrush $(if ($done[$k]) { '#A8321C' } else { '#F3E6C8' }) }
    $w.MapPos = $pos
}
function Set-WBar([double]$part) {   # 0..1
    $script:W.E.barFill.Width = 470 * $part   # the track is 470 units wide (the layout is fixed, the Viewbox scales it)
    $script:W.E.tPct.Text = "$([int][Math]::Floor($part * 100))%"
    $script:W.Part = $part
}
function Set-WIdleMap {
    $v = Get-LauncherView 'flat'
    Set-WMap $(if ($v.AnyBuilt -and -not $v.Update) { 3 } else { 0 })
    $script:W.E.tStep.Text = $(if ($v.Update) { 'Update ready. Press UPDATE.' } elseif ($v.AnyBuilt) { 'Installed. Ready to fly.' } elseif ($script:W.DiscOk) { 'Ready to install.' } else { 'Choose your disc, then press INSTALL.' })
    $script:W.E.tPct.Text = ''
    # B174: a finished install shows a full bar (SKYO_BETA_BARFULL=0 = always empty, as before)
    $script:W.E.barFill.Width = $(if ($v.AnyBuilt -and -not $v.Update -and (Test-BetaSwitch 'SKYO_BETA_BARFULL')) { 470 } else { 0 })
    $script:W.E.tHint.Text = ''
}
function Show-WLog([bool]$on) {
    $script:W.E.txtLog.Visibility = Show-WWhen $on
    $script:W.E.btnDetails.Content = $(if ($on) { 'Hide details' } else { 'Show details' })
    if ($on) { $script:W.E.txtLog.ScrollToEnd() }
}
function Receive-WInstall($ev) {
    $e = $script:W.E
    switch ($ev.Type) {
        'progress' {
            $p = Get-RoutePosition $ev.Id
            if ($p -ge 0) { Set-WMap $p }
            if ($ev.Max -gt 0) { Set-WBar ($ev.Value / $ev.Max) }
        }
        'steptext' { $e.tStep.Text = $ev.Text; $e.tStep.ToolTip = $ev.Text }
        'line' { $e.txtLog.AppendText($ev.Text + "`r`n") }
        'linesdone' {
            if ($e.txtLog.Text.Length -gt 60000) { $e.txtLog.Text = $e.txtLog.Text.Substring($e.txtLog.Text.Length - 40000) }
            if ($e.txtLog.Visibility -eq 'Visible') { $e.txtLog.ScrollToEnd() }
        }
        'end' {
            $e.tHint.Text = ''
            if ($ev.Ok) {
                Set-WBar 1; Set-WMap 3; $e.tStep.Text = 'Done.'
                Update-WView; Sync-WFromFile
                [void](Show-WPlaneImage $false)   # the install's last step drew it
                if ($script:WRa) { $script:WRa.Started = $false; Update-WRaView }
                Show-WPage 'nPlay'
                Set-WStatus 'Installed. Choose your settings on Graphics, then press PLAY.'
            }
            else {
                if ($ev.Code -eq 2) { $e.tStep.Text = 'The disc file was not accepted.'; $s = 'The disc file was not accepted. Press Show details to see why.' }
                else { $e.tStep.Text = 'Stopped with an error.'; $s = 'The install stopped with an error. Nothing is lost: press INSTALL to go on. If it happens again, open Help to copy the log or make a bug report.' }
                Update-WView
                Show-WLog $true
                Set-WStatus $s
            }
        }
    }
}
function Start-WInstall([bool]$farOverride) {
    $e = $script:W.E
    $block = Get-InstallBlock
    if ($block) { Set-WStatus $block; return }
    if (-not (Test-WIso)) { Set-WStatus 'The disc file was not accepted (see next to the disc box).'; return }
    Stop-WListener   # it is the installed program: the install may replace it
    Stop-WRa; if ($script:WRa) { $script:WRa.Started = $false }   # the install may replace the achievements helper too
    if ($farOverride) { $e.swFar.IsChecked = $true }
    $e.txtLog.Clear(); Set-WMap 0; Set-WBar 0; $e.tStep.Text = 'Starting...'
    $status = Start-LauncherInstall (Get-WBuild) ([bool]$e.swFar.IsChecked) ([bool]$e.swTools.IsChecked)
    $e.tHint.Text = 'You can keep using your PC.'
    Update-WView
    Set-WStatus $status
}
function Stop-WInstall {
    $status = Stop-LauncherInstall
    $script:W.E.tStep.Text = 'Stopped.'; $script:W.E.tHint.Text = ''
    Update-WView
    Set-WStatus $status
}
# may the window close while the install runs?
function Confirm-WClose {
    Show-WQuestion 'Sky Odyssey beta' 'Close the launcher?' 'The install is still running. Stop it and close? (You can continue later.)'
}

# ------------------------------------------------------------------ the Swordfish on the Play tab: drawn from the player's own disc (render_plane.ps1)
# The drawn plane shows until the picture is there, and for good when it cannot be made. One try per start, in a process of its own. SKYO_BETA_PLANE=0 = drawn plane only.
function Show-WPlaneImage([bool]$soft) {   # $true = the picture is on the page
    if (-not (Test-BetaSwitch 'SKYO_BETA_PLANE')) { return $false }
    $f = Get-PlanePath $Root
    if (-not (Test-Path -LiteralPath $f)) { return $false }
    try {
        $b = New-Object Windows.Media.Imaging.BitmapImage
        $b.BeginInit(); $b.CacheOption = 'OnLoad'; $b.UriSource = New-Object Uri($f); $b.EndInit()
        $e = $script:W.E
        $e.planeImg.Source = $b
        if ($soft) {
            $t = New-Object Windows.Duration ([TimeSpan]::FromMilliseconds(700))
            $e.planeImg.BeginAnimation([Windows.UIElement]::OpacityProperty, (New-Object Windows.Media.Animation.DoubleAnimation(0, 1, $t)))
            $e.planeDrawn.BeginAnimation([Windows.UIElement]::OpacityProperty, (New-Object Windows.Media.Animation.DoubleAnimation(1, 0, $t)))
        }
        else { $e.planeImg.Opacity = 1; $e.planeDrawn.Opacity = 0 }
        $script:W.PlaneShown = $true
        return $true
    } catch { Write-LLog "plane: the picture could not be loaded ($($_.Exception.Message)); the drawn plane stays"; return $false }
}
function Start-WPlane {   # once per disc and start; at the start and whenever a disc image is accepted
    try {
        if ($script:W.PlaneShown -or $script:W.PlaneProc -or -not (Test-BetaSwitch 'SKYO_BETA_PLANE')) { return }
        if (Test-Path -LiteralPath (Get-PlanePath $Root)) { return }   # there but unreadable: said already
        $iso = [string]$State.iso   # the last accepted disc image (the install may not have copied it yet)
        if ($iso -and -not (Test-Path -LiteralPath $iso -PathType Leaf)) { $iso = '' }
        $key = "$iso"
        if ($script:W.PlaneTried.ContainsKey($key)) { return }
        if (-not $iso -and -not @(Get-PlaneDiscs $Root).Count) { Write-LLog 'plane: no disc image here yet; the drawn plane stays'; return }   # not a try
        $script:W.PlaneTried[$key] = $true
        $script:W.PlaneProc = Start-PlaneRender $Root $iso; $script:W.PlaneSince = [DateTime]::UtcNow
    }
    catch { Write-LLog "plane: not drawn ($($_.Exception.Message)); the drawn plane stays" }   # never in the way of the window or an install
}
function Update-WPlane {
    $p = $script:W.PlaneProc
    if (-not $p) { return }
    if (-not $p.HasExited) {
        if (([DateTime]::UtcNow - $script:W.PlaneSince).TotalSeconds -lt 120) { return }
        $script:W.PlaneProc = $null
        try { $p.Kill() } catch { }
        Write-LLog 'plane: not drawn (it took over two minutes); the drawn plane stays'
        return
    }
    $script:W.PlaneProc = $null
    $said = ([string]$p.StandardOutput.ReadToEnd()).Trim()
    if ($said -like 'PLANE OK*' -and (Show-WPlaneImage $true)) { Write-LLog "plane: drawn from your disc ($($said.Substring(9)))" }
    else {
        if (-not $said) { $said = 'PLANE FAIL: ' + (([string]$p.StandardError.ReadToEnd()) -replace '[\r\n]+', ' ') }
        Write-LLog "plane: not drawn ($($said -replace '^PLANE FAIL: ', '')); the drawn plane stays"
    }
}

# ------------------------------------------------------------------ play, timer
function Start-WPlay {
    Stop-WListener
    $status = Start-LauncherPlay (Get-WMode) ([bool]$script:W.E.rbFull.IsChecked) (Get-WDirtyValues)
    $note = @($script:Game.Launch.Notes | Where-Object { $_ -like '*not installed*' -or $_ -like 'Window mode*does not fit*' }) -join ' '
    Update-WView
    Sync-WFromFile
    Set-WStatus ("The game is starting. $note".Trim() + "`r`nLogs: $($script:Game.Out)")
    Write-LLog ($status -replace "`r`n", ' | ')
}
function Invoke-WTick {
    try {
        Update-LauncherInstall ${function:Receive-WInstall}
        Update-WDevList
        Update-WPlane
        Update-WRa
        $ended = Update-LauncherGame
        if ($ended) {
            Update-WView
            Sync-WFromFile   # B90: the game's PC OPTIONS menu may have changed the file
            Set-WStatus $ended.Status
        }
        $script:LastTickError = ''
    }
    catch {
        $m = $_.Exception.Message
        if ($m -ne $script:LastTickError) { $script:LastTickError = $m; Write-LLog ("ERROR in the timer: $m`r`n" + $_.ScriptStackTrace); Set-WStatus "Something went wrong: $m" }
    }
    $crashedRun = Get-PendingCrashRun
    if ($crashedRun) { Invoke-Handler 'Crash report offer' { param($d) Show-CrashOffer $d } $crashedRun }
}

# ------------------------------------------------------------------ size: the page scales to the screen the window opens on
function Set-WSize([double]$left, [double]$top, [double]$width, [double]$height) {
    $w = $script:W.Win
    $sp = [Windows.SystemParameters]
    $chromeW = 2 * ($sp::ResizeFrameVerticalBorderWidth + 4)
    $chromeH = $sp::WindowCaptionHeight + 2 * ($sp::ResizeFrameHorizontalBorderHeight + 4)
    $scale = [Math]::Max(0.3, [Math]::Min(1.0, [Math]::Min(($width - $chromeW) / 1024, ($height - $chromeH) / 700)))
    $w.MinWidth = 0; $w.MinHeight = 0
    $w.MaxWidth = $width; $w.MaxHeight = $height
    $w.Width = [Math]::Min($width, [Math]::Floor(1024 * $scale + $chromeW)); $w.Height = [Math]::Min($height, [Math]::Floor(700 * $scale + $chromeH))
    $w.MinWidth = [Math]::Min(700, $w.Width); $w.MinHeight = [Math]::Min(500, $w.Height)
    $w.WindowStartupLocation = 'Manual'
    $w.Left = $left + ($width - $w.Width) / 2; $w.Top = $top + ($height - $w.Height) / 2
}
function Set-WSizeToScreen {
    $g = [Drawing.Graphics]::FromHwnd([IntPtr]::Zero)
    try { $d = $g.DpiX / 96.0 } finally { $g.Dispose() }
    $a = [Windows.Forms.Screen]::FromPoint([Windows.Forms.Cursor]::Position).WorkingArea
    Set-WSize ($a.Left / $d) ($a.Top / $d) ($a.Width / $d) ($a.Height / $d)
}

# ------------------------------------------------------------------ build the window, fill it, wire it
function New-LauncherWindow {
    $xaml = [IO.File]::ReadAllText((Join-Path $PSScriptRoot 'launcher_window.xaml'))
    $win = [Windows.Markup.XamlReader]::Parse($xaml)
    Write-LStage 'window layout read'
    $script:W.Win = $win
    $e = @{}
    foreach ($m in [regex]::Matches($xaml, 'x:Name="(\w+)"')) { $n = $m.Groups[1].Value; $o = $win.FindName($n); if ($null -ne $o) { $e[$n] = $o } }
    $script:W.E = $e
    $ver = Get-Latest-Version; if ($ver -eq 'unknown') { $ver = '' }   # a copy without VERSION.txt shows no version
    $win.Title = $(if ($ver) { "Sky Odyssey beta  ($ver)" } else { 'Sky Odyssey beta' })
    $e.tVersion.Text = $ver

    # the route's shape and where the four stops sit on it (parts of its length)
    $script:W.Route = [Windows.Media.PathGeometry]::CreateFromGeometry($e.routeAll.Data)
    $pt = New-Object Windows.Point; $tan = New-Object Windows.Point
    $stops = @()
    foreach ($s in @(@(100, 362), @(214, 268), @(322, 336), @(390, 126))) {
        $best = 0.0; $bd = [double]::MaxValue
        for ($k = 0; $k -le 500; $k++) {
            $script:W.Route.GetPointAtFractionLength($k / 500.0, [ref]$pt, [ref]$tan)
            $d = ($pt.X - $s[0]) * ($pt.X - $s[0]) + ($pt.Y - $s[1]) * ($pt.Y - $s[1])
            if ($d -lt $bd) { $bd = $d; $best = $k / 500.0 }
        }
        $stops += $best
    }
    $script:W.Stops = $stops

    foreach ($id in @($script:WCombos.Keys)) { if ($id -ne 'steamvr') { Set-WList $id } }
    $rt = Get-OpenXrRuntimes
    [void]$e.cmbRt.Items.Add($(if ($rt.SteamVr) { 'SteamVR (found on this PC)' } else { 'SteamVR (not found: install it)' }))
    [void]$e.cmbRt.Items.Add("This PC's default VR runtime")
    $script:W.Desk = Get-DesktopSize
    $sizes = @("$($script:W.Desk.W)x$($script:W.Desk.H)", '1280x720', '1600x900', '1920x1080', '2560x1440', '3840x2160') |
        Sort-Object { [int]($_ -split 'x')[0] }, { [int]($_ -split 'x')[1] } -Descending   # largest first
    foreach ($r in $sizes) {
        $p = $r -split 'x'
        if ([int]$p[0] -le $script:W.Desk.W -and [int]$p[1] -le $script:W.Desk.H -and -not $e.cmbRes.Items.Contains($r)) { [void]$e.cmbRes.Items.Add($r) }
    }

    Write-LStage 'runtimes and desktop size looked up'
    $init = Get-InitialChoices
    $e.txtIso.Text = $init.Iso
    Set-WIsoText 'Not checked yet.' '#45627F'
    $e.swFar.IsChecked = $init.FarLand; $e.swTools.IsChecked = $init.RemoveTools
    switch ($init.Build) { 'vr' { $e.iVr.IsChecked = $true } 'flat' { $e.iFlat.IsChecked = $true } default { $e.iBoth.IsChecked = $true } }
    if ($init.Play -eq 'vr') { $e.cVr.IsChecked = $true; $e.gVr.IsChecked = $true } else { $e.cFlat.IsChecked = $true; $e.gFlat.IsChecked = $true }
    if ($init.Fullscreen) { $e.rbFull.IsChecked = $true } else { $e.rbWin.IsChecked = $true }
    $script:W.FarOk = (Get-LauncherView (Get-WMode)).FarLandOk
    Write-LStage 'install state read'
    Initialize-WControls
    $script:WRa = New-WRaState
    if (Test-WRaOn) { Update-WRaView } else { $e.nAch.Visibility = Show-WWhen $false }
    Sync-WFromFile
    Clear-Dirty
    Write-LStage 'settings and controls filled in'
    [void](Show-WPlaneImage $false)

    # ---- handlers
    foreach ($k in $script:WPages.Keys) { $e[$k].Tag = $k; $e[$k].Add_Checked({ param($s, $a) Invoke-Handler 'Page' { param($n) Show-WPage $n } ([string]$s.Tag) }) }
    foreach ($k in 'cFlat', 'cVr') {
        $e[$k].Add_Checked({ Invoke-Handler 'Play mode' {
            if ((Get-WMode) -eq 'vr') { $script:W.E.gVr.IsChecked = $true } else { $script:W.E.gFlat.IsChecked = $true }
            Update-WView; Sync-WFromFile } })
    }
    foreach ($k in 'gFlat', 'gVr') { $e[$k].Add_Checked({ Invoke-Handler 'Picture side' { Update-WSide } }) }
    foreach ($id in @($script:WCombos.Keys)) {
        $c = $e[$script:WCombos[$id]]; $c.Tag = $id
        $c.Add_SelectionChanged({ param($s, $a) Invoke-Handler 'Option' { param($n) if (-not $script:W.Loading) { Set-Dirty $n; Update-WQuick } } ([string]$s.Tag) })
    }
    foreach ($id in @($script:WSwitches.Keys)) {
        $c = $e[$script:WSwitches[$id]]; $c.Tag = $id
        $c.Add_Click({ param($s, $a) Invoke-Handler 'Option' { param($box)
            $n = [string]$box.Tag
            Set-WOption $n ([string]$script:Choices[$n][$(if ($box.IsChecked) { 1 } else { 0 })][0])
            Set-Dirty $n; Update-WQuick } $s })
    }
    foreach ($id in @($script:WFlags.Keys)) {
        $c = $e[$script:WFlags[$id]]; $c.Tag = $id
        $c.Add_Click({ param($s, $a) Invoke-Handler 'Option' { param($n) Set-Dirty $n; if ($n -eq 'borderless') { Update-WDesk } } ([string]$s.Tag) })
    }
    # the box raises TextChanged late too (when it is first drawn): only a text the program did not put there counts as the player's change
    $e.cmbRes.AddHandler([Windows.Controls.Primitives.TextBoxBase]::TextChangedEvent, [Windows.Controls.TextChangedEventHandler] { Invoke-Handler 'Resolution' { if (-not $script:W.Loading -and $script:W.E.cmbRes.Text -ne $script:W.Res) { Set-Dirty 'res' }; $script:W.Res = $script:W.E.cmbRes.Text; Update-WDesk } })
    $e.rbWin.Add_Checked({ Invoke-Handler 'Window label' { Update-WDesk } })
    $e.rbFull.Add_Checked({ Invoke-Handler 'Window label' { Update-WDesk } })
    $e.qLow.Add_Click({ Invoke-Handler 'Quick choice' { Set-WPreset 'low' } })
    $e.qBal.Add_Click({ Invoke-Handler 'Quick choice' { Set-WPreset 'balanced' } })
    $e.qBest.Add_Click({ Invoke-Handler 'Quick choice' { Set-WPreset 'best' } })

    $e.btnAchLogin.Add_Click({ Invoke-Handler 'Achievements log in' { Start-WRaLogin } })
    $e.pwAch.Add_KeyDown({ param($s, $a) if ($a.Key -eq 'Return') { $a.Handled = $true; Invoke-Handler 'Achievements log in' { Start-WRaLogin } } })
    $e.btnAchLogout.Add_Click({ Invoke-Handler 'Achievements log out' { Start-WRaLogout } })
    $e.btnAchRefresh.Add_Click({ Invoke-Handler 'Achievements refresh' { Start-WRaList } })
    $e.swAchEarn.Add_Click({ Invoke-Handler 'Achievements switch' { Set-WRaAward ([bool]$script:W.E.swAchEarn.IsChecked) } })
    $e.lnkAchWeb.Add_Click({ Invoke-Handler 'Achievements website' { Open-WAchWeb } })

    $e.btnPlay.Add_Click({ Invoke-Handler 'Play' { Start-WPlay } })
    $e.btnBrowse.Add_Click({ Invoke-Handler 'Browse' {
        $d = New-Object Windows.Forms.OpenFileDialog
        $d.Filter = 'Disc image (*.iso)|*.iso|All files|*.*'
        $d.Title = 'Choose your Sky Odyssey (USA) disc image'
        if ($d.ShowDialog((Get-WOwner)) -eq 'OK') { $script:W.E.txtIso.Text = $d.FileName; [void](Test-WIso) } } })
    $e.txtIso.Add_LostKeyboardFocus({ Invoke-Handler 'Disc box' { if (Test-IsoNeedsCheck $script:W.E.txtIso.Text) { [void](Test-WIso) } } })
    $e.btnInstall.Add_Click({ Invoke-Handler 'Install' { Start-WInstall $false } })
    $e.btnFar.Add_Click({ Invoke-Handler 'Build far land' { Start-WInstall $true } })
    $e.btnCancel.Add_Click({ Invoke-Handler 'Cancel' { Stop-WInstall } })
    $e.btnDetails.Add_Click({ Invoke-Handler 'Details' { Show-WLog ($script:W.E.txtLog.Visibility -ne 'Visible') } })

    $e.btnReport.Add_Click({ Invoke-Handler 'Make bug report' { Invoke-ReportFlow '' } })
    $e.btnCopyLog.Add_Click({ Invoke-Handler 'Copy log' {
        $text = Get-DiagnosticText
        [Windows.Forms.Clipboard]::SetText($text)
        Set-WStatus ("The log is copied ({0:N0} characters). Paste it into a message to the tester contact.`r`nThe log file: {1}" -f $text.Length, $script:LogFile) } })
    $e.btnFolder.Add_Click({ Invoke-Handler 'Open install folder' { Start-Process explorer.exe -ArgumentList "`"$Root`"" } })
    $e.btnLogFolder.Add_Click({ Invoke-Handler 'Open log folder' { Start-Process explorer.exe -ArgumentList "`"$($script:LogDir)`"" } })
    $e.btnSavesFolder.Add_Click({ Invoke-Handler 'Open saves folder' { $sv = Join-Path $Root 'saves'; if (-not (Test-Path -LiteralPath $sv)) { [void](New-Item -ItemType Directory -Path $sv) }; Start-Process explorer.exe -ArgumentList "`"$sv`"" } })
    $e.btnOldUi.Add_Click({ Invoke-Handler 'Old window' {
        if (Test-Installing) { return }
        Set-UiChoice 'old'
        $script:W.Result = @{ Ui = 'old'; Why = ''; Button = 'new' }
        $script:W.Win.Close() } })

    $win.Add_Activated({ Invoke-Handler 'Window activated' { if (-not (Test-Installing)) { Sync-WFromFile; if ((Get-WPage) -eq 'nPlay') { Start-WDevList } } } })   # B90: the in-game menu may have changed the file
    $win.Add_Closing({ param($s, $a)
        try {
            if (Test-Installing) {
                if (-not (Confirm-WClose)) { $a.Cancel = $true; return }
                Stop-Child $script:Child; $script:Child = $null
            }
            Stop-WListener
            Stop-WRa
            if ($script:W.Timer) { $script:W.Timer.Stop() }
            if ($script:W.Owner) { $script:W.Owner.ReleaseHandle(); $script:W.Owner = $null }
            Write-LLog 'launcher window closed'
        } catch { Write-LLog "ERROR while closing: $($_.Exception.Message)" } })

    Update-WView
    $st = Get-StartupTexts
    Set-WIdleMap
    Show-WPage $(if ($st.AnyBuilt -and -not $st.Update) { 'nPlay' } else { 'nIns' })
    Set-WStatus $st.Status
    Write-LLog $st.Log
    Write-LStage 'window filled in'
    $win
}

# ------------------------------------------------------------------ test output (SKYO_BETA_GUITEST with SKYO_BETA_GUITEST_UI=new): built, never shown
function Write-WGuiTest {
    $e = $script:W.E
    $vis = { param($c) $c.Visibility -eq 'Visible' }
    Write-Host ("GUITEST: form '{0}' built (new window); Play enabled={1}; Install enabled={2}; iso box='{3}'; runtime choices={4}; status='{5}'" -f $script:W.Win.Title, $e.btnPlay.IsEnabled, $e.btnInstall.IsEnabled, $e.txtIso.Text, $e.cmbRt.Items.Count, $e.tStatus.Text)
    Write-Host ("GUITEST: far land box={0} remove-tools box={1} Build-far-land button visible={2} shadows enabled={3}" -f $e.swFar.IsChecked, $e.swTools.IsChecked, (& $vis $e.btnFar), $e.swShadows.IsEnabled)
    Write-Host ("GUITEST: settings: play={0} fullscreen={1} runtime='{2}' resolution='{3}' hotas={4}" -f (Get-WMode), $e.rbFull.IsChecked, $e.cmbRt.SelectedItem, $e.cmbRes.Text, $e.swHotas.IsChecked); Write-Host ('GUITEST: resolution label: ' + $e.tDesk.Text)
    Write-Host ("GUITEST: tabs: " + ((@($script:WPages.Keys) | Where-Object { & $vis $e[$_] } | ForEach-Object { $e[$_].Content }) -join ', '))
    foreach ($k in @($script:WPages.Keys)) { if ($k -ne 'nCtl' -and (& $vis $e[$k])) { Show-WPage $k; Write-Host ("GUITEST: page {0} opens: {1}" -f $k, (Get-WPage)) } }
    Write-Host ("GUITEST: achievements helper={0} message='{1}'" -f (Test-Path -LiteralPath (Get-RaExe $Root)), $e.tAchMsg.Text)
    Stop-WListener; Stop-WRa; Show-WPage $(if ((Get-StartupTexts).AnyBuilt) { 'nPlay' } else { 'nIns' })
    Write-Host ("GUITEST: update: page={0} button={1} play line='{2}' installed='{3}' map='{4}'" -f (Get-WPage), $e.btnInstall.Content, $e.tState.Text, $e.tInstalled.Text, $e.tStep.Text)
    Write-Host ("GUITEST: window sizes: " + (@($e.cmbRes.Items) -join ' '))
    Write-Host ("GUITEST: play switches: skipintro={0} skipreplay={1}" -f (Get-WOption 'skipintro'), (Get-WOption 'skipreplay'))
    Write-Host ("GUITEST: graphics: " + ((@('far', 'lightning', 'clouds', 'forest', 'smooth', 'ufo', 'shadows', 'cliff', 'texpack', 'discram', 'vrres', 'vrmsaa', 'vraniso', 'flatmsaa', 'flatscale', 'flataniso') | ForEach-Object { "$_=" + (Get-WOption $_) }) -join ' '))
    Set-WSizeToScreen
    $wa = [Windows.Forms.Screen]::FromPoint([Windows.Forms.Cursor]::Position).WorkingArea
    Write-Host ("GUITEST: window {0}x{1} (working area of this screen {2}x{3})" -f $script:W.Win.Width, $script:W.Win.Height, $wa.Width, $wa.Height)
    if ($env:SKYO_BETA_FAIL -eq 'handler') { Invoke-Handler 'Play' { Start-WPlay } }
    if ($env:SKYO_BETA_GUITEST_B2) {   # the window and the in-game menu share one file; the last change wins (B90)
        $sayB = { param($t) Write-Host "B2TEST: $t" }
        $showIni = { param($pat) Get-Content -LiteralPath $IniFile | Where-Object { $_ -match $pat } | ForEach-Object { $_ } }
        & $sayB ("start: far=" + (Get-WOption 'far') + " smooth=" + (Get-WOption 'smooth') + " lightning=" + (Get-WOption 'lightning') + " (play mode " + (Get-WMode) + ")")
        $e.cmbFar.SelectedIndex = 2; $e.cmbLightning.SelectedIndex = 1
        & $sayB ("user changed in the window: dirty = " + (($script:Dirty.Keys | Sort-Object) -join ','))
        $f = Read-SettingsIni $IniFile
        $f.common['SKYO_VR_SMOOTH'] = '1'; $f.common['SKYO_FAR'] = '12000'; $f.common['SKYO_VR_SHADOW_START'] = '1'; Write-SettingsIni $IniFile $f
        Sync-WFromFile
        & $sayB ("after the window is activated: far=" + (Get-WOption 'far') + " (the user's own change stays) smooth=" + (Get-WOption 'smooth') + " shadows=" + (Get-WOption 'shadows') + " (taken from the file)")
        Save-Options $IniFile (Get-WDirtyValues); Clear-Dirty
        & $sayB 'file after Play #1:'; & $showIni 'FAR|SMOOTH|SHADOW_START|LIGHTNING|^\[' | ForEach-Object { & $sayB "   $_" }
        $f = Read-SettingsIni $IniFile; $f.common['SKYO_FAR'] = '0'; $f.common['SKYO_LIGHTNING'] = 'full'; Write-SettingsIni $IniFile $f
        Save-Options $IniFile (Get-WDirtyValues)
        & $sayB 'file after Play #2 (game changes since Play #1 must survive: far=0 lightning=full):'; & $showIni 'FAR|SMOOTH|SHADOW_START|LIGHTNING|^\[' | ForEach-Object { & $sayB "   $_" }
    }
}

# ------------------------------------------------------------------ show it. A failure before the first picture = the old window, in this same start.
# $test: build and fill it, print the facts, never show it.
function Show-NewWindow([bool]$test) {
    $script:W = @{ PlaneShown = $false; PlaneTried = @{}; PlaneProc = $null; PlaneSince = $null; Win = $null; E = $null; Raw = @{}; Loading = $false; Rendered = $false; Fail = ''; Owner = $null; Timer = $null; FarOk = $true; DiscOk = $false
                   MapPos = 0.0; Part = 0.0; Res = ''; Result = @{ Ui = 'exit'; Why = ''; Button = '' } }
    $choices = $script:Choices.Clone()   # the window adds file values and filters the far list; the old window starts from the plain lists
    $script:DlgHost = @{
        Status = { param($t) Set-WStatus $t }
        Mode   = { Get-WMode }
        Owner  = { Get-WOwner }
        Busy   = { param($on) $script:W.Win.Cursor = $(if ($on) { [Windows.Input.Cursors]::Wait } else { $null }); Update-WRender }
        # the new window's own dialogs (launcher_dialogs.ps1); without these the WinForms ones are used
        Report   = { param($u) Show-WReportDialog $u }
        Issue    = { param($d, $noIssue) Show-WIssueDialog $d $noIssue }
        Question = { param($title, $heading, $text) Show-WQuestion $title $heading $text }
    }
    try {
        if (-not $test) { Set-UiStarting }
        if ($env:SKYO_BETA_FAIL -eq 'uikill') { Stop-Process -Id $PID -Force }   # test hook: dies before the first picture
        if ($env:SKYO_BETA_FAIL -eq 'ui') { throw 'forced failure making the new window (SKYO_BETA_FAIL=ui)' }
        Add-Type -AssemblyName PresentationFramework, PresentationCore, WindowsBase
        [Windows.Media.RenderOptions]::ProcessRenderMode = [Windows.Interop.RenderMode]::SoftwareOnly
        Write-LStage 'window libraries (WPF) loaded'
        $win = New-LauncherWindow
        if ($test) { Write-WGuiTest; return $script:W.Result }
        if (-not $script:WHooked) {
            $script:WHooked = $true
            [Windows.Threading.Dispatcher]::CurrentDispatcher.add_UnhandledException({ param($s, $a)
                $a.Handled = $true
                $m = $a.Exception.Message
                Write-LLog ("ERROR (unhandled in the window): $m`r`n" + $a.Exception.StackTrace)
                if (-not $script:W.Rendered) { $script:W.Fail = $m; [void]$script:W.Win.Dispatcher.BeginInvoke([Action] { $script:W.Win.Close() }); return }
                Set-WStatus "Something went wrong: $m`r`nThe details are in the launcher log."
                if (-not $env:SKYO_BETA_NOBOX) { try { [void][Windows.Forms.MessageBox]::Show(("Something went wrong: $m`r`n`r`nThe log file is:`r`n$($script:LogFile)"), 'Sky Odyssey beta', 'OK', 'Error') } catch { } }
            })
        }
        if ($env:SKYO_BETA_FAIL -eq 'uiearly') { $win.Add_Loaded({ throw 'forced failure while the new window loads (SKYO_BETA_FAIL=uiearly)' }) }
        $win.Add_ContentRendered({
            if ($script:W.Rendered -or $script:W.Fail) { return }
            $script:W.Rendered = $true
            Set-UiShown
            Close-Splash
            Write-LStage 'window on screen'
            $w = $script:W.Win
            Write-LLog ("window shown (new) at {0:N0},{1:N0} size {2:N0}x{3:N0}" -f $w.Left, $w.Top, $w.ActualWidth, $w.ActualHeight)
            if ($w.ShowActivated) { $w.Topmost = $true; [void]$w.Activate(); $w.Topmost = $false }
            Set-ConsoleWindow 6
            Start-WDevList
            Start-WPlane
        })
        $script:W.Timer = New-Object Windows.Threading.DispatcherTimer
        $script:W.Timer.Interval = [TimeSpan]::FromMilliseconds(400)
        $script:W.Timer.Add_Tick({ Invoke-WTick })
        $script:W.Timer.Start()
        Set-WSizeToScreen
        [void]$win.ShowDialog()
    }
    catch {
        Write-LLog ("ERROR in the new window: $($_.Exception.Message)`r`n" + $_.ScriptStackTrace)
        if ($script:W.Rendered) { throw }
        $script:W.Fail = $_.Exception.Message
    }
    finally {
        Close-Splash
        Stop-WListener
        Stop-WRa
        if ($script:W.Timer) { $script:W.Timer.Stop() }
        $script:Choices = $choices
    }
    if ($script:W.Fail) {
        if (-not $test) { Add-UiFailure }
        return @{ Ui = 'old'; Why = "The new window could not start ($($script:W.Fail)), so this is the old one."; Button = 'retry' }
    }
    $script:W.Result
}
