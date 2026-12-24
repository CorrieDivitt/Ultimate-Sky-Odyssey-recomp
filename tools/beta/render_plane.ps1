# Sky Odyssey beta: draws the Swordfish of the launcher's Play tab from the player's OWN disc image (SkyoPlane.cs) into build\beta\plane\.
# The picture is game content: it stays on this PC (build\ is git-ignored, the release zip holds committed files only, the bug report takes no
# file from that folder). Run by the launcher in the background when the picture is missing, and by build_beta.ps1 as its last step.
# Prints one line, "PLANE OK ..." or "PLANE FAIL: <why>". Low priority, one processor core. Switch: SKYO_BETA_PLANE=0 (neither caller starts it).
# Plain ASCII.
param([string]$Root = '', [string]$Iso = '')   # -Iso = the accepted disc image, tried first
$ErrorActionPreference = 'Stop'
try {
    if (-not $Root) { $Root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot) }
    . (Join-Path $PSScriptRoot 'beta_common.ps1')
    try { (Get-Process -Id $PID).PriorityClass = 'BelowNormal' } catch { }
    $sw = [Diagnostics.Stopwatch]::StartNew()
    $dest = Get-PlanePath $Root
    if (Test-Path -LiteralPath $dest) { Write-Output 'PLANE OK (already there)'; exit 0 }
    $discs = @(@($Iso | Where-Object { $_ -and (Test-Path -LiteralPath $_ -PathType Leaf) }) + @(Get-PlaneDiscs $Root))
    if (-not $discs.Count) { throw 'no disc image in this folder (gamefiles\ or the game folder)' }
    $dir = Split-Path -Parent $dest
    New-Item -ItemType Directory -Force -Path $dir | Out-Null
    foreach ($old in @(Get-ChildItem -LiteralPath $dir -Filter '*.tmp' -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -lt (Get-Date).AddMinutes(-5) })) { Remove-Item -LiteralPath $old.FullName -Force -ErrorAction SilentlyContinue }
    Add-Type -Path (Join-Path $PSScriptRoot 'SkyoPlane.cs') -ReferencedAssemblies System.Drawing
    $k = [Math]::PI / 180
    $tmp = "$dest.$PID.tmp"
    $why = ''
    foreach ($iso in $discs) {
        try {
            [SkyoPlane]::Render($iso, $tmp, 1200, 54 * $k, 14 * $k, -9 * $k, 14 * $k, 3)
            Move-Item -LiteralPath $tmp -Destination $dest -Force
            foreach ($old in @(Get-ChildItem -LiteralPath $dir -Filter 'swordfish_v*.png' | Where-Object { $_.FullName -ne $dest })) { Remove-Item -LiteralPath $old.FullName -Force -ErrorAction SilentlyContinue }
            Write-Output ('PLANE OK {0}, {1} ms' -f [SkyoPlane]::Info, $sw.ElapsedMilliseconds)
            exit 0
        }
        catch { $why = $_.Exception.Message }
        finally { if (Test-Path -LiteralPath $tmp) { Remove-Item -LiteralPath $tmp -Force -ErrorAction SilentlyContinue } }
    }
    throw $why
}
catch { Write-Output ('PLANE FAIL: ' + ($_.Exception.Message -replace '[\r\n]+', ' ')); exit 1 }
