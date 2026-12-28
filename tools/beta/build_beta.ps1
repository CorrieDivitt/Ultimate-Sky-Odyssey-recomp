# Sky Odyssey beta: builds the game on YOUR PC from YOUR disc image. Nothing from the game is ever shipped: the program contains code
# translated from the game, so every tester builds it locally (docs\BETA_BUILD.md, docs\BETA_TESTERS.md).
#
#   powershell -ExecutionPolicy Bypass -File tools\beta\build_beta.ps1 -Iso "D:\Games\Sky Odyssey (USA).iso"
#
# -Iso <file>    your disc image (the USA version, SLUS-20134, MD5 c2c0bc4a5bd51cef46d7aafb1386530f). Needed the first time only.
# -Build <b>     both (default), vr or flat: which programs to build
# -Root <dir>    the install folder (default: the folder that holds tools\)
# -NoSelfTest    skip the hidden start at the end
# -Redo <id>     forget one step and do it again (ids are printed in the log: iso portable extract pnr vulkan openxr numpy setup aot synth farland smartmist heights farobj landdata build-vr build-flat)
# -Force         do every step again
# -ForApp        also print "@beta ..." lines for the launcher window
# -NoFarLand     B88: skip the far land (about 0.7 GB, a few minutes: far terrain, scenery, sea-level cliffs). The game still runs without it; only the
#                terrain heights for the landing guide are made (they are cheap). Run again WITHOUT this switch to add the far land later.
# -KeepExtracted B88: keep the unpacked disc files (extracted\, about 0.6 GB; by default they are deleted after a successful install and unpacked again if a step needs them)
# -KeepIntermediates  B88: keep the build leftovers (generated code, object files, the vector-program explorer's build; about 0.5 GB). A rebuild makes them again.
# -RemoveTools   B88: after a successful install delete llvm-mingw, CMake and MinGit (about 0.9 GB); the next Install / update downloads them again if a step needs them
#
# No administrator rights are needed. Everything lands inside the install folder (external\, extracted\, gamefiles\, build\, saves\).
# Resumable: every finished step leaves a marker in build\beta\state; run the script again after an error (or after closing it) and it
# continues. One log per run: build\beta\logs\build_<time>.log. Needs an internet connection the first time (about 0.5 GB of tools).
#
# The tools come from the portable kit of ps2-native-recomp (MIT, copied as tools\beta\vendor\portable.ps1): llvm-mingw, CMake, Ninja,
# a Python, MinGit, BusyBox. The build runs with ONLY these on the PATH and with nearly all environment variables removed, so a tool you
# have installed yourself cannot change the result. Exit code: 0 = done, 1 = a step failed, 2 = the disc image is not acceptable.

param(
    [string]$Iso = '',
    [ValidateSet('both', 'vr', 'flat')][string]$Build = 'both',
    [string]$Root = '',
    [switch]$NoSelfTest,
    [string]$Redo = '',
    [switch]$Force,
    [switch]$ForApp,
    [switch]$NoFarLand,
    [switch]$KeepExtracted,
    [switch]$KeepIntermediates,
    [switch]$RemoveTools
)

Set-StrictMode -Version 2
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'

if (-not $Root) { $Root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot) }
$Root = [IO.Path]::GetFullPath($Root).TrimEnd('\')
. (Join-Path $PSScriptRoot 'beta_common.ps1')
$PlaneOn = Test-BetaSwitch 'SKYO_BETA_PLANE'   # read before the environment is cleaned

$BetaDir = Join-Path $Root 'build\beta'
$LogDir = Join-Path $BetaDir 'logs'
$StateDir = Join-Path $BetaDir 'state'
$Tools = Join-Path $Root 'external\portable'
$Pnr = Join-Path $Root 'external\ps2-native-recomp'
$VkDir = Join-Path $Root 'external\vulkan'
$OxrDir = Join-Path $Root 'external\openxr'
$PyDeps = Join-Path $Root 'external\pydeps'
$Dl = Join-Path $Root 'external\_download'
$IsoDest = Join-Path $Root ('gamefiles\' + $Beta.IsoName)
$Disc = Join-Path $Root 'extracted\disc'
$DiscFiles = @('SLUS_201.34', 'SO.MPD', 'EDAT\OBJ.AMD', 'EDAT\IMAGE.AIM')   # B88: the only disc files a step reads (the ISO itself is read by port.sh and the game)
New-Item -ItemType Directory -Force -Path $LogDir, $StateDir | Out-Null
$LogFile = Join-Path $LogDir ('build_' + (Get-Date -Format 'yyyy-MM-dd_HH-mm-ss') + '.log')
$script:IsoMd5 = ''
$CleanedFlag = Join-Path $StateDir 'extracted.cleaned'     # B88: the unpacked disc files were deleted after a successful install
$ToolsGoneFlag = Join-Path $StateDir 'tools.removed'        # B88: llvm-mingw, cmake and mingit were deleted after a successful install

# ------------------------------------------------------------------ output and log
function Say([string]$text) {
    Write-Host $text
    try { [IO.File]::AppendAllText($LogFile, ((Get-Date -Format 'HH:mm:ss') + ' ' + $text + "`r`n")) } catch { }
}
function Fail([string]$text) { throw $text }
function Q([string]$a) { if ($a -match '[\s"]' -or $a -eq '') { '"' + ($a -replace '"', '\"') + '"' } else { $a } }

# Runs a program, shows and logs its output line by line (stderr merged into stdout through cmd.exe). Returns the exit code.
function Invoke-Tool([string]$exe, [string[]]$argv, [string]$cwd = $Root, [switch]$Quiet) {
    $line = (Q $exe) + ' ' + (($argv | ForEach-Object { Q $_ }) -join ' ') + ' 2>&1'
    $psi = New-Object Diagnostics.ProcessStartInfo
    $psi.FileName = $env:ComSpec
    $psi.Arguments = '/d /s /c "' + $line + '"'
    $psi.WorkingDirectory = $cwd
    $psi.UseShellExecute = $false
    $psi.CreateNoWindow = $true
    $psi.RedirectStandardOutput = $true
    $psi.StandardOutputEncoding = [Text.Encoding]::UTF8
    [IO.File]::AppendAllText($LogFile, ("    > $exe $($argv -join ' ')   (in $cwd)`r`n"))
    $p = [Diagnostics.Process]::Start($psi)
    $last = Get-Date
    while ($null -ne ($l = $p.StandardOutput.ReadLine())) {
        if ($Quiet) {
            [IO.File]::AppendAllText($LogFile, "    $l`r`n")
            if (((Get-Date) - $last).TotalSeconds -gt 20) { Write-Host '    ...'; $last = Get-Date }
        }
        else { Say "    $l" }
    }
    $p.WaitForExit()
    $p.ExitCode
}
function Invoke-ToolOk([string]$what, [string]$exe, [string[]]$argv, [string]$cwd = $Root, [switch]$Quiet) {
    $rc = Invoke-Tool $exe $argv $cwd -Quiet:$Quiet
    if ($rc -ne 0) { Fail "$what failed (exit code $rc). See the log: $LogFile" }
}

# ------------------------------------------------------------------ the environment: only the portable tools and Windows
function Set-CleanEnv {
    $allowed = @('SystemRoot', 'SystemDrive', 'windir', 'ComSpec', 'PATHEXT', 'TEMP', 'TMP', 'USERNAME', 'USERPROFILE', 'USERDOMAIN',
        'APPDATA', 'LOCALAPPDATA', 'ProgramData', 'ProgramFiles', 'ProgramFiles(x86)', 'ProgramW6432', 'CommonProgramFiles',
        'CommonProgramFiles(x86)', 'CommonProgramW6432', 'ALLUSERSPROFILE', 'PUBLIC', 'HOMEDRIVE', 'HOMEPATH', 'OS', 'COMPUTERNAME',
        'NUMBER_OF_PROCESSORS', 'PROCESSOR_ARCHITECTURE', 'PROCESSOR_IDENTIFIER', 'PROCESSOR_LEVEL', 'PROCESSOR_REVISION', 'DriverData',
        'PSModulePath', 'Path', 'HTTP_PROXY', 'HTTPS_PROXY', 'NO_PROXY', 'ALL_PROXY', 'http_proxy', 'https_proxy', 'no_proxy', 'PS2_JOBS')
    foreach ($name in @([Environment]::GetEnvironmentVariables().Keys)) {
        if ($allowed -notcontains $name) { [Environment]::SetEnvironmentVariable($name, $null, 'Process') }
    }
    $sys = "$env:SystemRoot\System32"
    $env:Path = "$sys;$env:SystemRoot;$sys\WindowsPowerShell\v1.0"
    $env:HOME = $env:USERPROFILE
}
function Set-ToolPath {
    $env:Path = (@("$Tools\llvm-mingw\bin", "$Tools\cmake\bin", "$Tools\ninja", "$Tools\python", "$Tools\mingit\cmd", "$Tools\mingit\usr\bin", "$Tools\busybox",
        "$env:SystemRoot\System32", "$env:SystemRoot", "$env:SystemRoot\System32\WindowsPowerShell\v1.0") -join ';')
}
function Use-Env([hashtable]$vars, [scriptblock]$body) {
    $saved = @{}
    foreach ($k in $vars.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k, 'Process'); [Environment]::SetEnvironmentVariable($k, [string]$vars[$k], 'Process') }
    try { & $body } finally { foreach ($k in $vars.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k], 'Process') } }
}

# B98: git refuses a repository on a drive that records no owner (exFAT, FAT32, some external or network drives: "detected dubious ownership",
# then "fatal: not in a git directory" from git config). The two folders this install owns are named as safe through GIT_CONFIG_COUNT / _KEY_n / _VALUE_n:
# environment variables of THIS process tree only (git 2.31 and later; the bundled MinGit is 2.56). Nothing is written to the global or system git
# config, and no wildcard is used. Set-CleanEnv removes any GIT_CONFIG_* the user had; every git the installer or its scripts start inherits these.
function Set-GitSafeEnv {
    $dirs = @($Pnr, $Root)
    $i = 0
    foreach ($d in $dirs) {
        [Environment]::SetEnvironmentVariable("GIT_CONFIG_KEY_$i", 'safe.directory', 'Process')
        [Environment]::SetEnvironmentVariable("GIT_CONFIG_VALUE_$i", (ConvertTo-Fwd $d), 'Process')
        $i++
    }
    [Environment]::SetEnvironmentVariable('GIT_CONFIG_COUNT', [string]$i, 'Process')
    Say ('git: safe.directory for this run only (environment variables, no git config file written): ' + (($dirs | ForEach-Object { ConvertTo-Fwd $_ }) -join ', '))
}

# B98: the install drive's facts: file system, free space, and whether hard links work there (probed with two tiny files in build\beta\state).
function Get-DriveFacts([string]$folder) {
    $f = @{ Root = [IO.Path]::GetPathRoot($folder); Format = 'unknown'; Free = [int64]-1; HardLinks = $false }
    try { $di = New-Object IO.DriveInfo($f.Root); $f.Format = $di.DriveFormat; $f.Free = $di.AvailableFreeSpace } catch { }
    $a = Join-Path $StateDir 'linkprobe_a.tmp'
    $b = Join-Path $StateDir 'linkprobe_b.tmp'
    try {
        Remove-Item -LiteralPath $a, $b -Force -ErrorAction SilentlyContinue
        [IO.File]::WriteAllText($a, 'x')
        New-Item -ItemType HardLink -Path $b -Target $a -ErrorAction Stop | Out-Null
        $f.HardLinks = $true
    }
    catch { }
    finally { Remove-Item -LiteralPath $a, $b -Force -ErrorAction SilentlyContinue }
    $f
}

# B98: copies a big file next to its target name and renames it when complete, so a stopped or short copy never looks like the finished file.
function Copy-Verified([string]$src, [string]$dst) {
    $part = "$dst.part"
    Remove-Item -LiteralPath $part -Force -ErrorAction SilentlyContinue
    try {
        Copy-Item -LiteralPath $src -Destination $part -ErrorAction Stop
        $want = (Get-Item -LiteralPath $src).Length
        $have = (Get-Item -LiteralPath $part).Length
        if ($have -ne $want) { Fail "the copy of $src has $have bytes, expected $want" }
        if (Test-Path -LiteralPath $dst) { Remove-Item -LiteralPath $dst -Force }
        Move-Item -LiteralPath $part -Destination $dst
    }
    catch {
        Remove-Item -LiteralPath $part -Force -ErrorAction SilentlyContinue
        Fail "Could not copy the disc image to $dst : $($_.Exception.Message) Is the disk full, or is the drive FAT32 (files stop at 4 GB; the image is 2.3 GB, but a FAT32 drive is not supported)?"
    }
}

# B98: is the file a hard link (more than one name)? fsutil says; only used for a log line, so any failure answers false.
function Test-FileHardLinked([string]$path) {
    try { $o = @(& "$env:SystemRoot\System32\fsutil.exe" hardlink list $path 2>$null); return ($o.Count -gt 1) } catch { return $false }
}

# ------------------------------------------------------------------ helpers
function Get-Download([string]$url, [string]$dest, [string]$sha256) {
    [Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor 3072
    try { [Net.WebRequest]::DefaultWebProxy.Credentials = [Net.CredentialCache]::DefaultCredentials } catch { }
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $dest) | Out-Null
    for ($try = 1; $try -le 4; $try++) {
        try {
            if (Test-Path -LiteralPath $dest) { Remove-Item -LiteralPath $dest -Force }
            Invoke-WebRequest -UseBasicParsing -Uri $url -OutFile $dest -TimeoutSec 300
            if ($sha256) {
                $h = (Get-FileHash -LiteralPath $dest -Algorithm SHA256).Hash.ToLowerInvariant()
                if ($h -ne $sha256) { Remove-Item -LiteralPath $dest -Force; Fail "The file from $url does not match its pinned SHA-256 (got $h, expected $sha256). It was deleted and not used." }
            }
            return
        }
        catch {
            if ($_.Exception.Message -like '*pinned SHA-256*') { throw }
            if ($try -eq 4) { Fail "Could not download $url : $($_.Exception.Message)`n  Check your internet connection (and proxy / firewall), then run this script again; it continues where it stopped." }
            Say "    download failed ($($_.Exception.Message)); trying again in 5 s (try $($try + 1) of 4)"
            Start-Sleep -Seconds 5
        }
    }
}
function Expand-ZipTo([string]$zip, [string]$into) {
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    if (Test-Path -LiteralPath $into) { Remove-Item -LiteralPath $into -Recurse -Force }
    [IO.Compression.ZipFile]::ExtractToDirectory($zip, $into)
}
function Get-FilesHash([string[]]$paths) {
    # one SHA-256 over the names and contents of every file below the given files/folders (a step's "inputs changed" key)
    $sha = [Security.Cryptography.SHA256]::Create()
    $sb = New-Object Text.StringBuilder
    foreach ($p in $paths) {
        if (-not (Test-Path -LiteralPath $p)) { continue }
        $items = if ((Get-Item -LiteralPath $p).PSIsContainer) { Get-ChildItem -LiteralPath $p -Recurse -File | Where-Object { $_.Name -ne 'vr_build_flags.h' -and $_.FullName -notmatch '__pycache__' -and $_.Extension -ne '.pyc' } | Sort-Object FullName } else { @(Get-Item -LiteralPath $p) }
        foreach ($f in $items) { [void]$sb.Append($f.FullName.Substring($Root.Length)).Append(':').Append((Get-FileHash -LiteralPath $f.FullName -Algorithm SHA256).Hash).Append(';') }
    }
    -join ($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($sb.ToString())) | ForEach-Object { $_.ToString('x2') })
}
function Get-FolderBytes([string]$dir) {
    # all files below $dir except disc images (they are hard links of the player's own file on the same drive: no extra space)
    $sum = 0L
    foreach ($f in [IO.Directory]::EnumerateFiles($dir, '*', [IO.SearchOption]::AllDirectories)) { if (-not $f.EndsWith('.iso', [StringComparison]::OrdinalIgnoreCase)) { try { $sum += ([IO.FileInfo]$f).Length } catch { } } }
    $sum
}
function Test-FilesNonEmpty([string[]]$files) { foreach ($f in $files) { if (-not (Test-Path -LiteralPath $f) -or (Get-Item -LiteralPath $f).Length -le 0) { return $false } }; $true }

# ------------------------------------------------------------------ the steps
# Each: Id, Title, Key (what the inputs are), Sentinel (are the outputs still there?), Run.
$Steps = New-Object 'Collections.Generic.List[hashtable]'
function Add-Step([string]$id, [string]$title, [scriptblock]$key, [scriptblock]$sentinel, [scriptblock]$run) {
    $Steps.Add(@{ Id = $id; Title = $title; Key = $key; Sentinel = $sentinel; Run = $run })
}

# 1. the disc image -----------------------------------------------------
function Get-IsoSource {
    if ($Iso) { return [IO.Path]::GetFullPath($Iso) }
    if (Test-Path -LiteralPath $IsoDest) { return $IsoDest }
    $null
}
Add-Step 'iso' 'Check your disc image' {
    $s = Get-IsoSource
    if (-not $s -or -not (Test-Path -LiteralPath $s)) { return "none|$(Get-Date)" }
    $i = Get-Item -LiteralPath $s
    "$($i.FullName)|$($i.Length)|$($i.LastWriteTimeUtc.Ticks)"
} {
    (Test-Path -LiteralPath $IsoDest) -and ((Get-Item -LiteralPath $IsoDest).Length -eq $Beta.IsoSize)
} {
    $src = Get-IsoSource
    if (-not $src) {
        Say 'No disc image given. Run again with  -Iso "<path to your Sky Odyssey (USA).iso>"'
        Say "(the USA version of the disc, SLUS-20134, as one .iso file of $('{0:N0}' -f $Beta.IsoSize) bytes)"
        exit 2
    }
    Say "  checking $src (the MD5 of 2.3 GB takes a few seconds)"
    $t = Test-IsoImage $src
    if (-not $t.Ok) { Say "  REJECTED: $($t.Message)"; exit 2 }
    Say "  $($t.Message)"
    $script:IsoMd5 = $t.Md5
    if ([IO.Path]::GetFullPath($src) -ne [IO.Path]::GetFullPath($IsoDest)) {
        New-Item -ItemType Directory -Force -Path (Split-Path -Parent $IsoDest) | Out-Null
        if (Test-Path -LiteralPath $IsoDest) { Remove-Item -LiteralPath $IsoDest -Force }
        $linked = $false
        try { New-Item -ItemType HardLink -Path $IsoDest -Target $src -ErrorAction Stop | Out-Null; $linked = $true } catch { }
        if ($linked) { Say "  linked into the install folder (hard link, same drive, no copy): $IsoDest" }
        else { Say '  hard link not possible here (another drive, or a file system without hard links such as exFAT); copying the image into the install folder (2.3 GB)...'; Copy-Verified $src $IsoDest; Say "  copied into the install folder: $IsoDest" }
    }
}

# 2. portable tools -----------------------------------------------------
Add-Step 'portable' 'Download the build tools (llvm-mingw, CMake, Ninja, Python, Git, BusyBox; no installer, no admin)' {
    Get-FilesHash @((Join-Path $PSScriptRoot 'vendor\portable.ps1'))
} {
    $rc = Invoke-Tool "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe" @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', (Join-Path $PSScriptRoot 'vendor\portable.ps1'), '-Dir', $Tools, '-Check') -Quiet
    $rc -eq 0
} {
    $a = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', (Join-Path $PSScriptRoot 'vendor\portable.ps1'), '-Dir', $Tools)
    if ($ForApp) { $a += '-ForApp' }
    Remove-Item -LiteralPath $ToolsGoneFlag -ErrorAction SilentlyContinue
    Invoke-ToolOk 'The tool download' "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe" $a
}

# 3. the disc files -----------------------------------------------------
# B88: only the four files the later steps read are unpacked (SLUS_201.34 for the vector programs, SO.MPD + OBJ.AMD + IMAGE.AIM for the far land);
# extracted\ is deleted after a successful install (-KeepExtracted keeps it) and unpacked again by Ensure-Disc when a step needs it.
function Test-DiscFiles {
    foreach ($f in $DiscFiles) { if (-not (Test-Path -LiteralPath (Join-Path $Disc $f))) { return $false } }
    $slus = Join-Path $Disc 'SLUS_201.34'
    (Get-FileHash -LiteralPath $slus -Algorithm MD5).Hash.ToLowerInvariant() -eq $Beta.SlusMd5
}
function Invoke-Extract {
    if (Test-Path -LiteralPath $Disc) { Remove-Item -LiteralPath $Disc -Recurse -Force }
    New-Item -ItemType Directory -Force -Path $Disc | Out-Null
    Invoke-ToolOk 'Unpacking the disc image' "$Tools\python\python.exe" @('-I', (Join-Path $Root 'tools\iso_extract.py'), $IsoDest, $Disc, (Join-Path $Root 'extracted\disc_listing.tsv'), '--only', (($DiscFiles | ForEach-Object { $_ -replace '\\', '/' }) -join ','))
    foreach ($f in $DiscFiles) { if (-not (Test-Path -LiteralPath (Join-Path $Disc $f))) { Fail "The disc image does not hold $f." } }
    $m = (Get-FileHash -LiteralPath (Join-Path $Disc 'SLUS_201.34') -Algorithm MD5).Hash.ToLowerInvariant()
    if ($m -ne $Beta.SlusMd5) { Fail "SLUS_201.34 on the disc has MD5 $m, expected $($Beta.SlusMd5): this is not the USA release 1.10." }
    Say "  game program SLUS_201.34 verified (MD5 $m)"
    Remove-Item -LiteralPath $CleanedFlag -ErrorAction SilentlyContinue
}
function Ensure-Disc {
    if (-not (Test-DiscFiles)) { Say '  the unpacked disc files are gone (deleted after the last install); unpacking them again'; Invoke-Extract }
}
Add-Step 'extract' 'Unpack the files this build needs from the disc image (extracted\disc)' {
    $s = Get-Item -LiteralPath $IsoDest -ErrorAction SilentlyContinue
    if ($s) { "$($s.Length)|$($s.LastWriteTimeUtc.Ticks)" } else { 'none' }
} {
    (Test-Path -LiteralPath $CleanedFlag) -or (Test-DiscFiles)
} {
    Invoke-Extract
}

# B152: the player's own hotas.ini lives in a game folder that set-up deletes (a new runtime copy, or a rebuild): copy it to saves\ first. The game takes an edited one over once (the VR copy wins); the copies are kept.
function Save-HotasInis {
    $saves = Join-Path $Root 'saves'
    foreach ($g in @(@($Beta.VrGame, 'vr'), @($Beta.FlatGame, 'flat'))) {
        $ini = Join-Path $Pnr "games\$($g[0])\hotas.ini"
        $keep = Join-Path $saves "hotas_import_$($g[1]).ini"
        if ((Test-Path -LiteralPath $ini) -and -not (Test-Path -LiteralPath $keep)) {
            New-Item -ItemType Directory -Force -Path $saves | Out-Null
            Copy-Item -LiteralPath $ini -Destination $keep
            Say "  kept your HOTAS mapping: $keep"
        }
    }
}

# B227: the flat game keeps the player's HUD layout (PC OPTIONS, page HUD) and view lock in its working folder, which is the recompiler folder
# that the step below deletes when a patch changed: carry them over in saves\. A copy left by a run that stopped half way is put back by the next one.
$FlatOwnFiles = @('skyo_vr_hud.ini', 'skyo_vr_viewlock.ini')
function Save-FlatOwnFiles {
    foreach ($n in $FlatOwnFiles) {
        $src = Join-Path $Pnr $n
        if (-not (Test-Path -LiteralPath $src)) { continue }
        New-Item -ItemType Directory -Force -Path (Join-Path $Root 'saves') | Out-Null
        Copy-Item -LiteralPath $src -Destination (Join-Path $Root "saves\keep_flat_$n") -Force
    }
}
function Restore-FlatOwnFiles {
    foreach ($n in $FlatOwnFiles) {
        $keep = Join-Path $Root "saves\keep_flat_$n"
        if (Test-Path -LiteralPath $keep) { Move-Item -LiteralPath $keep -Destination (Join-Path $Pnr $n) -Force; Say "  kept your flat-screen $n" }
    }
}

# 4. the recompiler with our patches ---------------------------------------
$PatchFiles = @($Beta.Patches | ForEach-Object { Join-Path $Root "tools\pnr_patches\$_.patch" })
Add-Step 'pnr' "Get ps2-native-recomp ($($Beta.PnrBase.Substring(0,7))) and apply our $($Beta.Patches.Count) patches" {
    $Beta.PnrBase + '|' + (Get-FilesHash $PatchFiles)
} {
    $m = Join-Path $Pnr '.skyo_patched'
    (Test-Path -LiteralPath $m) -and ((Get-Content -LiteralPath $m -Raw).Trim() -eq ($Beta.PnrBase + '|' + (Get-FilesHash $PatchFiles)))
} {
    foreach ($p in $PatchFiles) { if (-not (Test-Path -LiteralPath $p)) { Fail "A patch file is missing: $p. The install folder is incomplete." } }
    if (Test-Path -LiteralPath $Pnr) { Save-HotasInis; Save-FlatOwnFiles; Say '  removing an unfinished or outdated copy'; Remove-Item -LiteralPath $Pnr -Recurse -Force }
    New-Item -ItemType Directory -Force -Path $Pnr | Out-Null
    Invoke-ToolOk 'git init' 'git' @('init', '--quiet') $Pnr
    Invoke-ToolOk 'git config' 'git' @('config', 'core.autocrlf', 'true') $Pnr
    Invoke-ToolOk 'git remote' 'git' @('remote', 'add', 'origin', $Beta.PnrUrl) $Pnr
    Say '  downloading the recompiler source (one commit)'
    $rc = Invoke-Tool 'git' @('fetch', '--depth', '1', 'origin', $Beta.PnrBase) $Pnr
    if ($rc -ne 0) {
        Say '  a one-commit fetch is not possible here; fetching the whole history instead'
        Invoke-ToolOk 'git fetch' 'git' @('fetch', 'origin') $Pnr
    }
    Invoke-ToolOk 'git checkout' 'git' @('-c', 'advice.detachedHead=false', 'checkout', '--quiet', $Beta.PnrBase) $Pnr
    foreach ($name in $Beta.Patches) {
        Say "  applying $name"
        Invoke-ToolOk "Applying $name" 'git' @('apply', '--whitespace=nowarn', (Join-Path $Root "tools\pnr_patches\$name.patch")) $Pnr
    }
    [IO.File]::WriteAllText((Join-Path $Pnr '.skyo_patched'), ($Beta.PnrBase + '|' + (Get-FilesHash $PatchFiles)))
    Restore-FlatOwnFiles   # B227
    foreach ($note in (Remove-ThirdPartySender $Root)) { Say $note }   # B145: also when a later step fails
}

# 5. Vulkan headers and import library ------------------------------------------
$VkDll = Join-Path $env:SystemRoot 'System32\vulkan-1.dll'
Add-Step 'vulkan' 'Vulkan headers and import library (the Vulkan SDK is not needed)' {
    $d = Get-Item -LiteralPath $VkDll -ErrorAction SilentlyContinue
    "$($Beta.VkTag)|$(if ($d) { $d.Length } else { 'nodll' })"
} {
    (Test-Path -LiteralPath (Join-Path $VkDir 'Include\vulkan\vulkan.h')) -and (Test-Path -LiteralPath (Join-Path $VkDir 'Lib\vulkan-1.lib'))
} {
    if ([IntPtr]::Size -ne 8) { Fail 'This is a 32-bit PowerShell. Start the 64-bit one (the launcher does).' }
    if (-not (Test-Path -LiteralPath $VkDll)) {
        Fail "Vulkan is not installed: $VkDll is missing. Please update your graphics driver (NVIDIA, AMD or Intel; a recent driver brings Vulkan), then run this again."
    }
    Get-Download $Beta.VkUrl (Join-Path $Dl 'vulkan-headers.zip') $Beta.VkSha256
    $x = Join-Path $Dl 'vulkan-headers'
    Expand-ZipTo (Join-Path $Dl 'vulkan-headers.zip') $x
    $inc = Get-ChildItem -LiteralPath $x -Directory | Select-Object -First 1
    if (Test-Path -LiteralPath $VkDir) { Remove-Item -LiteralPath $VkDir -Recurse -Force }
    New-Item -ItemType Directory -Force -Path (Join-Path $VkDir 'Lib') | Out-Null
    Copy-Item -LiteralPath (Join-Path $inc.FullName 'include') -Destination (Join-Path $VkDir 'Include') -Recurse
    $def = Join-Path $Dl 'vulkan-1.def'
    Invoke-ToolOk 'Reading the exports of vulkan-1.dll' "$Tools\python\python.exe" @('-I', (Join-Path $Root 'tools\vulkan_def_from_dll.py'), $VkDll, $def)
    Invoke-ToolOk 'llvm-dlltool' "$Tools\llvm-mingw\bin\llvm-dlltool.exe" @('-m', 'i386:x86-64', '-d', $def, '-l', (Join-Path $VkDir 'Lib\vulkan-1.lib'))
    Remove-Item -LiteralPath $x -Recurse -Force
    Say "  Vulkan headers $($Beta.VkTag) and Lib\vulkan-1.lib are in $VkDir"
}

# 6. OpenXR loader -------------------------------------------------------------
Add-Step 'openxr' "OpenXR loader $($Beta.OxrTag) (built from source)" {
    $Beta.OxrTag
} {
    (Test-Path -LiteralPath (Join-Path $OxrDir 'lib\libopenxr_loader.a')) -and (Test-Path -LiteralPath (Join-Path $OxrDir 'include\openxr\openxr.h'))
} {
    Get-Download $Beta.OxrUrl (Join-Path $Dl 'openxr-sdk.zip') $Beta.OxrSha256
    $x = Join-Path $Dl 'openxr-src'
    Expand-ZipTo (Join-Path $Dl 'openxr-sdk.zip') $x
    $src = (Get-ChildItem -LiteralPath $x -Directory | Select-Object -First 1).FullName
    $b = Join-Path $Dl 'openxr-build'
    if (Test-Path -LiteralPath $b) { Remove-Item -LiteralPath $b -Recurse -Force }
    Invoke-ToolOk 'cmake (OpenXR loader)' 'cmake' @('-S', $src, '-B', $b, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release', '-DDYNAMIC_LOADER=OFF', '-DBUILD_TESTS=OFF',
        '-DBUILD_API_LAYERS=OFF', '-DBUILD_CONFORMANCE_TESTS=OFF', '-DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-clang++.exe', '-DCMAKE_C_COMPILER=x86_64-w64-mingw32-clang.exe') $Root -Quiet
    Invoke-ToolOk 'ninja (OpenXR loader)' 'ninja' @('-C', $b) $Root -Quiet
    $lib = Get-ChildItem -LiteralPath $b -Recurse -Filter 'libopenxr_loader.a' | Select-Object -First 1
    if (-not $lib) { Fail 'The OpenXR loader was built but libopenxr_loader.a was not found.' }
    if (Test-Path -LiteralPath $OxrDir) { Remove-Item -LiteralPath $OxrDir -Recurse -Force }
    New-Item -ItemType Directory -Force -Path (Join-Path $OxrDir 'include'), (Join-Path $OxrDir 'lib') | Out-Null
    Copy-Item -LiteralPath (Join-Path $src 'include\openxr') -Destination (Join-Path $OxrDir 'include') -Recurse
    Copy-Item -LiteralPath $lib.FullName -Destination (Join-Path $OxrDir 'lib')
    Remove-Item -LiteralPath $x, $b -Recurse -Force
    Say "  libopenxr_loader.a ($([int]($lib.Length / 1KB)) KB) is in $OxrDir"
}

# 7. numpy for the portable Python ---------------------------------------------
Add-Step 'numpy' 'numpy for the portable Python (one wheel from PyPI, no pip, no admin)' {
    $Beta.NumpySha256
} {
    (Test-Path -LiteralPath (Join-Path $PyDeps 'numpy\__init__.py')) -and
        ((Invoke-Tool "$Tools\python\python.exe" @('-c', 'import numpy; print(numpy.__version__)') $Root -Quiet) -eq 0)
} {
    $whl = Join-Path $Dl $Beta.NumpyFile
    Get-Download $Beta.NumpyUrl $whl $Beta.NumpySha256
    $x = Join-Path $Dl 'numpy-wheel'
    Expand-ZipTo $whl $x
    if (Test-Path -LiteralPath $PyDeps) { Remove-Item -LiteralPath $PyDeps -Recurse -Force }
    New-Item -ItemType Directory -Force -Path $PyDeps | Out-Null
    foreach ($e in Get-ChildItem -LiteralPath $x) { Move-Item -LiteralPath $e.FullName -Destination $PyDeps }
    Remove-Item -LiteralPath $x -Recurse -Force
    # the embeddable Python ignores PYTHONPATH when a ._pth file exists: add the folder there (the path is relative to that file)
    $pth = Get-ChildItem -LiteralPath (Join-Path $Tools 'python') -Filter 'python*._pth' | Select-Object -First 1
    if (-not $pth) { Fail 'The portable Python has no python*._pth file; cannot add numpy.' }
    $rel = '..\..\pydeps'
    $txt = [IO.File]::ReadAllLines($pth.FullName)
    if ($txt -notcontains $rel) { [IO.File]::WriteAllLines($pth.FullName, @($txt + $rel), (New-Object Text.ASCIIEncoding)) }
    Invoke-ToolOk 'importing numpy' "$Tools\python\python.exe" @('-c', 'import numpy; print("numpy", numpy.__version__)')
}

# 8. recompiler tools and libraries ------------------------------------------------
Add-Step 'setup' 'Recompiler set-up (graphics and window libraries, the translator tools)' {
    $Beta.PnrBase
} {
    (Test-Path -LiteralPath (Join-Path $Pnr 'third_party\wgpu-native\lib\libwgpu_native.a')) -and (Test-Path -LiteralPath (Join-Path $Pnr 'build\tools\eerecomp.exe')) -and
        (Test-Path -LiteralPath (Join-Path $Pnr 'build\tools\vurecomp.exe'))
} {
    Invoke-ToolOk 'setup.sh' "$Tools\mingit\usr\bin\bash.exe" @('scripts/setup.sh', '--native-only') $Pnr -Quiet
}

# 9. translate the game, record the vector programs -------------------------------------
Add-Step 'aot' 'Translate the game program and record its vector programs (about 5 minutes)' {
    $Beta.SlusMd5.ToUpperInvariant()   # B88: the pinned MD5 of SLUS_201.34 (verified when it is unpacked); the file itself may be gone
} {
    (Test-Path -LiteralPath (Join-Path $Pnr 'games\skyo_aot\disc.iso')) -and ((Get-Item -LiteralPath (Join-Path $Pnr 'games\skyo_aot\disc.iso')).Length -eq $Beta.IsoSize) -and (Test-Path -LiteralPath (Join-Path $Pnr 'games\skyo_aot\vu1')) -and
        (@(Get-ChildItem -LiteralPath (Join-Path $Pnr 'games\skyo_aot\vu1') -ErrorAction SilentlyContinue).Count -gt 10)
} {
    # B213: what 'synth' adds goes into the folder this step fills: its marker must not outlive that folder (an update deletes it)
    Remove-Item -LiteralPath (Join-Path $StateDir 'synth.ok') -ErrorAction SilentlyContinue
    Use-Env @{ VULKAN_SDK = $VkDir } {
        Invoke-ToolOk 'port.sh skyo_aot' "$Tools\mingit\usr\bin\bash.exe" @('scripts/port.sh', 'skyo_aot', (ConvertTo-Fwd $IsoDest), '--native-only') $Pnr -Quiet
    }
    $d = Join-Path $Pnr 'games\skyo_aot\disc.iso'
    if (-not (Test-Path -LiteralPath $d) -or (Get-Item -LiteralPath $d).Length -ne (Get-Item -LiteralPath $IsoDest).Length) {
        Say '  the disc image could not be hard-linked for the game folder (exFAT / FAT32?); copying it (2.3 GB)'
        Copy-Verified $IsoDest $d
        Say "  copied: $d"
    }
    else { Say "  disc image for games\skyo_aot: $(if (Test-FileHardLinked $d) { 'hard link' } else { 'a file of its own' })" }
}

Add-Step 'synth' 'Make the vector programs that exploring cannot reach' {
    $e = Join-Path $Root 'tools\vu_aot_entries.txt'
    "entries=$(if (Test-Path -LiteralPath $e) { (Get-FileHash -LiteralPath $e -Algorithm SHA256).Hash } else { 'none' })|" + (Get-FilesHash @((Join-Path $Root 'tools\vu_aot_synth.py')))
} {
    $false   # no output of its own to test: the marker (with its key) decides
} {
    Ensure-Disc
    $vu1 = Join-Path $Pnr 'games\skyo_aot\vu1'
    $a = @('-I', (Join-Path $Root 'tools\vu_aot_synth.py'), (Join-Path $Disc 'SLUS_201.34'), $vu1, $vu1)
    $e = Join-Path $Root 'tools\vu_aot_entries.txt'
    if (Test-Path -LiteralPath $e) { $a += "--entries=$e"; Say '  with the list of extra entry points (tools\vu_aot_entries.txt)' }
    else { Say '  without tools\vu_aot_entries.txt (16 entry points fewer; the game still runs, those parts use the slower interpreter)' }
    Invoke-ToolOk 'vu_aot_synth' "$Tools\python\python.exe" $a $Root
}

# 10. far land and scenery ------------------------------------------------------------
# B88: farland.bin (the same data as the ring file, without the split-off skirts) is no longer built: the terrain heights come from farland_ring.bin
# (byte-identical result). With -NoFarLand only the heights are made, from a heights-only temporary file (no albedo maps: much faster).
$FarDir = Join-Path $Root 'build\farland'
function Invoke-Far([string]$what, [string[]]$argv) {
    $t = Get-Date
    Invoke-ToolOk $what "$Tools\python\python.exe" $argv $Root -Quiet
    Say ("  {0}: {1} s" -f $what, [int]((Get-Date) - $t).TotalSeconds)
}
if (-not $NoFarLand) {
    Add-Step 'farland' 'Far land, scenery, sea-level cliffs and terrain heights (numpy; about 0.7 GB)' {
        Get-FilesHash @((Join-Path $Root 'tools\farland'))
    } {
        Test-FilesNonEmpty @((Join-Path $FarDir 'farland_ring.bin'), (Join-Path $FarDir 'farobj.bin'), (Join-Path $FarDir 'farland_seaskirt.bin'), (Join-Path $FarDir 'heightmap.bin'))
    } {
        Ensure-Disc
        New-Item -ItemType Directory -Force -Path $FarDir | Out-Null
        $T = Join-Path $Root 'tools\farland'
        $old = Join-Path $FarDir 'farland.bin'
        if (Test-Path -LiteralPath $old) { Say '  removing farland.bin of an older install (no longer used)'; Remove-Item -LiteralPath $old -Force }
        $ring = Join-Path $FarDir 'farland_ring.bin'
        Invoke-Far 'far land' @((Join-Path $T 'build_farland.py'), '--mpd', (Join-Path $Disc 'SO.MPD'), '--split-skirts', '--out', $ring)
        Invoke-Far 'scenery' @((Join-Path $T 'build_farobj.py'), '--mpd', (Join-Path $Disc 'SO.MPD'), '--amd', (Join-Path $Disc 'EDAT\OBJ.AMD'), '--aim', (Join-Path $Disc 'EDAT\IMAGE.AIM'), '--out', (Join-Path $FarDir 'farobj.bin'))
        Invoke-Far 'sea-level cliffs' @((Join-Path $T 'build_seaskirt.py'), '--ring', $ring, '--out', (Join-Path $FarDir 'farland_seaskirt.bin'))
        Invoke-Far 'terrain heights' @((Join-Path $T 'build_heightmap.py'), '--far', $ring, '--out', (Join-Path $FarDir 'heightmap.bin'))
    }
    # B89: the SMART mist map (farland_smartfog2.bin), made from the ring file by a small survey (survey_farland.py: numpy, about 2 minutes)
    # and the generator build_smartfog2.py with the tracked list of clear zones (smartfog_clear_zones.csv). The two survey files are deleted at the end.
    Add-Step 'smartmist' 'SMART mist map of the far land (numpy; 6 MB)' {
        $T = Join-Path $Root 'tools\farland'
        $rf = Join-Path $FarDir 'farland_ring.bin'
        $ri = if (Test-Path -LiteralPath $rf) { (Get-Item -LiteralPath $rf).Length } else { 0 }
        (Get-FilesHash @((Join-Path $T 'survey_farland.py'), (Join-Path $T 'build_smartfog2.py'), (Join-Path $T 'smartfog_clear_zones.csv'))) + "|ring $ri"
    } {
        Test-FilesNonEmpty @((Join-Path $FarDir 'farland_smartfog2.bin'))
    } {
        $T = Join-Path $Root 'tools\farland'
        $ring = Join-Path $FarDir 'farland_ring.bin'
        if (-not (Test-FilesNonEmpty @($ring))) { Fail 'The far land (farland_ring.bin) is missing: the SMART mist map is made from it. Run this again; the far land step comes first.' }
        $tmp = Join-Path $FarDir 'smart_tmp'
        try {
            Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
            New-Item -ItemType Directory -Force -Path $tmp | Out-Null
            Invoke-Far 'survey of the far land' @((Join-Path $T 'survey_farland.py'), '--ring', $ring, '--out-dir', $tmp)
            Invoke-Far 'SMART mist map' @((Join-Path $T 'build_smartfog2.py'), '--raster', (Join-Path $tmp 'raster_class.npz'), '--spots', (Join-Path $tmp 'bad_spots.csv'), '--runways', (Join-Path $T 'smartfog_clear_zones.csv'), '--out', (Join-Path $FarDir 'farland_smartfog2.bin'))
        }
        finally { Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue }
    }
}
else {
    Add-Step 'heights' 'Terrain heights for the landing guide (far land skipped: numpy)' {
        Get-FilesHash @((Join-Path $Root 'tools\farland'))
    } {
        Test-FilesNonEmpty @((Join-Path $FarDir 'heightmap.bin'))
    } {
        Ensure-Disc
        New-Item -ItemType Directory -Force -Path $FarDir | Out-Null
        $T = Join-Path $Root 'tools\farland'
        $tmp = Join-Path $FarDir 'heights_only.tmp'
        try {
            Invoke-Far 'terrain mesh (no textures baked)' @((Join-Path $T 'build_farland.py'), '--mpd', (Join-Path $Disc 'SO.MPD'), '--split-skirts', '--heights-only', '--out', $tmp)
            Invoke-Far 'terrain heights' @((Join-Path $T 'build_heightmap.py'), '--far', $tmp, '--out', (Join-Path $FarDir 'heightmap.bin'))
        }
        finally { Remove-Item -LiteralPath $tmp, "$tmp.tex.tmp" -Force -ErrorAction SilentlyContinue }
    }
}

# B144: farobj.bin carries the revision of the builder that made it (header offset 28; build_farobj.py FAROBJ_REV). An older file is rebuilt, also when the
# far land is unticked (the game reads an old file left from an earlier install). No far land and no file: nothing to do.
function Get-FarObjRev([string]$file) {
    if (-not (Test-Path -LiteralPath $file)) { return -1 }
    $h = New-Object byte[] 48
    $s = [IO.File]::OpenRead($file)
    try { $got = $s.Read($h, 0, 48) } finally { $s.Dispose() }
    if ($got -ne 48 -or [Text.Encoding]::ASCII.GetString($h, 0, 4) -ne 'SKOB') { return 0 }
    [int64][BitConverter]::ToUInt32($h, 28)
}
function Get-FarObjWantRev {
    $m = Select-String -LiteralPath (Join-Path $Root 'tools\farland\build_farobj.py') -Pattern '^FAROBJ_REV\s*=\s*(\d+)' | Select-Object -First 1
    if (-not $m) { Fail 'tools\farland\build_farobj.py has no FAROBJ_REV line.' }
    [int64]$m.Matches[0].Groups[1].Value
}
Add-Step 'farobj' 'Far scenery file is up to date (farobj.bin)' {
    "rev $(Get-FarObjWantRev)|far $(-not $NoFarLand)"
} {
    $have = Get-FarObjRev (Join-Path $FarDir 'farobj.bin')
    ($have -ge (Get-FarObjWantRev)) -or ($have -lt 0 -and $NoFarLand)
} {
    $f = Join-Path $FarDir 'farobj.bin'
    $want = Get-FarObjWantRev
    $have = Get-FarObjRev $f
    if ($have -ge $want) { Say "  farobj.bin is current (revision $have): left alone" }
    elseif ($have -lt 0 -and $NoFarLand) { Say '  no farobj.bin (far land skipped): nothing to do' }
    else {
        if ($have -lt 0) { Say "  farobj.bin is missing: building it (revision $want)" }
        else { Say "  farobj.bin is old (revision $have; this version makes revision $want): rebuilding it" }
        Ensure-Disc
        New-Item -ItemType Directory -Force -Path $FarDir | Out-Null
        Invoke-Far 'scenery' @((Join-Path $Root 'tools\farland\build_farobj.py'), '--mpd', (Join-Path $Disc 'SO.MPD'), '--amd', (Join-Path $Disc 'EDAT\OBJ.AMD'), '--aim', (Join-Path $Disc 'EDAT\IMAGE.AIM'), '--out', $f)
        $now = Get-FarObjRev $f
        if ($now -lt $want) { Fail "farobj.bin was rebuilt but reads revision $now, expected $want." }
        Say "  farobj.bin rebuilt (revision $now)"
    }
}

# B242: data made from the disc's land that the game can do without: the trees of the forests (and, later, the ground). One entry per builder:
# Script (tools\farland), Args after the script, Out (files in build\farland), Lost (what the player misses without it).
$LandData = @(
    @{ Script = 'build_forest.py'; Args = @('--ring', (Join-Path $FarDir 'farland_ring.bin'), '--mpd', (Join-Path $Disc 'SO.MPD'), '--farobj', (Join-Path $FarDir 'farobj.bin'), '--out-dir', $FarDir)
       Out = @('forest.bin', 'ground.bin'); Lost = 'no tree crowns' }
    # B258: B240/B243's ground data (docs\GROUND.md); needs ground.bin of build_forest.py above
    @{ Script = 'build_ground.py'; Args = @('--ring', (Join-Path $FarDir 'farland_ring.bin'), '--ground', (Join-Path $FarDir 'ground.bin'), '--heightmap', (Join-Path $FarDir 'heightmap.bin'), '--out-dir', $FarDir)
       Out = @('ground_tex.bin', 'ground_detail.bin', 'valley.bin'); Lost = 'no ground detail, valley shading, bushes, stones or river water' }
    # B274: daylight under rock for the caves (docs\CAVES.md); compiled from C++ by the wrapper
    @{ Script = 'build_cavelight.py'; Args = @('--ring', (Join-Path $FarDir 'farland_ring.bin'), '--out', (Join-Path $FarDir 'cavelight.bin'))
       Out = @('cavelight.bin'); Lost = 'no natural light in caves and no lamp' }
)
function Test-LandData { foreach ($d in $LandData) { foreach ($o in $d.Out) { if (-not (Test-FilesNonEmpty @((Join-Path $FarDir $o)))) { return $false } } } $true }
if (-not $NoFarLand) {
    Add-Step 'landdata' 'Forests and ground detail (numpy; about 0.5 GB more disk space, 4 to 15 minutes)' {
        (Get-FilesHash @((Join-Path $Root 'tools\farland'))) + "|farobj $(Get-FarObjWantRev)"
    } {
        Test-LandData
    } {
        Ensure-Disc
        $free = (Get-DriveFacts $FarDir).Free
        foreach ($d in $LandData) {
            if ($free -ge 0 -and $free -lt 1.5GB) { Say "  WARNING: less than 1.5 GB free on this drive: $($d.Script) skipped, $($d.Lost). Free some space and run Install / update again."; continue }
            $t = Get-Date
            $rc = Invoke-Tool "$Tools\python\python.exe" (@((Join-Path $Root "tools\farland\$($d.Script)")) + $d.Args) $Root -Quiet
            if ($rc -ne 0) { Say "  WARNING: $($d.Script) failed (exit code $rc, see the log): $($d.Lost). The game works without it."; foreach ($o in $d.Out) { Remove-Item -LiteralPath (Join-Path $FarDir $o) -Force -ErrorAction SilentlyContinue } }
            else { Say ("  {0}: {1} s" -f $d.Script, [int]((Get-Date) - $t).TotalSeconds) }
        }
    }
}

# 11/12. the programs ---------------------------------------------------------------
function Get-BuildKey { "$(Get-FilesHash @((Join-Path $Root 'src\vr'), (Join-Path $Root 'tools\build_skyo_vr.sh'), (Join-Path $Root 'tools\build_skyo_flat.sh'), (Join-Path $Root 'tools\pnr_patches'), (Join-Path $Root 'config'), (Join-Path $Root 'src\ra\skyo_ra_game.c'), (Join-Path $Root 'src\ra\skyo_ra_game.h')))|$($Beta.RaSha256)" }
# B166: rcheevos (pinned), for achievements in the game and the launcher's helper. '' = it could not be had: everything else goes on.
function Get-RaSources {
    try {
        $zip = Join-Path $Dl 'rcheevos.zip'
        $x = Join-Path $Dl 'rcheevos-src'
        if (-not ((Test-Path -LiteralPath $zip) -and (Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant() -eq $Beta.RaSha256)) { Get-Download $Beta.RaUrl $zip $Beta.RaSha256 }
        Expand-ZipTo $zip $x
        (Get-ChildItem -LiteralPath $x -Directory | Select-Object -First 1).FullName
    }
    catch {
        Say "  rcheevos (for achievements) could not be fetched: $($_.Exception.Message)"
        ''
    }
}
# Builds one program. With rcheevos at hand it has achievements; if that build fails, it is built again without them.
function Build-Game([string]$game, [hashtable]$vars, [string]$script) {
    $src = Get-RaSources
    $ra = 'no-source'
    Reset-GameDir $game
    $e = $vars.Clone(); $e['SKYO_RA_SOURCES'] = ''; $e['SKYO_RA_TEST_BUILD'] = '0'
    if ($src) {
        $with = $e.Clone(); $with['SKYO_RA_SOURCES'] = (ConvertTo-Fwd $src); $with['CC'] = 'x86_64-w64-mingw32-clang.exe'
        Use-Env $with { $script:raRc = Invoke-Tool "$Tools\mingit\usr\bin\bash.exe" @($script) $Root -Quiet }
        if ($script:raRc -eq 0) { $ra = 'yes' }
        else {
            Say "  building $game with achievements failed (exit code $($script:raRc)); building it without them (the log has the reason)"
            $ra = 'compile-failed'
            Reset-GameDir $game
        }
    }
    if ($ra -ne 'yes') { Use-Env $e { Invoke-ToolOk "Building $game" "$Tools\mingit\usr\bin\bash.exe" @($script) $Root -Quiet } }
    [IO.File]::WriteAllText((Get-RaMarker $Pnr $game), "$ra`r`n")
    if ($ra -ne 'yes') { Say "  $game is built WITHOUT achievements; everything else is as usual" }
}
# The build scripts copy the vector program set into games\<game> only when that folder is new, so a rebuild (changed inputs, an update, an interrupted
# build) starts from scratch: the game folder, its generated code and its build folder are removed first (about 40 s to build again).
function Reset-GameDir([string]$game) {
    Save-HotasInis   # B152
    foreach ($d in @((Join-Path $Pnr "games\$game"), (Join-Path $Pnr "generated\$game"), (Join-Path $Pnr "build\native-$game"))) {
        if (Test-Path -LiteralPath $d) { Remove-Item -LiteralPath $d -Recurse -Force }
    }
}
$buildEnv = @{ SKYO_RETCOMM = '0'; VULKAN_SDK = $VkDir; SKYO_OPENXR_DIR = (ConvertTo-Fwd $OxrDir) }
if ($Build -ne 'flat') {
    Add-Step 'build-vr' "Build the VR program ($($Beta.VrGame))" {
        (Get-BuildKey) + '|' + (Get-FilesHash @((Join-Path $Pnr 'games\skyo_aot\vu1')))
    } {
        (Test-Path -LiteralPath (Join-Path $Pnr "build\native-$($Beta.VrGame)\ps2run.exe")) -and (Test-Path -LiteralPath (Join-Path $Pnr "games\$($Beta.VrGame)\patches.txt")) -and ([string](Get-Content -LiteralPath (Get-RaMarker $Pnr $Beta.VrGame) -TotalCount 1 -ErrorAction SilentlyContinue) -notin 'no-source', 'compile-failed')
    } {
        $e = $buildEnv.Clone(); $e['SKYO_VR_GAME'] = $Beta.VrGame; $e['SKYO_VR_PNR_DIR'] = (ConvertTo-Fwd $Pnr)
        Build-Game $Beta.VrGame $e 'tools/build_skyo_vr.sh'
    }
}
if ($Build -ne 'vr') {
    Add-Step 'build-flat' "Build the flat-screen program ($($Beta.FlatGame))" {
        (Get-BuildKey) + '|' + (Get-FilesHash @((Join-Path $Pnr 'games\skyo_aot\vu1')))
    } {
        (Test-Path -LiteralPath (Join-Path $Pnr "build\native-$($Beta.FlatGame)\ps2run.exe")) -and (Test-Path -LiteralPath (Join-Path $Pnr "games\$($Beta.FlatGame)\patches.txt")) -and ([string](Get-Content -LiteralPath (Get-RaMarker $Pnr $Beta.FlatGame) -TotalCount 1 -ErrorAction SilentlyContinue) -notin 'no-source', 'compile-failed')
    } {
        $e = $buildEnv.Clone(); $e['SKYO_FLAT_GAME'] = $Beta.FlatGame; $e['SKYO_FLAT_PNR'] = (ConvertTo-Fwd $Pnr); $e['SKYO_FLAT_SEED'] = (ConvertTo-Fwd (Join-Path $Pnr 'games\skyo_aot'))
        Build-Game $Beta.FlatGame $e 'tools/build_skyo_flat.sh'
    }
}

# The programs import libwinpthread-1.dll (llvm-mingw). A player's PC does not have it, so it is copied from this install's own toolchain to
# beside each ps2run.exe. Runs at every install and update, also when nothing is rebuilt (a rebuild removes the folder: Reset-GameDir).
Add-Step 'runtime-dll' 'Put the library the game needs beside it (libwinpthread-1.dll)' { "always|$(Get-Date)" } { $false } {
    $src = Join-Path $Tools 'llvm-mingw\x86_64-w64-mingw32\bin\libwinpthread-1.dll'
    foreach ($g in @($Beta.VrGame, $Beta.FlatGame)) {
        $dir = Join-Path $Pnr "build\native-$g"
        if (-not (Test-Path -LiteralPath (Join-Path $dir 'ps2run.exe'))) { continue }
        $dst = Join-Path $dir 'libwinpthread-1.dll'
        if (-not (Test-Path -LiteralPath $src)) {
            if (Test-Path -LiteralPath $dst) { Say "  ${g}: already there (the build tools were removed earlier)"; continue }
            Invoke-ToolOk 'The tool download' "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe" @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', (Join-Path $PSScriptRoot 'vendor\portable.ps1'), '-Dir', $Tools)
            Remove-Item -LiteralPath $ToolsGoneFlag -ErrorAction SilentlyContinue
            Set-ToolPath
        }
        if (-not (Test-Path -LiteralPath $src)) { Fail "libwinpthread-1.dll is missing from the build tools: $src. The game cannot start without it. Delete the folder external\portable\llvm-mingw and press Install again." }
        if (-not (Test-Path -LiteralPath $dst) -or (Get-FileHash -LiteralPath $dst).Hash -ne (Get-FileHash -LiteralPath $src).Hash) { Copy-Item -LiteralPath $src -Destination $dst -Force }
        Say "  ${g}: libwinpthread-1.dll is beside ps2run.exe"
    }
}

# B164: the launcher's RetroAchievements helper. Optional: whatever goes wrong here, the install goes on.
$RaExe = Get-RaExe $Root
# The helper's stamp (beside it) holds the key it was built from and is written only on success: an old helper never hides a failed rebuild.
function Get-RaHelperKey { "$($Beta.RaTag)|$($Beta.RaSha256)|$(Get-RaVersionNumber $Root)|" + (Get-FilesHash @((Join-Path $Root 'src\ra'), (Join-Path $PSScriptRoot 'build_ra.ps1'))) }
function Test-RaHelperBuilt { (Test-Path -LiteralPath $RaExe) -and (Test-Path -LiteralPath "$RaExe.key") -and ([string](Get-Content -LiteralPath "$RaExe.key" -TotalCount 1) -eq (Get-RaHelperKey)) }
Add-Step 'ra' 'The achievements helper for the launcher (rcheevos; optional)' { Get-RaHelperKey } { Test-RaHelperBuilt } {
    try {
        $clang = Join-Path $Tools 'llvm-mingw\bin\x86_64-w64-mingw32-clang.exe'
        if (-not (Test-Path -LiteralPath $clang)) {   # removed after an earlier install (-RemoveTools)
            Invoke-ToolOk 'The tool download' "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe" @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', (Join-Path $PSScriptRoot 'vendor\portable.ps1'), '-Dir', $Tools)
            Remove-Item -LiteralPath $ToolsGoneFlag -ErrorAction SilentlyContinue
            Set-ToolPath
        }
        $src = Get-RaSources
        if (-not $src) { Fail 'rcheevos is not available' }
        $x = Join-Path $Dl 'rcheevos-src'
        New-Item -ItemType Directory -Force -Path (Split-Path -Parent $RaExe) | Out-Null
        Invoke-ToolOk 'Building the achievements helper' "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe" @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', (Join-Path $PSScriptRoot 'build_ra.ps1'), '-Clang', $clang, '-Sources', $src, '-Out', $RaExe, '-Version', (Get-RaVersionNumber $Root)) $Root -Quiet
        Copy-Item -LiteralPath (Join-Path $src 'LICENSE') -Destination (Join-Path (Split-Path -Parent $RaExe) 'LICENSE-rcheevos.txt') -Force
        Remove-Item -LiteralPath $x, (Join-Path (Split-Path -Parent $RaExe) 'gen') -Recurse -Force -ErrorAction SilentlyContinue
        [IO.File]::WriteAllText("$RaExe.key", "$(Get-RaHelperKey)`r`n")
        Say "  built $RaExe"
    }
    catch {
        Say "  the achievements helper was not built: $($_.Exception.Message)"
        Say '  This does not affect the game. The launcher''s Achievements tab says so; pressing Install / update again tries once more.'
    }
}

# 13. version stamp -----------------------------------------------------------------
Add-Step 'stamp' 'Write the version stamp' { "always|$(Get-Date)" } { $false } {
    $t = Get-VersionText $Root
    $t += "`r`ndisc image: $($Beta.IsoName), MD5 $($Beta.IsoMd5), SLUS_201.34 MD5 $($Beta.SlusMd5)"
    $t += "`r`ntools: vulkan headers $($Beta.VkTag), openxr loader $($Beta.OxrTag), numpy $($Beta.NumpyFile)"
    $e = Join-Path $Root 'tools\vu_aot_entries.txt'
    $t += "`r`nextra vector entry points file: $(if (Test-Path -LiteralPath $e) { 'used' } else { 'not present' })"
    $t += "`r`nbuilt: $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss') on $([Environment]::OSVersion.VersionString), build option $Build"
    [IO.File]::WriteAllText((Join-Path $BetaDir 'version.txt'), $t)
    Say ($t -split "`r`n" | ForEach-Object { "  $_" } | Out-String).TrimEnd()
}

# 14. the launcher's picture (never fails the install: the launcher has its own drawing, and tries again by itself)
Add-Step 'plane' 'Draw the Swordfish for the launcher, from your disc' { "plane|$BetaPlaneVersion" } { Test-Path -LiteralPath (Get-PlanePath $Root) } {
    if (-not $PlaneOn) { Say '  off (SKYO_BETA_PLANE=0)'; return }
    try {
        $p = Start-PlaneRender $Root
        if (-not $p.WaitForExit(120000)) { $p.Kill(); Say '  the picture was not made (it took over two minutes); the launcher shows its own drawing' }
        else { $said = ([string]$p.StandardOutput.ReadToEnd()).Trim(); Say "  $said"; if ($said -notlike 'PLANE OK*') { Say '  (not a fault of the install: the launcher shows its own drawing)' } }
    }
    catch { Say "  the picture was not made ($($_.Exception.Message)); the launcher shows its own drawing" }
}

# ------------------------------------------------------------------ run
$started = Get-Date
$rc = 0
$n = 0
try {
    Say "Sky Odyssey beta build. Install folder: $Root"
    Say "Log: $LogFile"
    if ($Root.Length -gt 70) { Say 'Note: this folder path is long. Windows stops at 260 characters and the compiler has deep folders; a shorter path (for example C:\SkyOdyssey) is safer.' }
    if ([Environment]::OSVersion.Version.Major -lt 10) { Fail 'Windows 10 or 11 (64-bit) is needed.' }
    if (-not [Environment]::Is64BitOperatingSystem) { Fail 'A 64-bit Windows is needed.' }
    $drive = [IO.Path]::GetPathRoot($Root)
    if ($drive -and -not $drive.StartsWith('\\')) {
        $facts = Get-DriveFacts $Root
        $free = $facts.Free
        Say ("Install drive {0}: file system {1}, free space {2:N1} GB, hard links {3}" -f $drive, $facts.Format, ($free / 1GB), $(if ($facts.HardLinks) { 'work (the disc image is linked, not copied)' } else { 'do NOT work (the disc image is copied)' }))
        if ($facts.Format -match '^(FAT|FAT32)$') {
            Fail ("The install folder is on a FAT32 drive ({0}). FAT32 cannot be used: it has no hard links (the 2.3 GB disc image would be copied four times), files stop at 4 GB, and the build needs many small files. Use an NTFS or exFAT drive, or another folder." -f $drive)
        }
        # the disc image: one copy in gamefiles\ (only when it comes from elsewhere), then a link or a copy in each of games\skyo_aot, skyo_beta and skyo_flat_beta
        $need = 6GB
        $copies = 0
        if (-not $facts.HardLinks) { $copies = 3; if (-not (Test-Path -LiteralPath $IsoDest)) { $copies++ } }
        $need += [int64]$copies * $Beta.IsoSize
        if ($copies -gt 0) { Say ('Without hard links the disc image is copied {0} times: about {1:N1} GB more space is needed (about {2:N0} GB in all).' -f $copies, ([int64]$copies * $Beta.IsoSize / 1GB), ($need / 1GB)) }
        if ($free -ge 0 -and $free -lt $need -and -not (Test-Path -LiteralPath (Join-Path $Pnr 'build'))) { Fail ('Not enough free disk space on {0}: {1:N1} GB free, about {2:N0} GB are needed (3.1 GB peak, 2.1 GB stay{3}; 2.3 GB more if the disc image has to be copied). Free some space or use another folder.' -f $drive, ($free / 1GB), ($need / 1GB), $(if ($copies -gt 0) { ", plus $copies disc image copies because this drive has no hard links" } else { '' })) }
    }
    Set-CleanEnv
    Set-GitSafeEnv
    if (Test-Path -LiteralPath (Join-Path $Tools 'llvm-mingw\bin\clang++.exe')) { Set-ToolPath }
    if ($Redo) { foreach ($id in ($Redo -split ',')) { Remove-Item -LiteralPath (Join-Path $StateDir "$id.ok") -ErrorAction SilentlyContinue } }
    if (-not $NoSelfTest) { $selfN = 1 } else { $selfN = 0 }
    $total = $Steps.Count + $selfN
    $n = 0
    $timings = New-Object 'Collections.Generic.List[string]'
    # B88: a step is done when its marker holds the same input key and its outputs are still there
    function Test-StepDone($st) {
        $mk = Join-Path $StateDir "$($st.Id).ok"
        $k = [string](& $st.Key)
        if (-not $Force -and (Test-Path -LiteralPath $mk) -and ((Get-Content -LiteralPath $mk -Raw).Trim() -eq $k)) {
            if ($st.Id -in @('synth', 'stamp') -or (& $st.Sentinel)) { return $true }
        }
        $false
    }
    # B88: the tools removed after the last install (-RemoveTools) are fetched again only when a step that uses them has to run
    function Test-ToolsNeeded {
        foreach ($st in $Steps) {
            if ($st.Id -in @('pnr', 'vulkan', 'openxr', 'setup', 'aot', 'synth', 'build-vr', 'build-flat') -and -not (Test-StepDone $st)) { return $true }
        }
        $false
    }
    foreach ($s in $Steps) {
        $n++
        $marker = Join-Path $StateDir "$($s.Id).ok"
        $key = [string](& $s.Key)
        $done = Test-StepDone $s
        if (-not $done -and $s.Id -eq 'portable' -and (Test-Path -LiteralPath $ToolsGoneFlag) -and -not (Test-ToolsNeeded)) {
            $done = $true; Say '  (llvm-mingw, CMake and MinGit were removed after the last install; nothing needs them now, so they stay off)'
        }
        if ($ForApp) { Say "@beta step $n $total $($s.Id)" }
        if ($done) { Say "[BETA $n/$total] $($s.Title): already done"; continue }
        Say ''
        Say "[BETA $n/$total] $($s.Title)"
        $t0 = Get-Date
        & $s.Run
        Set-Content -LiteralPath $marker -Value $key -Encoding ASCII
        if ($s.Id -eq 'portable') { Set-ToolPath }
        $sec = [int]((Get-Date) - $t0).TotalSeconds
        Say "[BETA $n/$total] done in $sec s"
        $timings.Add(('{0,-12} {1,6} s' -f $s.Id, $sec))
    }
    if (-not $NoSelfTest) {
        $n++
        if ($ForApp) { Say "@beta step $n $total selftest" }
        Say ''
        Say "[BETA $n/$total] Hidden self-test start (the program starts without a window, checks its settings line and ends)"
        $mode = if ($Build -eq 'flat') { 'flat' } else { 'vr' }
        $rc = Invoke-Tool "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe" @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', (Join-Path $PSScriptRoot 'selftest.ps1'), '-Root', $Root, '-Mode', $mode)
        if ($rc -ne 0) { Fail "The self-test failed (exit code $rc). See above and the log: $LogFile" }
        if ($Build -eq 'both') {
            $rc = Invoke-Tool "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe" @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', (Join-Path $PSScriptRoot 'selftest.ps1'), '-Root', $Root, '-Mode', 'flat')
            if ($rc -ne 0) { Fail "The flat self-test failed (exit code $rc). See above and the log: $LogFile" }
        }
    }
    foreach ($note in (Remove-ThirdPartySender $Root)) { Say $note }   # B145
    # B88: clean up after a successful install (each part has its own switch)
    $tc = Get-Date
    $before = Get-FolderBytes $Root
    if (-not $KeepExtracted) {
        if (Test-Path -LiteralPath (Join-Path $Root 'extracted')) { Remove-Item -LiteralPath (Join-Path $Root 'extracted') -Recurse -Force }
        Set-Content -LiteralPath $CleanedFlag -Value 'the unpacked disc files were deleted after a successful install' -Encoding ASCII
        Say 'Deleted extracted\ (the disc files are unpacked again if a step needs them; -KeepExtracted keeps them).'
    }
    if (-not $KeepIntermediates) {
        $del = New-Object 'Collections.Generic.List[string]'
        foreach ($d in @('generated', 'build\native-skyo_aot', 'games\skyo_aot\shots', 'games\skyo_aot\explore_ram.bin')) { $del.Add((Join-Path $Pnr $d)) }
        foreach ($g in @($Beta.VrGame, $Beta.FlatGame)) {
            $del.Add((Join-Path $Pnr "games\$g\shots"))
            $bd = Join-Path $Pnr "build\native-$g"
            if (Test-Path -LiteralPath $bd) { foreach ($f in @(Get-ChildItem -LiteralPath $bd -Force | Where-Object { $_.Name -eq 'CMakeFiles' -or $_.Extension -in @('.a', '.cpp', '.ninja', '.cmake') -or $_.Name -in @('CMakeCache.txt', 'ninja.log') })) { $del.Add($f.FullName) } }
        }
        foreach ($f in @(Get-ChildItem -LiteralPath $Dl -Force -ErrorAction SilentlyContinue)) { $del.Add($f.FullName) }
        foreach ($d in $del) { if (Test-Path -LiteralPath $d) { Remove-Item -LiteralPath $d -Recurse -Force -ErrorAction SilentlyContinue } }
        Say 'Deleted the build leftovers (generated code, object files, downloads; -KeepIntermediates keeps them). A rebuild makes them again.'
    }
    if ($RemoveTools) {
        foreach ($t in @('llvm-mingw', 'cmake', 'mingit')) { $d = Join-Path $Tools $t; if (Test-Path -LiteralPath $d) { Remove-Item -LiteralPath $d -Recurse -Force -ErrorAction SilentlyContinue } }
        Set-Content -LiteralPath $ToolsGoneFlag -Value 'llvm-mingw, cmake and mingit were deleted after a successful install' -Encoding ASCII
        Say 'Deleted the build tools llvm-mingw, cmake and mingit (Install / update downloads them again when needed).'
    }
    $after = Get-FolderBytes $Root
    Say ("Clean-up took {0:N0} s. Install folder (the disc image link not counted): {1:N2} GB before, {2:N2} GB now." -f ((Get-Date) - $tc).TotalSeconds, ($before / 1GB), ($after / 1GB))
    Say ''
    Say ("ALL DONE in {0:N0} s. Start the launcher: tools\beta\SkyOdysseyBeta.cmd" -f ((Get-Date) - $started).TotalSeconds)
    if ($timings.Count -gt 0) { foreach ($t in $timings) { Say "  $t" } }
}
catch {
    $msg = $_.Exception.Message
    Say ''
    Say "ERROR: $msg"
    Say "The build stopped at step $n. Nothing is lost: run the same command again to continue. Log: $LogFile"
    $rc = 1
}
exit $rc
