# Builds skyo_ra.exe, the launcher's RetroAchievements helper (src\ra\skyo_ra.c + rcheevos), with a llvm-mingw clang.
# Called by build_beta.ps1's "ra" step; -Test makes the build that may talk to a pretend server on 127.0.0.1 (never shipped, never installed).
#   -Clang    path to x86_64-w64-mingw32-clang.exe
#   -Sources  an unpacked rcheevos source folder (the one with include\ and src\)
#   -Out      the exe to write
#   -Version  numbers only, e.g. 0.4.0 (goes into the User-Agent)
# Plain ASCII.
param(
    [Parameter(Mandatory = $true)][string]$Clang,
    [Parameter(Mandatory = $true)][string]$Sources,
    [Parameter(Mandatory = $true)][string]$Out,
    [Parameter(Mandatory = $true)][string]$Version,
    [switch]$Test,   # pretend server on 127.0.0.1
    [switch]$Dev     # adds the developer command "saveset" (local copy of the set); never shipped
)
Set-StrictMode -Version 2
$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
if ($Version -notmatch '^\d+(\.\d+)*$') { throw "not a version number: $Version" }
if (-not (Test-Path -LiteralPath (Join-Path $Sources 'src\rc_client.c'))) { throw "rcheevos sources not found in $Sources" }
$gen = Join-Path (Split-Path -Parent $Out) 'gen'
New-Item -ItemType Directory -Force -Path $gen | Out-Null
[IO.File]::WriteAllText((Join-Path $gen 'ra_version.h'), "#define SKYO_RA_VERSION `"$Version`"`n")

$fwd = { param($p) '"' + ($p -replace '\\', '/') + '"' }
$files = @(Join-Path $Root 'src\ra\skyo_ra.c')
$files += @('rc_client.c', 'rc_compat.c', 'rc_util.c', 'rc_version.c' | ForEach-Object { Join-Path $Sources "src\$_" })
foreach ($d in 'rapi', 'rcheevos', 'rhash') { $files += @(Get-ChildItem -LiteralPath (Join-Path $Sources "src\$d") -Filter '*.c' | ForEach-Object { $_.FullName }) }
$new = "$Out.new.exe"
$argl = @('-O2', '-s', '-static', '-municode', '-DUNICODE', '-D_UNICODE', '-D_WIN32_WINNT=0x0A00', '-DWINVER=0x0A00', '-DRC_CLIENT_SUPPORTS_HASH', '-DRC_DISABLE_LUA', '-D_CRT_SECURE_NO_WARNINGS', '-Wno-deprecated-declarations')
if ($Test) { $argl += '-DSKYO_RA_TEST' }
if ($Dev) { $argl += '-DSKYO_RA_DEV' }
$argl += @(('-I' + (& $fwd (Join-Path $Sources 'include'))), ('-I' + (& $fwd (Join-Path $Sources 'src'))), ('-I' + (& $fwd (Join-Path $Sources 'src\rcheevos'))), ('-I' + (& $fwd $gen)))
$argl += @($files | ForEach-Object { & $fwd $_ })
$argl += @('-o', (& $fwd $new), '-lwinhttp', '-lcrypt32', '-lpthread')
$rsp = Join-Path $gen 'clang.rsp'   # the command line would be too long for cmd.exe
[IO.File]::WriteAllLines($rsp, [string[]]$argl, (New-Object Text.UTF8Encoding($false)))
$ErrorActionPreference = 'Continue'   # the compiler's warnings are on stderr
& $Clang "@$rsp" 2>&1 | ForEach-Object { "$_" }
$rc = $LASTEXITCODE
$ErrorActionPreference = 'Stop'
if ($rc -ne 0) { throw "clang failed (exit code $rc)" }
Move-Item -LiteralPath $new -Destination $Out -Force
"built $Out ($([int]((Get-Item -LiteralPath $Out).Length / 1KB)) KB, version $Version$(if ($Test) { ', TEST BUILD' }))"
