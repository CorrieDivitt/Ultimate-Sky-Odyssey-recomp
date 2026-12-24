# Sky Odyssey beta launcher: the Achievements tab of the new window (page in launcher_window.xaml). Dot-sourced by launcher_wpf.ps1; only functions here.
# All talk with retroachievements.org is done by skyo_ra.exe (src\ra, built by the install), one short run at a time, in its own process, so the
# window never waits for the network. The launcher only reads its one line of answer and the list it writes into <install>\ra.
# The website is contacted only when the player presses Log in (which also fetches the list) or Refresh; opening the tab shows the saved list.
# "Earn achievements while playing" (launcher_state.txt raaward, off by default) is for the game: New-GameLaunch hands it the switch (B166).
# The password goes to that program on its standard input and nowhere else; the login token it keeps is encrypted (current Windows user).
# NEVER write the user name, the password or a server's message into the log. SKYO_BETA_ACHIEVEMENTS=0: no tab. Plain ASCII.

function Test-WRaOn { Test-BetaSwitch 'SKYO_BETA_ACHIEVEMENTS' }

# the game's page on the website, for someone who is not logged in: opened in their own browser, and only when they click the link
function Open-WAchWeb {
    Write-LLog 'achievements: the website link was clicked'
    Start-Process 'https://retroachievements.org/game/22607'
}

function New-WRaState { @{ Started = $false; Proc = $null; Cmd = ''; Since = $null; LoggedIn = $false; User = ''; List = $null; Problem = ''; Info = '' } }

function Get-WRaDir { Join-Path $Root 'ra' }

function Get-WRaDisc {
    $all = @(Get-PlaneDiscs $Root)
    if ($all.Count) { return $all[0] }
    $iso = [string]$State.iso
    if ($iso -and (Test-Path -LiteralPath $iso -PathType Leaf)) { return $iso }
    ''
}

# the list the helper wrote last (also used when the server cannot be reached); $null = none
function Read-WRaList {
    $f = Join-Path (Get-WRaDir) 'list.json'
    if (-not (Test-Path -LiteralPath $f)) { return $null }
    try { [IO.File]::ReadAllText($f, [Text.Encoding]::UTF8) | ConvertFrom-Json } catch { Write-LLog 'achievements: the saved list could not be read'; $null }
}

function Stop-WRa {
    if (-not $script:WRa -or -not $script:WRa.Proc) { return }
    try { if (-not $script:WRa.Proc.HasExited) { $script:WRa.Proc.Kill(); [void]$script:WRa.Proc.WaitForExit(3000) } } catch { }
    $script:WRa.Proc = $null; $script:WRa.Cmd = ''
}

# $cmd = status | login | list | logout. $inputBytes = what goes to standard input (login only).
function Start-WRa([string]$cmd, [byte[]]$inputBytes = $null) {
    $ra = $script:WRa
    if ($ra.Proc) { return }
    $psi = New-Object Diagnostics.ProcessStartInfo
    $psi.FileName = Get-RaExe $Root
    $psi.Arguments = "$cmd --root `"$Root`""
    if ($cmd -eq 'list') { $psi.Arguments += " --iso `"$(Get-WRaDisc)`"" }
    $psi.UseShellExecute = $false; $psi.CreateNoWindow = $true
    $psi.RedirectStandardInput = $true; $psi.RedirectStandardOutput = $true
    $psi.StandardOutputEncoding = [Text.Encoding]::UTF8
    try {
        $p = [Diagnostics.Process]::Start($psi)
        if ($inputBytes) { $p.StandardInput.BaseStream.Write($inputBytes, 0, $inputBytes.Length); $p.StandardInput.BaseStream.Flush() }
        $p.StandardInput.BaseStream.Close()
        $ra.Proc = $p; $ra.Cmd = $cmd; $ra.Since = [DateTime]::UtcNow
    }
    catch {
        Write-LLog "achievements: the helper did not start ($($_.Exception.GetType().Name))"
        $ra.Problem = 'The achievements helper could not be started. Your antivirus may have stopped it.'
    }
    Update-WRaView
}

# ---- what the page asks for
function Open-WAch {   # the tab was opened
    $ra = $script:WRa
    if (-not (Test-Path -LiteralPath (Get-RaExe $Root))) { $ra.Started = $false; Update-WRaView; return }
    if (-not $ra.Started -and -not (Test-Installing)) { $ra.Started = $true; Start-WRa 'status' }
    Update-WRaView
}
function Start-WRaList {
    $ra = $script:WRa
    if (-not (Get-WRaDisc)) { $ra.Problem = 'Choose your disc image on the Install tab first: the set is found from the disc.'; Update-WRaView; return }
    $ra.Problem = ''
    Start-WRa 'list'
}
function Start-WRaLogin {
    $e = $script:W.E
    $ra = $script:WRa
    if ($ra.Proc -or (Test-Installing) -or -not (Test-Path -LiteralPath (Get-RaExe $Root))) { return }
    $user = $e.txtAchUser.Text.Trim()
    $secret = $e.pwAch.SecurePassword
    if (-not $user -or -not $secret.Length) { $ra.Problem = 'Type your user name and your password.'; Update-WRaView; return }
    $chars = New-Object char[] $secret.Length
    $ptr = [Runtime.InteropServices.Marshal]::SecureStringToGlobalAllocUnicode($secret)
    try { [Runtime.InteropServices.Marshal]::Copy($ptr, $chars, 0, $chars.Length) }
    finally { [Runtime.InteropServices.Marshal]::ZeroFreeGlobalAllocUnicode($ptr) }
    $u = [Text.Encoding]::UTF8.GetBytes($user + "`n")
    $pw = [Text.Encoding]::UTF8.GetBytes($chars)
    [Array]::Clear($chars, 0, $chars.Length)
    $bytes = New-Object byte[] ($u.Length + $pw.Length + 1)
    [Array]::Copy($u, 0, $bytes, 0, $u.Length)
    [Array]::Copy($pw, 0, $bytes, $u.Length, $pw.Length)
    $bytes[$bytes.Length - 1] = 10
    [Array]::Clear($pw, 0, $pw.Length)
    $e.pwAch.Clear()
    $ra.Problem = ''
    try { Start-WRa 'login' $bytes } finally { [Array]::Clear($bytes, 0, $bytes.Length) }
}
function Set-WRaAward([bool]$on) {
    $State.raaward = $(if ($on) { '1' } else { '0' }); Save-State $State
    Write-LLog ('achievements: earning while playing switched ' + $(if ($on) { 'ON' } else { 'OFF' }))
    Update-WRaView
}
function Start-WRaLogout {
    if (Test-GameRunning) {   # the running game has the login already
        $script:WRa.Problem = 'The game is running and stays logged in until you close it. Close the game, then log out.'
        Update-WRaView; return
    }
    Stop-WRa
    if ([string]$State.raaward -eq '1') { Set-WRaAward $false }   # it needs a login
    $script:WRa.Problem = ''
    Start-WRa 'logout'
}

# ---- the helper has finished (called by the window's timer)
function Update-WRa {
    $ra = $script:WRa
    if (-not $ra -or -not $ra.Proc) { return }
    $p = $ra.Proc
    if (-not $p.HasExited) {
        if (([DateTime]::UtcNow - $ra.Since).TotalSeconds -lt 120) { return }
        Stop-WRa
        Write-LLog 'achievements: stopped after two minutes without an answer'
        $ra.Problem = 'RetroAchievements did not answer in time.'
        Update-WRaView
        return
    }
    $cmd = $ra.Cmd
    $ra.Proc = $null; $ra.Cmd = ''
    $r = $null
    try { $r = ([string]$p.StandardOutput.ReadToEnd()) | ConvertFrom-Json } catch { }
    if (-not $r) {
        Write-LLog "achievements: $cmd ended with exit code $($p.ExitCode) and no answer"
        $ra.Problem = 'The achievements helper stopped without an answer.'
        Update-WRaView
        return
    }
    Write-LLog ("achievements: $cmd " + $(if ($r.ok) { 'ok' } else { "failed ($($r.code))" }) + $(if ($cmd -eq 'list' -and $r.ok) { ": $($r.count) rows, $($r.earned) earned" } else { '' }))
    $ra.LoggedIn = [bool]$r.loggedIn
    if ($r.user) { $ra.User = [string]$r.user }
    if (-not $ra.LoggedIn) { $ra.User = ''; $ra.List = $null; $ra.Info = '' }
    $switchedOff = (-not $ra.LoggedIn -or $r.code -eq 'expired') -and [string]$State.raaward -eq '1'   # no working login: the switch goes off
    if ($switchedOff) { Set-WRaAward $false }
    switch ($cmd) {
        'status' { if ($ra.LoggedIn) { $ra.List = Read-WRaList; Show-WRaRows } }   # the saved list only: nobody is contacted
        'login' {
            if ($r.ok) { $ra.List = $null; Show-WRaRows; Start-WRaList }
            elseif ($r.code -eq 'bad_login') { $ra.Problem = $(if ($r.message) { [string]$r.message } else { 'That user name and password were not accepted.' }) }
            elseif ($r.code -eq 'offline') { $ra.Problem = 'Could not reach RetroAchievements. Check your internet connection and try again.' }
            else { $ra.Problem = "Logging in did not work. $($r.message)" }
        }
        'list' {
            if ($r.ok) { $ra.List = Read-WRaList; $ra.Problem = ''; Show-WRaRows }
            elseif ($r.code -eq 'offline') { $ra.Problem = 'Could not reach RetroAchievements.' }
            elseif ($r.code -eq 'expired') { $ra.Problem = [string]$r.message; Show-WRaRows }
            else { $ra.Problem = "The list could not be fetched. $($r.message)" }
        }
        'logout' { if (-not $r.ok) { $ra.Problem = [string]$r.message } ; Show-WRaRows }
    }
    if ($switchedOff -and $cmd -ne 'logout') { $ra.Problem = "$($ra.Problem) Earning achievements was switched off.".Trim() }
    Update-WRaView
}

# ---- drawing
function Update-WRaView {
    $e = $script:W.E
    $ra = $script:WRa
    $have = Test-Path -LiteralPath (Get-RaExe $Root)
    $busy = [bool]$ra.Proc
    $in = $have -and $ra.LoggedIn
    $e.pAchLogin.Visibility = Show-WWhen (-not $in)
    $e.pAchUser.Visibility = Show-WWhen $in
    $e.pAchOut.Visibility = Show-WWhen (-not $in)
    $e.pAchIn.Visibility = Show-WWhen $in
    $can = $have -and -not $busy -and -not (Test-Installing)
    $e.txtAchUser.IsEnabled = $can; $e.pwAch.IsEnabled = $can; $e.btnAchLogin.IsEnabled = $can
    $e.btnAchRefresh.IsEnabled = $can
    $e.tAchUser.Text = $ra.User
    $on = [string]$State.raaward -eq '1'
    $e.swAchEarn.IsChecked = $on
    $st = Get-InstallState $Root
    $missing = @(@($Beta.VrGame, $Beta.FlatGame) | Where-Object { (Test-Path -LiteralPath (Join-Path $st.Pnr "build\native-$_\ps2run.exe")) -and -not (Test-RaInGame $st.Pnr $_) })
    $e.tAchGame.Text = $(if ($missing.Count) { 'The installed game was built without achievements. Press UPDATE on the Install tab.' } elseif ($script:RaUnsentNote) { $script:RaUnsentNote } else { '' })
    $e.tAchGame.Visibility = Show-WWhen ($e.tAchGame.Text -ne '')
    $doing = @{ login = 'Signing in...'; list = 'Fetching the list...'; logout = 'Signing out...'; status = '' }
    $note = $(if ($busy) { [string]$doing[$ra.Cmd] } else { $ra.Problem })
    if (-not $have) { $note = 'The achievements part is not built on this PC yet. Press UPDATE (or INSTALL) on the Install tab. The game itself does not need it.' }
    $e.tAchMsg.Text = $note
    $e.tAchMsg.Foreground = Get-WBrush $(if ($ra.Problem -and -not $busy) { '#A8321C' } else { '#0E2A47' })
    $e.tAchMsg.Visibility = Show-WWhen ($note -ne '')
    if ($in) {
        $l = $ra.List
        if ($l) {
            $items = @($l.items)
            $earned = @($items | Where-Object { $_.softcore -or $_.hardcore }).Count
            $e.tAchCount.Text = "$earned of $($items.Count) earned"
            $when = (New-Object DateTime 1970, 1, 1, 0, 0, 0, ([DateTimeKind]::Utc)).AddSeconds([double]$l.fetched).ToLocalTime()
            $e.tAchWhen.Text = "List fetched $($when.ToString('yyyy-MM-dd HH:mm'))." + $(if ($l.notice) { "  $($l.notice)" } else { '' })
        }
        else { $e.tAchCount.Text = $(if ($busy) { '' } else { 'No list yet' }); $e.tAchWhen.Text = $(if ($busy) { '' } else { 'Press Refresh to fetch it from retroachievements.org.' }) }
    }
}

# one row: icon, name, description; grey until earned, in colour (and marked "Earned") when earned in either mode
function New-WRaRow($item) {
    $got = [bool]($item.softcore -or $item.hardcore)
    $box = New-Object Windows.Controls.Border
    $box.CornerRadius = New-Object Windows.CornerRadius 10
    $box.Padding = New-Object Windows.Thickness 10, 8, 12, 8
    $box.Margin = New-Object Windows.Thickness 0, 0, 6, 6
    $box.BorderThickness = New-Object Windows.Thickness 1.5
    $box.Background = Get-WBrush $(if ($got) { '#FFFFFF' } else { '#EDF1F4' })
    $box.BorderBrush = Get-WBrush $(if ($got) { '#1470C8' } else { '#DCE3E9' })
    $grid = New-Object Windows.Controls.Grid
    foreach ($w in 60, -1, 92) {
        $c = New-Object Windows.Controls.ColumnDefinition
        $c.Width = $(if ($w -lt 0) { New-Object Windows.GridLength 1, ([Windows.GridUnitType]::Star) } else { New-Object Windows.GridLength $w })
        $grid.ColumnDefinitions.Add($c)
    }
    $img = New-Object Windows.Controls.Image
    $img.Width = 48; $img.Height = 48; $img.HorizontalAlignment = 'Left'; $img.VerticalAlignment = 'Center'
    [Windows.Media.RenderOptions]::SetBitmapScalingMode($img, [Windows.Media.BitmapScalingMode]::HighQuality)
    $file = ''
    if ($item.badge -and [string]$item.badge -match '^\w+\.png$') { $file = Join-Path (Get-WRaDir) "badges\$($item.badge)" }
    if ($file -and (Test-Path -LiteralPath $file)) {
        try {
            $b = New-Object Windows.Media.Imaging.BitmapImage
            $b.BeginInit(); $b.CacheOption = 'OnLoad'; $b.UriSource = New-Object Uri($file); $b.EndInit()
            if ($got) { $img.Source = $b }
            else { $img.Source = New-Object Windows.Media.Imaging.FormatConvertedBitmap($b, [Windows.Media.PixelFormats]::Gray8, $null, 0); $img.Opacity = 0.7 }
        } catch { }
    }
    if ($img.Source) { [void]$grid.Children.Add($img) }
    else {   # no icon (yet, or it cannot be read): a plain grey square with a question mark
        $ph = New-Object Windows.Controls.Border
        $ph.Width = 48; $ph.Height = 48; $ph.HorizontalAlignment = 'Left'; $ph.CornerRadius = New-Object Windows.CornerRadius 6
        $ph.Background = Get-WBrush '#D5DBE1'
        $q = New-Object Windows.Controls.TextBlock
        $q.Text = '?'; $q.FontSize = 24; $q.FontWeight = 'Bold'; $q.HorizontalAlignment = 'Center'; $q.VerticalAlignment = 'Center'
        $q.Foreground = Get-WBrush '#7A8692'
        $ph.Child = $q
        [void]$grid.Children.Add($ph)
    }
    $text = New-Object Windows.Controls.StackPanel
    $text.VerticalAlignment = 'Center'; $text.Margin = New-Object Windows.Thickness 0, 0, 12, 0
    [Windows.Controls.Grid]::SetColumn($text, 1)
    $t = New-Object Windows.Controls.TextBlock
    $t.Text = [string]$item.title; $t.FontSize = 15; $t.FontWeight = 'Bold'; $t.TextWrapping = 'Wrap'
    $t.Foreground = Get-WBrush $(if ($got) { '#0F3F9A' } else { '#5F6B77' })
    $d = New-Object Windows.Controls.TextBlock
    $d.Text = [string]$item.description; $d.FontSize = 13; $d.TextWrapping = 'Wrap'
    $d.Foreground = Get-WBrush $(if ($got) { '#0E2A47' } else { '#66717D' })
    [void]$text.Children.Add($t); [void]$text.Children.Add($d)
    [void]$grid.Children.Add($text)
    $side = New-Object Windows.Controls.StackPanel
    $side.VerticalAlignment = 'Center'
    [Windows.Controls.Grid]::SetColumn($side, 2)
    if ($got) {
        $pill = New-Object Windows.Controls.Border
        $pill.Background = Get-WBrush '#1F7A39'; $pill.CornerRadius = New-Object Windows.CornerRadius 9; $pill.HorizontalAlignment = 'Right'
        $pill.Padding = New-Object Windows.Thickness 10, 1, 10, 2; $pill.Margin = New-Object Windows.Thickness 0, 0, 0, 3
        $pt = New-Object Windows.Controls.TextBlock
        $pt.Text = 'Earned'; $pt.FontSize = 12; $pt.FontWeight = 'Bold'; $pt.Foreground = Get-WBrush '#FFFFFF'
        $pill.Child = $pt
        [void]$side.Children.Add($pill)
    }
    $n = New-Object Windows.Controls.TextBlock
    $n.Text = "$($item.points) points"; $n.FontSize = 12; $n.HorizontalAlignment = 'Right'
    $n.Foreground = Get-WBrush $(if ($got) { '#0E2A47' } else { '#66717D' })
    [void]$side.Children.Add($n)
    [void]$grid.Children.Add($side)
    $box.Child = $grid
    $box
}
function Show-WRaRows {
    $e = $script:W.E
    $e.spAch.Children.Clear()
    if ($script:WRa.List) { foreach ($i in @($script:WRa.List.items)) { [void]$e.spAch.Children.Add((New-WRaRow $i)) } }
    $e.svAch.ScrollToTop()
}
