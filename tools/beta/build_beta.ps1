# Sky Odyssey beta: builds the game on YOUR PC from YOUR disc image. Nothing from the game is ever shipped: the program contains code
# translated from the game, so every tester builds it locally (docs\BETA_BUILD.md, docs\BETA_TESTERS.md).
#
#   powershell -ExecutionPolicy Bypass -File tools\beta\build_beta.ps1 -Iso "D:\Games\Sky Odyssey (USA).iso"
#
# -Iso <file>    your disc image (the USA version, SLUS-20134, MD5 c2c0bc4a5bd51cef46d7aafb1386530f). Needed the first time only.
# -Build <b>     both (default), vr or flat: which programs to build
# -Root <dir>    the install folder (default: the folder that holds tools\)
# -NoSelfTest    skip the hidden start at the end
# -Redo <id>     forget one step and do it again (ids are printed in the log: iso portable extract pnr vulkan openxr numpy setup aot synth farland build-vr build-flat)
# -Force         do every step again
# -ForApp        also print "@beta ..." lines for the launcher window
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
    [switch]$ForApp
)

Set-StrictMode -Version 2
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'

if (-not $Root) { $Root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot) }
$Root = [IO.Path]::GetFullPath($Root).TrimEnd('\')
. (Join-Path $PSScriptRoot 'beta_common.ps1')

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
New-Item -ItemType Directory -Force -Path $LogDir, $StateDir | Out-Null
$LogFile = Join-Path $LogDir ('build_' + (Get-Date -Format 'yyyy-MM-dd_HH-mm-ss') + '.log')
$script:IsoMd5 = ''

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
        if ($linked) { Say "  linked into the install folder (same drive, no copy): $IsoDest" }
        else { Say '  copying the image into the install folder (2.3 GB)...'; Copy-Item -LiteralPath $src -Destination $IsoDest }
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
    Invoke-ToolOk 'The tool download' "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe" $a
}

# 3. the disc files -----------------------------------------------------
Add-Step 'extract' 'Unpack the disc image (files of the disc go to extracted\disc)' {
    $s = Get-Item -LiteralPath $IsoDest -ErrorAction SilentlyContinue
    if ($s) { "$($s.Length)|$($s.LastWriteTimeUtc.Ticks)" } else { 'none' }
} {
    $slus = Join-Path $Disc 'SLUS_201.34'
    (Test-Path -LiteralPath $slus) -and (Test-Path -LiteralPath (Join-Path $Disc 'SO.MPD')) -and
        ((Get-FileHash -LiteralPath $slus -Algorithm MD5).Hash.ToLowerInvariant() -eq $Beta.SlusMd5)
} {
    if (Test-Path -LiteralPath $Disc) { Remove-Item -LiteralPath $Disc -Recurse -Force }
    New-Item -ItemType Directory -Force -Path $Disc | Out-Null
    Invoke-ToolOk 'Unpacking the disc image' "$Tools\python\python.exe" @('-I', (Join-Path $Root 'tools\iso_extract.py'), $IsoDest, $Disc, (Join-Path $Root 'extracted\disc_listing.tsv'))
    $m = (Get-FileHash -LiteralPath (Join-Path $Disc 'SLUS_201.34') -Algorithm MD5).Hash.ToLowerInvariant()
    if ($m -ne $Beta.SlusMd5) { Fail "SLUS_201.34 on the disc has MD5 $m, expected $($Beta.SlusMd5): this is not the USA release 1.10." }
    Say "  game program SLUS_201.34 verified (MD5 $m)"
}

# 4. the recompiler with our patches ---------------------------------------
$PatchFiles = @($Beta.Patches | ForEach-Object { Join-Path $Root "tools\pnr_patches\$_.patch" })
Add-Step 'pnr' "Get ps2-native-recomp ($($Beta.PnrBase.Substring(0,7))) and apply our 12 patches" {
    $Beta.PnrBase + '|' + (Get-FilesHash $PatchFiles)
} {
    $m = Join-Path $Pnr '.skyo_patched'
    (Test-Path -LiteralPath $m) -and ((Get-Content -LiteralPath $m -Raw).Trim() -eq ($Beta.PnrBase + '|' + (Get-FilesHash $PatchFiles)))
} {
    foreach ($p in $PatchFiles) { if (-not (Test-Path -LiteralPath $p)) { Fail "A patch file is missing: $p. The install folder is incomplete." } }
    if (Test-Path -LiteralPath $Pnr) { Say '  removing an unfinished or outdated copy'; Remove-Item -LiteralPath $Pnr -Recurse -Force }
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
    (Get-FileHash -LiteralPath (Join-Path $Disc 'SLUS_201.34') -Algorithm MD5).Hash
} {
    (Test-Path -LiteralPath (Join-Path $Pnr 'games\skyo_aot\disc.iso')) -and (Test-Path -LiteralPath (Join-Path $Pnr 'games\skyo_aot\vu1')) -and
        (@(Get-ChildItem -LiteralPath (Join-Path $Pnr 'games\skyo_aot\vu1') -ErrorAction SilentlyContinue).Count -gt 10)
} {
    Use-Env @{ VULKAN_SDK = $VkDir } {
        Invoke-ToolOk 'port.sh skyo_aot' "$Tools\mingit\usr\bin\bash.exe" @('scripts/port.sh', 'skyo_aot', (ConvertTo-Fwd $IsoDest), '--native-only') $Pnr -Quiet
    }
    $d = Join-Path $Pnr 'games\skyo_aot\disc.iso'
    if (-not (Test-Path -LiteralPath $d)) {
        Say '  the disc image could not be linked for the game folder; copying it (2.3 GB)'
        Copy-Item -LiteralPath $IsoDest -Destination $d
    }
}

Add-Step 'synth' 'Make the vector programs that exploring cannot reach' {
    $e = Join-Path $Root 'tools\vu_aot_entries.txt'
    "entries=$(if (Test-Path -LiteralPath $e) { (Get-FileHash -LiteralPath $e -Algorithm SHA256).Hash } else { 'none' })|" + (Get-FilesHash @((Join-Path $Root 'tools\vu_aot_synth.py')))
} {
    $false   # no output of its own to test: the marker (with its key) decides
} {
    $vu1 = Join-Path $Pnr 'games\skyo_aot\vu1'
    $a = @('-I', (Join-Path $Root 'tools\vu_aot_synth.py'), (Join-Path $Disc 'SLUS_201.34'), $vu1, $vu1)
    $e = Join-Path $Root 'tools\vu_aot_entries.txt'
    if (Test-Path -LiteralPath $e) { $a += "--entries=$e"; Say '  with the list of extra entry points (tools\vu_aot_entries.txt)' }
    else { Say '  without tools\vu_aot_entries.txt (16 entry points fewer; the game still runs, those parts use the slower interpreter)' }
    Invoke-ToolOk 'vu_aot_synth' "$Tools\python\python.exe" $a $Root
}

# 10. far land and scenery ------------------------------------------------------------
$FarDir = Join-Path $Root 'build\farland'
Add-Step 'farland' 'Far land, scenery and terrain heights (numpy)' {
    Get-FilesHash @((Join-Path $Root 'tools\farland'))
} {
    Test-FilesNonEmpty @((Join-Path $FarDir 'farland.bin'), (Join-Path $FarDir 'farland_ring.bin'), (Join-Path $FarDir 'farobj.bin'), (Join-Path $FarDir 'heightmap.bin'))
} {
    New-Item -ItemType Directory -Force -Path $FarDir | Out-Null
    $py = "$Tools\python\python.exe"; $T = Join-Path $Root 'tools\farland'
    Invoke-ToolOk 'far land' $py @((Join-Path $T 'build_farland.py'), '--mpd', (Join-Path $Disc 'SO.MPD'), '--out', (Join-Path $FarDir 'farland.bin')) $Root -Quiet
    Invoke-ToolOk 'far land ring' $py @((Join-Path $T 'build_farland.py'), '--mpd', (Join-Path $Disc 'SO.MPD'), '--split-skirts', '--out', (Join-Path $FarDir 'farland_ring.bin')) $Root -Quiet
    Invoke-ToolOk 'scenery' $py @((Join-Path $T 'build_farobj.py'), '--mpd', (Join-Path $Disc 'SO.MPD'), '--amd', (Join-Path $Disc 'EDAT\OBJ.AMD'), '--aim', (Join-Path $Disc 'EDAT\IMAGE.AIM'), '--out', (Join-Path $FarDir 'farobj.bin')) $Root -Quiet
    Invoke-ToolOk 'terrain heights' $py @((Join-Path $T 'build_heightmap.py'), '--far', (Join-Path $FarDir 'farland.bin'), '--out', (Join-Path $FarDir 'heightmap.bin')) $Root -Quiet
}

# 11/12. the programs ---------------------------------------------------------------
function Get-BuildKey { Get-FilesHash @((Join-Path $Root 'src\vr'), (Join-Path $Root 'tools\build_skyo_vr.sh'), (Join-Path $Root 'tools\build_skyo_flat.sh'), (Join-Path $Root 'tools\pnr_patches'), (Join-Path $Root 'config')) }
# The build scripts copy the vector program set into games\<game> only when that folder is new, so a rebuild (changed inputs, an update, an interrupted
# build) starts from scratch: the game folder, its generated code and its build folder are removed first (about 40 s to build again).
function Reset-GameDir([string]$game) {
    foreach ($d in @((Join-Path $Pnr "games\$game"), (Join-Path $Pnr "generated\$game"), (Join-Path $Pnr "build\native-$game"))) {
        if (Test-Path -LiteralPath $d) { Remove-Item -LiteralPath $d -Recurse -Force }
    }
}
$buildEnv = @{ SKYO_RETCOMM = '0'; VULKAN_SDK = $VkDir; SKYO_OPENXR_DIR = (ConvertTo-Fwd $OxrDir) }
if ($Build -ne 'flat') {
    Add-Step 'build-vr' "Build the VR program ($($Beta.VrGame))" {
        (Get-BuildKey) + '|' + (Get-FilesHash @((Join-Path $Pnr 'games\skyo_aot\vu1')))
    } {
        (Test-Path -LiteralPath (Join-Path $Pnr "build\native-$($Beta.VrGame)\ps2run.exe")) -and (Test-Path -LiteralPath (Join-Path $Pnr "games\$($Beta.VrGame)\patches.txt"))
    } {
        Reset-GameDir $Beta.VrGame
        $e = $buildEnv.Clone(); $e['SKYO_VR_GAME'] = $Beta.VrGame; $e['SKYO_VR_PNR_DIR'] = (ConvertTo-Fwd $Pnr)
        Use-Env $e { Invoke-ToolOk "Building $($Beta.VrGame)" "$Tools\mingit\usr\bin\bash.exe" @('tools/build_skyo_vr.sh') $Root -Quiet }
    }
}
if ($Build -ne 'vr') {
    Add-Step 'build-flat' "Build the flat-screen program ($($Beta.FlatGame))" {
        (Get-BuildKey) + '|' + (Get-FilesHash @((Join-Path $Pnr 'games\skyo_aot\vu1')))
    } {
        (Test-Path -LiteralPath (Join-Path $Pnr "build\native-$($Beta.FlatGame)\ps2run.exe")) -and (Test-Path -LiteralPath (Join-Path $Pnr "games\$($Beta.FlatGame)\patches.txt"))
    } {
        Reset-GameDir $Beta.FlatGame
        $e = $buildEnv.Clone(); $e['SKYO_FLAT_GAME'] = $Beta.FlatGame; $e['SKYO_FLAT_PNR'] = (ConvertTo-Fwd $Pnr); $e['SKYO_FLAT_SEED'] = (ConvertTo-Fwd (Join-Path $Pnr 'games\skyo_aot'))
        Use-Env $e { Invoke-ToolOk "Building $($Beta.FlatGame)" "$Tools\mingit\usr\bin\bash.exe" @('tools/build_skyo_flat.sh') $Root -Quiet }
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
        $free = (New-Object IO.DriveInfo($drive)).AvailableFreeSpace
        Say ("Free space on {0} {1:N1} GB" -f $drive, ($free / 1GB))
        if ($free -lt 8GB -and -not (Test-Path -LiteralPath (Join-Path $Pnr 'build'))) { Fail ('Not enough free disk space on {0}: {1:N1} GB free, about 8 GB are needed. Free some space or use another folder.' -f $drive, ($free / 1GB)) }
    }
    Set-CleanEnv
    if (Test-Path -LiteralPath (Join-Path $Tools 'llvm-mingw\bin\clang++.exe')) { Set-ToolPath }
    if ($Redo) { foreach ($id in ($Redo -split ',')) { Remove-Item -LiteralPath (Join-Path $StateDir "$id.ok") -ErrorAction SilentlyContinue } }
    if (-not $NoSelfTest) { $selfN = 1 } else { $selfN = 0 }
    $total = $Steps.Count + $selfN
    $n = 0
    $timings = New-Object 'Collections.Generic.List[string]'
    foreach ($s in $Steps) {
        $n++
        $marker = Join-Path $StateDir "$($s.Id).ok"
        $key = [string](& $s.Key)
        $done = $false
        if (-not $Force -and (Test-Path -LiteralPath $marker) -and ((Get-Content -LiteralPath $marker -Raw).Trim() -eq $key)) {
            if ($s.Id -in @('synth', 'stamp') -or (& $s.Sentinel)) { $done = $true }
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
