# Sky Odyssey beta launcher: the new window's dialogs (bug report, "your report is saved", questions) as WPF windows. Dot-sourced by launcher_wpf.ps1.
# The WinForms dialogs of SkyOdysseyBeta.ps1 stay the model: the report window and the "saved" window are built there as before (never shown) and
# these windows only mirror them, so fields, checks, words, the report zip and the issue link are the same. If one of these cannot be shown, the
# WinForms one is used. Plain ASCII.

# the screen space a dialog may take (device independent units)
function Get-WWorkArea { $a = [Windows.SystemParameters]::WorkArea; @{ W = $a.Width; H = $a.Height } }
# called with every dialog just before it is shown (the tests replace it)
function Initialize-WDialog($dlg) { }

# a dialog window in the look of the main one: a blue band, a white body that scrolls when the screen is small, the buttons always in view
function New-WDialog([string]$title, [string]$heading, [double]$width, [string]$body, [string]$foot) {
    $xaml = @"
<Window xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"
        FontFamily="Segoe UI" Background="#F6FBFF" UseLayoutRounding="True" ShowInTaskbar="False" ResizeMode="NoResize" SizeToContent="Height" WindowStartupLocation="CenterOwner">
  <DockPanel>
    <Border DockPanel.Dock="Top" Background="#0F3F9A" Padding="20,9"><TextBlock x:Name="tHead" Style="{DynamicResource H}" TextWrapping="Wrap"/></Border>
    <Border DockPanel.Dock="Bottom" Padding="20,12" BorderBrush="#CFE4F4" BorderThickness="0,1,0,0" Background="White">$foot</Border>
    <ScrollViewer VerticalScrollBarVisibility="Auto" HorizontalScrollBarVisibility="Disabled" Focusable="False"><StackPanel Margin="20,14,20,14">$body</StackPanel></ScrollViewer>
  </DockPanel>
</Window>
"@
    $dlg = [Windows.Markup.XamlReader]::Parse($xaml)
    $dlg.Resources = $script:W.Win.Resources
    $dlg.Title = $title
    $dlg.FindName('tHead').Text = $heading
    $wa = Get-WWorkArea
    $dlg.Width = [Math]::Min($width, $wa.W - 10)
    $dlg.MaxHeight = [Math]::Max(200, $wa.H - 10)
    if ($script:W.Rendered -and $script:W.Win.IsVisible) { $dlg.Owner = $script:W.Win } else { $dlg.WindowStartupLocation = 'CenterScreen' }
    $dlg
}
function Show-WDialog($dlg) {
    Initialize-WDialog $dlg
    [bool]$dlg.ShowDialog()
}

# a yes / no question. $false for No, Esc and the window's cross.
function Show-WQuestion([string]$title, [string]$heading, [string]$text) {
    try {
        $dlg = New-WDialog $title $heading 460 '<TextBlock x:Name="tText" FontSize="14" TextWrapping="Wrap"/>' '<StackPanel Orientation="Horizontal" HorizontalAlignment="Right"><Button x:Name="btnYes" Style="{DynamicResource Primary}" Content="Yes" MinWidth="96"/><Button x:Name="btnNo" Style="{DynamicResource Plain}" Content="No" MinWidth="96" Margin="8,0,0,0" IsCancel="True"/></StackPanel>'
        $dlg.FindName('tText').Text = $text
        $dlg.FindName('btnYes').Tag = $dlg
        $dlg.FindName('btnYes').Add_Click({ param($s, $a) $s.Tag.DialogResult = $true })
        return (Show-WDialog $dlg)
    }
    catch {
        Write-LLog ("ERROR: the question window could not be shown, the plain box is used: $($_.Exception.Message)`r`n" + $_.ScriptStackTrace)
        return ([Windows.MessageBox]::Show($script:W.Win, $text, 'Sky Odyssey beta', 'YesNo', 'Question') -eq 'Yes')
    }
}

# ------------------------------------------------------------------ the bug report: $u = New-ReportForm's table (built, never shown)
function Select-WReportPictures {
    $d = New-Object Windows.Forms.OpenFileDialog
    $d.Filter = 'Pictures (*.png;*.jpg;*.jpeg)|*.png;*.jpg;*.jpeg'
    $d.Multiselect = $true
    $d.Title = 'Choose pictures for the report'
    if ($d.ShowDialog((Get-WOwner)) -eq 'OK') { $d.FileNames }
}
# what the model says -> the window
function Sync-WReport {
    $r = $script:WRep; $u = $r.U; $v = $r.V
    $was = $r.Loading; $r.Loading = $true
    try {
        if ($v.lstRun.SelectedIndex -ne $u.lstRun.SelectedIndex) { $v.lstRun.SelectedIndex = $u.lstRun.SelectedIndex; if ($v.lstRun.SelectedIndex -ge 0) { $v.lstRun.ScrollIntoView($v.lstRun.SelectedItem) } }
        if ($u.cmbMoment) { $v.cmbMoment.SelectedIndex = $u.cmbMoment.SelectedIndex }
        if ($u.chkPrivate) { $v.chkPrivate.IsChecked = $u.chkPrivate.Checked; $v.chkPrivate.IsEnabled = $u.chkPrivate.Enabled; $v.tPrivate.Opacity = $(if ($u.chkPrivate.Enabled) { 1 } else { 0.55 }) }
        $v.cmbMode.SelectedIndex = $u.cmbMode.SelectedIndex
        $v.cmbOften.SelectedIndex = $u.cmbOften.SelectedIndex
        $v.lstPic.Items.Clear(); foreach ($i in $u.lstPic.Items) { [void]$v.lstPic.Items.Add([string]$i) }
        $v.lblPic.Text = $u.lblPic.Text
        $v.lblPic.Visibility = Show-WWhen ($u.lblPic.Text -ne '')
        $v.tNoPic.Visibility = Show-WWhen ($u.lstPic.Items.Count -eq 0)
        $v.btnRemove.IsEnabled = ($u.lstPic.Items.Count -gt 0)
    }
    finally { $r.Loading = $was }
}
# $true = "Make report"; the answers are then in $u
function Show-WReportDialog($u) {
    $moments = [bool]$u.cmbMoment
    $body = @'
<StackPanel x:Name="pRun"><TextBlock Style="{DynamicResource L}" FontSize="14" Text="Which start of the game is the report about?"/>
  <ListBox x:Name="lstRun" Height="92" Style="{DynamicResource List}" FontFamily="Consolas" Margin="0,4,0,10"/></StackPanel>
'@
    if ($moments) { $body += @'
<TextBlock Style="{DynamicResource L}" FontSize="14" Text="Add a moment you marked in the game with F9 (VR: Shift+F9):"/>
<ComboBox x:Name="cmbMoment" Style="{DynamicResource Drop}" Margin="0,4,0,8"/>
'@ }
    if ($u.chkPrivate) { $body += @'
<DockPanel Margin="0,0,0,8"><CheckBox x:Name="chkPrivate" DockPanel.Dock="Left" Style="{DynamicResource Switch}" VerticalAlignment="Top" Margin="0,2,10,0"/>
  <StackPanel x:Name="tPrivate"><TextBlock Style="{DynamicResource L}" FontSize="14" Text="Also make a private zip with the quick save of this moment"/>
    <TextBlock Style="{DynamicResource S}" FontSize="12" Text="It contains your memory card and parts of the game. It stays on your PC: do not attach it to the public issue. Send it to the developer only if asked."/></StackPanel></DockPanel>
'@ }
    $body += @'
<TextBlock Style="{DynamicResource L}" FontSize="14" Text="What happened? (optional)"/>
<TextBox x:Name="txtHappened" Style="{DynamicResource Area}" Height="66" Margin="0,4,0,8"/>
<TextBlock Style="{DynamicResource L}" FontSize="14" Text="What did you expect? (optional)"/>
<TextBox x:Name="txtExpected" Style="{DynamicResource Area}" Height="48" Margin="0,4,0,10"/>
<Grid Margin="0,0,0,10"><Grid.ColumnDefinitions><ColumnDefinition Width="Auto"/><ColumnDefinition/><ColumnDefinition Width="Auto"/><ColumnDefinition/></Grid.ColumnDefinitions>
  <TextBlock Style="{DynamicResource L}" FontSize="14" Text="How often?" VerticalAlignment="Center" Margin="0,0,8,0"/><ComboBox x:Name="cmbOften" Grid.Column="1" Style="{DynamicResource Drop}" Margin="0,0,16,0"/>
  <TextBlock Grid.Column="2" Style="{DynamicResource L}" FontSize="14" Text="Played in:" VerticalAlignment="Center" Margin="0,0,8,0"/><ComboBox x:Name="cmbMode" Grid.Column="3" Style="{DynamicResource Drop}"/></Grid>
<TextBlock Style="{DynamicResource L}" FontSize="14" Text="Pictures (optional: .png or .jpg, up to 5, 20 MB together)"/>
<DockPanel Margin="0,4,0,0"><StackPanel DockPanel.Dock="Right" Margin="8,0,0,0"><Button x:Name="btnAdd" Style="{DynamicResource Plain}" Content="Add..." Width="100"/><Button x:Name="btnRemove" Style="{DynamicResource Plain}" Content="Remove" Width="100" Margin="0,6,0,0"/></StackPanel>
  <Grid><ListBox x:Name="lstPic" Height="70" Style="{DynamicResource List}"/><TextBlock x:Name="tNoPic" Style="{DynamicResource S}" Text="No pictures added." HorizontalAlignment="Center" VerticalAlignment="Center" IsHitTestVisible="False"/></Grid></DockPanel>
<TextBlock x:Name="lblPic" Style="{DynamicResource S}" Foreground="#A8321C" Margin="0,4,0,0" Visibility="Collapsed"/>
'@
    $foot = '<DockPanel><Button x:Name="btnCancel" DockPanel.Dock="Right" Style="{DynamicResource Plain}" Content="Cancel" MinWidth="100" Margin="8,0,0,0" IsCancel="True" VerticalAlignment="Center"/><Button x:Name="btnOk" DockPanel.Dock="Right" Style="{DynamicResource Primary}" Content="Make report" MinWidth="120" VerticalAlignment="Center"/><TextBlock Style="{DynamicResource S}" FontSize="12" Margin="0,0,14,0" VerticalAlignment="Center" Text="This makes a zip file on your PC with these answers and the logs. Nothing is sent. Pictures go in as they are: look at them before you share the zip."/></DockPanel>'
    $dlg = New-WDialog $u.Form.Text 'Make a bug report' 660 $body $foot
    $v = @{}
    foreach ($n in 'pRun', 'lstRun', 'cmbMoment', 'chkPrivate', 'tPrivate', 'txtHappened', 'txtExpected', 'cmbOften', 'cmbMode', 'lstPic', 'tNoPic', 'lblPic', 'btnAdd', 'btnRemove', 'btnOk', 'btnCancel') { $v[$n] = $dlg.FindName($n) }
    $script:WRep = @{ U = $u; V = $v; Dlg = $dlg; Loading = $true }
    $v.pRun.Visibility = Show-WWhen (Test-BetaSwitch 'SKYO_BETA_REPORT_RUNPICK')
    foreach ($i in $u.lstRun.Items) { [void]$v.lstRun.Items.Add([string]$i) }
    $v.lstRun.IsEnabled = ($u.Runs.Count -gt 0)
    if ($moments) { foreach ($i in $u.cmbMoment.Items) { [void]$v.cmbMoment.Items.Add([string]$i) } }
    foreach ($i in $u.cmbOften.Items) { [void]$v.cmbOften.Items.Add([string]$i) }
    foreach ($i in $u.cmbMode.Items) { [void]$v.cmbMode.Items.Add([string]$i) }
    foreach ($t in $v.txtHappened, $v.txtExpected) { $t.MaxLength = 4000 }
    $v.txtHappened.Text = $u.txtHappened.Text; $v.txtExpected.Text = $u.txtExpected.Text
    Sync-WReport
    $script:WRep.Loading = $false

    $v.lstRun.Add_SelectionChanged({ Invoke-Handler 'Start list' { if ($script:WRep.Loading) { return }; $script:WRep.U.lstRun.SelectedIndex = $script:WRep.V.lstRun.SelectedIndex; Sync-WReport } })
    if ($moments) { $v.cmbMoment.Add_SelectionChanged({ Invoke-Handler 'Moment' { if ($script:WRep.Loading) { return }; $u = $script:WRep.U; $u.MomentTouched = $true; $u.cmbMoment.SelectedIndex = $script:WRep.V.cmbMoment.SelectedIndex; Update-PrivateBox; Sync-WReport } }) }
    if ($u.chkPrivate) { $v.chkPrivate.Add_Click({ Invoke-Handler 'Private zip' { $script:WRep.U.chkPrivate.Checked = [bool]$script:WRep.V.chkPrivate.IsChecked } }) }
    $v.cmbMode.Add_SelectionChanged({ Invoke-Handler 'Played in' { if ($script:WRep.Loading) { return }; $u = $script:WRep.U; $u.ModeTouched = $true; $u.cmbMode.SelectedIndex = $script:WRep.V.cmbMode.SelectedIndex } })
    $v.cmbOften.Add_SelectionChanged({ Invoke-Handler 'How often' { if ($script:WRep.Loading) { return }; $script:WRep.U.cmbOften.SelectedIndex = $script:WRep.V.cmbOften.SelectedIndex } })
    $v.btnAdd.Add_Click({ Invoke-Handler 'Add pictures' { $p = @(Select-WReportPictures); if ($p.Count) { Add-ReportPictures $p; Sync-WReport } } })
    $v.btnRemove.Add_Click({ Invoke-Handler 'Remove picture' {
        $u = $script:WRep.U
        $i = $script:WRep.V.lstPic.SelectedIndex
        if ($i -ge 0) { $u.Form.Tag.RemoveAt($i); $u.lstPic.Items.RemoveAt($i); $u.lblPic.Text = ''; Sync-WReport } } })
    $v.btnOk.Add_Click({ Invoke-Handler 'Make report' {
        $u = $script:WRep.U
        $u.txtHappened.Text = $script:WRep.V.txtHappened.Text; $u.txtExpected.Text = $script:WRep.V.txtExpected.Text
        $script:WRep.Dlg.DialogResult = $true } })
    try { return (Show-WDialog $dlg) } finally { $script:WRep = $null }
}

# ------------------------------------------------------------------ "your report is saved": $d = New-IssueForm's table (built, never shown)
function Show-WIssueDialog($d, [bool]$noIssue) {
    $labels = @($d.Form.Controls | Where-Object { $_ -is [Windows.Forms.Label] } | ForEach-Object { $_.Text })
    $body = '<TextBox x:Name="box" Style="{DynamicResource Path}"/><TextBlock x:Name="t1" FontSize="14" TextWrapping="Wrap" Margin="0,12,0,0"/>' +
        '<Border x:Name="pPriv" Margin="0,12,0,0" Padding="12,10" CornerRadius="8" Background="#FBE9E6" Visibility="Collapsed"><StackPanel><TextBlock x:Name="t2" FontSize="13" FontWeight="SemiBold" Foreground="#A8321C" TextWrapping="Wrap"/><TextBox x:Name="pbox" Style="{DynamicResource Path}" Margin="0,8,0,0" Visibility="Collapsed"/></StackPanel></Border>'
    $foot = '<DockPanel LastChildFill="False"><Button x:Name="btnPriv" DockPanel.Dock="Left" Style="{DynamicResource Plain}" Content="Open private folder" Visibility="Collapsed"/><Button x:Name="btnClose" DockPanel.Dock="Right" Style="{DynamicResource Plain}" Content="Close" MinWidth="100" Margin="8,0,0,0" IsCancel="True"/><Button x:Name="btnOpen" DockPanel.Dock="Right" Style="{DynamicResource Primary}" Content="Open GitHub issue page"/></DockPanel>'
    $dlg = New-WDialog $d.Form.Text 'Your report is saved' 600 $body $foot
    $dlg.Topmost = $true
    $dlg.FindName('box').Text = $d.Box.Text
    $dlg.FindName('t1').Text = $labels[0]
    if ($labels.Count -gt 1) { $dlg.FindName('pPriv').Visibility = 'Visible'; $dlg.FindName('t2').Text = $labels[1] }
    $open = $dlg.FindName('btnOpen'); $open.Tag = [string]$d.Open.Tag
    if ($noIssue) { $open.Visibility = 'Collapsed' }
    $open.Add_Click({ param($s, $e) Invoke-Handler 'Open GitHub issue page' { param($u) Start-WTarget $u } ([string]$s.Tag) })
    if ($d.PrivateBox) {
        $p = $dlg.FindName('pbox'); $p.Text = $d.PrivateBox.Text; $p.Visibility = 'Visible'
        $b = $dlg.FindName('btnPriv'); $b.Visibility = 'Visible'; $b.Tag = [string]$d.PrivateOpen.Tag
        $b.Add_Click({ param($s, $e) Invoke-Handler 'Open private folder' { param($p) Start-Process explorer.exe -ArgumentList "/select,`"$p`"" } ([string]$s.Tag) })
    }
    [void](Show-WDialog $dlg)
}
function Start-WTarget([string]$url) { Start-Process $url }
