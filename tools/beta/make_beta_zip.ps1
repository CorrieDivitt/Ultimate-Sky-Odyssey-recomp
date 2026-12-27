# Sky Odyssey beta: makes SkyOdysseyBeta-<version>.zip for testers. It holds ONLY our own committed files (scripts, patches, our source, our tools,
# docs, licences). Nothing from the game and nothing made from it may go in: the zip is read back and the script FAILS if it finds
# an ISO, an ELF, an executable or library, generated code, far-land / texture-pack / pictures / save-card files, or anything outside the allowed folders.
#
#   powershell -ExecutionPolicy Bypass -File tools\beta\make_beta_zip.ps1                 (run in the repository; files come from the last COMMIT, git archive)
#   -OutDir <dir>        where to write (default build\beta_zip)
#   -Version <text>      override the version text (default: git describe)
#   -NoEntries           leave out tools\vu_aot_entries.txt (16 code offsets recorded from play; packed by default, owner decision 2026-12-18)
#   -CheckZip <zip>      only run the content check on an existing zip
#   -AllowDirty          pack the last commit even if the working folder has uncommitted changes (they are NOT in the zip)
# This script does not publish anything.
param(
    [string]$OutDir = '',
    [string]$Version = '',
    [switch]$NoEntries,
    [switch]$AllowDirty,
    [string]$CheckZip = ''
)
Set-StrictMode -Version 2
$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
. (Join-Path $PSScriptRoot 'beta_common.ps1')
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem

# ---- B259: nothing the build needs may be left out of the commit: every patch of the patch list, and every file of ours that the sources or the patches #include
function Get-MissingFromZip($za) {
    $have = @{}
    foreach ($e in $za.Entries) { $have[$e.FullName.Substring($e.FullName.IndexOf('/') + 1)] = $e }
    $missing = @{}
    foreach ($p in $Beta.Patches) { if (-not $have.ContainsKey("tools/pnr_patches/$p.patch")) { $missing["missing from the commit (patch list): tools/pnr_patches/$p.patch"] = 1 } }
    foreach ($rel in @($have.Keys)) {
        $isPatch = $rel -like 'tools/pnr_patches/*.patch'
        if (-not $isPatch -and -not ($rel -like 'src/*' -and $rel -match '\.(c|cpp|h|inc|glsl|vert|frag|comp)$')) { continue }
        $r = New-Object IO.StreamReader($have[$rel].Open())
        try { $text = $r.ReadToEnd() } finally { $r.Dispose() }
        $pattern = $(if ($isPatch) { '(?m)^\+\s*#\s*include\s+"([^"]+)"' } else { '(?m)^\s*#\s*include\s+"([^"]+)"' })
        foreach ($m in [regex]::Matches($text, $pattern)) {
            $inc = $m.Groups[1].Value
            $ours = $inc -match '^(\.\./)*(ra/|shaders/)?(vr_|skyo_ra)'
            if ($isPatch -and -not $ours) { continue }   # the recompiler's own headers, and files the patches themselves add
            $dir = $(if ($isPatch) { 'src/vr' } else { $rel.Substring(0, $rel.LastIndexOf('/')) })
            $found = $false; $onDisk = ''
            foreach ($base in @($dir, 'src/vr', 'src/ra', 'src')) {
                $c = [IO.Path]::GetFullPath((Join-Path $Root "$base/$inc"))
                if (-not $c.StartsWith($Root, [StringComparison]::OrdinalIgnoreCase)) { continue }
                $crel = $c.Substring($Root.Length).TrimStart('\').Replace('\', '/')
                if ($have.ContainsKey($crel)) { $found = $true; break }
                if (-not $onDisk -and (Test-Path -LiteralPath $c)) { $onDisk = $crel }
            }
            if ($found) { continue }
            if ($onDisk) {
                & git -C $Root check-ignore -q -- $onDisk 2>$null
                if ($LASTEXITCODE -eq 0) { continue }   # git ignores it: written by the build itself (vr_build_flags.h)
                $missing["missing from the commit (#included by $rel): $onDisk"] = 1
            }
            elseif ($ours -and $inc -notmatch 'vr_build_flags\.h') { $missing["missing from the commit (#included by $rel): $inc"] = 1 }
        }
    }
    @($missing.Keys | Sort-Object)
}

# ---- the check: read the zip back (returns the list of problems)
function Test-BetaZip([string]$zip, [bool]$withEntries) {
$badExt = @('.iso', '.elf', '.bin', '.ps2', '.mcd', '.mc2', '.dat', '.mpd', '.aim', '.amd', '.cxm', '.exe', '.dll', '.lib', '.a', '.o', '.obj', '.so', '.ppm', '.png', '.jpg', '.jpeg',
    '.gif', '.bmp', '.webp', '.dds', '.tga', '.mp4', '.avi', '.wav', '.ogg', '.zip', '.7z', '.rar', '.gz', '.tar', '.irx', '.ps2pack', '.vu0', '.vu1', '.pdb', '.ilk', '.sav', '.max')
$okTop = @('config', 'docs', 'src', 'tools')
$badName = '(?i)(^|/)(generated|extracted|gamefiles|texpack|saves|games|build|external|pydeps|portable)(/|$)|SLUS_|SO\.MPD|disc\.iso|(^|/)(farland|farland_ring|farobj|heightmap|cavemap)\.bin$'
$maxBytes = 1MB
$maxSpvBytes = 4MB
$problems = New-Object 'Collections.Generic.List[string]'
$script:count = 0; $script:total = 0
$za = [IO.Compression.ZipFile]::OpenRead($zip)
try {
    foreach ($e in $za.Entries) {
        if ($e.FullName.EndsWith('/')) { continue }
        $script:count++; $script:total += $e.Length
        $rel = $e.FullName.Substring($e.FullName.IndexOf('/') + 1)
        $parts = $rel.Split('/')
        $ext = [IO.Path]::GetExtension($rel).ToLowerInvariant()
        if ($parts.Count -gt 1 -and $okTop -notcontains $parts[0]) { $problems.Add("outside the allowed folders: $rel") }
        if ($ext -in $badExt) { $problems.Add("forbidden file type ($ext): $rel") }
        if ($rel -match $badName) { $problems.Add("forbidden name: $rel") }
        $limit = $maxBytes
        if ($rel -like 'src/vr/*_spv.h') { $limit = $maxSpvBytes }   # B259: the generated shader headers are our own compiled shaders, large by nature (vr_shaders_spv.h is just under 1 MB)
        if ($e.Length -gt $limit) { $problems.Add("larger than 1 MB ($([int]($e.Length / 1KB)) KB): $rel") }
        if ($e.Length -ge 4) {
            $s = $e.Open(); $buf = New-Object byte[] 4
            try { [void]$s.Read($buf, 0, 4) } finally { $s.Dispose() }
            if (($buf[0] -eq 0x7F -and $buf[1] -eq 0x45 -and $buf[2] -eq 0x4C -and $buf[3] -eq 0x46)) { $problems.Add("ELF file: $rel") }
            if (($buf[0] -eq 0x4D -and $buf[1] -eq 0x5A)) { $problems.Add("executable (MZ header): $rel") }
            if (($buf[0] -eq 0x50 -and $buf[1] -eq 0x4B -and $buf[2] -eq 3 -and $buf[3] -eq 4)) { $problems.Add("a zip inside the zip: $rel") }
        }
        if ($e.Length -gt 0x8006) {
            $s = $e.Open(); $buf = New-Object byte[] 0x8006; $got = 0
            try { while ($got -lt 0x8006) { $r = $s.Read($buf, $got, 0x8006 - $got); if ($r -le 0) { break }; $got += $r } } finally { $s.Dispose() }
            if ($got -ge 0x8006 -and [Text.Encoding]::ASCII.GetString($buf, 0x8001, 5) -eq 'CD001') { $problems.Add("disc image (CD001 at 0x8001): $rel") }
        }
    }
    foreach ($need in @('VERSION.txt', 'tools/beta/build_beta.ps1', 'tools/beta/SkyOdysseyBeta.ps1', 'tools/beta/launcher_core.ps1', 'tools/beta/beta_common.ps1', 'tools/beta/launcher_wpf.ps1', 'tools/beta/launcher_window.xaml', 'tools/beta/launcher_controls.ps1', 'tools/beta/launcher_dialogs.ps1', 'tools/beta/render_plane.ps1', 'tools/beta/SkyoPlane.cs', 'tools/beta/launcher_ra.ps1', 'tools/beta/build_ra.ps1', 'src/ra/skyo_ra.c', 'src/ra/skyo_ra_game.c', 'src/ra/skyo_ra_game.h', 'tools/pnr_patches/skyo_ra_game.patch', 'tools/beta/vendor/portable.ps1', 'LICENSE', 'THIRD_PARTY_NOTICES.md')) {
        if (-not ($za.Entries | Where-Object { $_.FullName -eq "SkyOdysseyBeta/$need" })) { $problems.Add("missing from the zip: $need") }
    }
    foreach ($m in (Get-MissingFromZip $za)) { $problems.Add($m) }
    if (-not $withEntries -and ($za.Entries | Where-Object { $_.FullName -like '*vu_aot_entries*' })) { $problems.Add('vu_aot_entries.txt is in the zip but was not asked for') }
}
finally { $za.Dispose() }
    ,$problems
}


if ($CheckZip) {   # check an existing zip only (also used to test the check itself)
    $script:count = 0; $script:total = 0
    $p = Test-BetaZip $CheckZip (-not $NoEntries)
    if ($p.Count -gt 0) { Write-Host 'CHECK FAILED:' -ForegroundColor Red; $p | ForEach-Object { Write-Host "  $_" -ForegroundColor Red }; exit 1 }
    Write-Host "CHECK OK: $CheckZip ($script:count files)"; exit 0
}
function Invoke-Git { & git -C $Root @args }
if (-not (Test-Path -LiteralPath (Join-Path $Root '.git'))) { throw 'This script must run inside the git repository (it packs the committed files).' }
$dirty = @(Invoke-Git status --porcelain --untracked-files=no)
if ($dirty.Count -gt 0 -and -not $AllowDirty) { throw "The working folder has uncommitted changes ($($dirty.Count) files). Commit first, or use -AllowDirty (the zip holds the last commit only)." }
$commit = (Invoke-Git rev-parse HEAD).Trim()
if (-not $Version) { $Version = (Invoke-Git describe --tags --always).Trim() }
$safe = ($Version -replace '[^\w.\-]', '_')
if (-not $OutDir) { $OutDir = Join-Path $Root 'build\beta_zip' }
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$zip = Join-Path $OutDir "SkyOdysseyBeta-$safe.zip"
if (Test-Path -LiteralPath $zip) { Remove-Item -LiteralPath $zip -Force }

# what we leave out of the committed files
$exclude = @('.github', 'spikes', 'tools/texpack', 'tools/git_hooks', '.gitattributes', '.gitignore', '.quiver-verify', 'Play Sky Odyssey VR.cmd', 'tools/play_skyo_vr.ps1', 'tools/play_skyo_flat.ps1', 'tools/helper_run.py', 'tools/backup_save.ps1', 'tools/save_notes.sh')
$IncludeEntries = -not $NoEntries
if (-not $IncludeEntries) { $exclude += 'tools/vu_aot_entries.txt' }

# VERSION.txt and a top-level starter, added to the archive from outside the repository
$tmp = Join-Path ([IO.Path]::GetTempPath()) ("skyo_zip_" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force -Path $tmp | Out-Null
try {
    $vt = @("describe=$Version", "commit=$commit", "made=$(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')", "entries_file=$(if ($IncludeEntries) { 'included' } else { 'left out' })", 'patches (sha256 prefix, name):')
    foreach ($l in (Get-PatchList $Root)) { $vt += "  $l" }
    [IO.File]::WriteAllLines((Join-Path $tmp 'VERSION.txt'), $vt)
    $start = @(
        '@echo off', 'rem Sky Odyssey beta: opens the launcher.', 'setlocal', 'set "HERE=%~dp0"', 'set "T1=%HERE:.zip\=#%"',
        'if not "%T1%"=="%HERE%" goto :unzipfirst',
        'if not exist "%HERE%tools\beta\SkyOdysseyBeta.cmd" goto :unzipfirst',
        'rem no CALL here: CALL doubles a caret in the path (B92)', '"%HERE%tools\beta\SkyOdysseyBeta.cmd"', 'exit /b %ERRORLEVEL%', '', ':unzipfirst', 'echo.',
        'echo The launcher files are not next to this file: you started it from INSIDE the zip.',
        'echo Unzip first: right-click the zip, Extract All, into a folder of its own with a short path (for example C:\SkyOdyssey),',
        'echo then double-click "Start Sky Odyssey Beta.cmd" in that folder.',
        'rem inside a zip nothing can be written next to this file: the log goes to %LOCALAPPDATA%\SkyOdysseyBeta (B91)',
        'if not exist "%LOCALAPPDATA%\SkyOdysseyBeta" mkdir "%LOCALAPPDATA%\SkyOdysseyBeta" >nul 2>&1',
        'echo %date% %time% cmd: FALLBACK log folder (inside a zip): started from inside a zip (%HERE%) >> "%LOCALAPPDATA%\SkyOdysseyBeta\launcher.log" 2>nul',
        'echo.', 'pause', 'exit /b 4') -join "`r`n"
    $start += "`r`n"
    [IO.File]::WriteAllText((Join-Path $tmp 'Start Sky Odyssey Beta.cmd'), $start)
    $rd = Join-Path $tmp 'README-FIRST.txt'
    [IO.File]::WriteAllText($rd, "Sky Odyssey beta ($Version)`r`n`r`nThis folder has NO game files. You build the game on your own PC from your own disc.`r`n1. Unpack this zip into a folder of its own with a short path (for example C:\SkyOdyssey).`r`n2. Double-click 'Start Sky Odyssey Beta.cmd'.`r`n3. Choose your disc image (the USA version, one .iso file), press Install, wait, press Play.`r`nRead docs\BETA_TESTERS.md for the details and how to report problems.`r`n")
    $argl = @('archive', '--format=zip', '-9', '--prefix=SkyOdysseyBeta/', "--add-file=$tmp\VERSION.txt", "--add-file=$tmp\Start Sky Odyssey Beta.cmd", "--add-file=$rd", '-o', $zip, $commit, '--', '.')
    foreach ($e in $exclude) { $argl += ":(exclude)$e" }
    & git -C $Root @argl
    if ($LASTEXITCODE -ne 0) { throw "git archive failed (exit code $LASTEXITCODE)." }
}
finally { Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue }

$problems = Test-BetaZip $zip ([bool]$IncludeEntries)
if ($problems.Count -gt 0) {
    Remove-Item -LiteralPath $zip -Force
    Write-Host 'THE ZIP WAS NOT KEPT. It holds files that must not be shipped, or files it needs are missing from the commit:' -ForegroundColor Red
    $problems | Select-Object -First 40 | ForEach-Object { Write-Host "  $_" -ForegroundColor Red }
    exit 1
}
Write-Host ("OK: {0}  ({1} files, {2:N1} MB unpacked, {3:N1} MB zipped)" -f $zip, $script:count, ($script:total / 1MB), ((Get-Item -LiteralPath $zip).Length / 1MB))
Write-Host 'Checked: nothing from the game (no ISO, ELF, executable, library, generated code, far-land / texture-pack data, picture, save card); only config, docs, src, tools.'
exit 0
