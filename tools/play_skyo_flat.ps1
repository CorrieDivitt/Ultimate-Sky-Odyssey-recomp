# Starts Sky Odyssey FLAT (the flat-screen build, docs\FLAT_MODE.md): one camera, our renderer in the window, no headset, no OpenXR.
# Use:  powershell -ExecutionPolicy Bypass -File "F:\Sky Odyssey\tools\play_skyo_flat.ps1" flat01
#       -CheckOnly            print what would be started, start nothing
#       -NoCliffVary / -NoCliffRelief / -CliffStrength 1|2   B277 (docs\CLIFFS.md): rock walls without strip shifting / without relief; subtle (1) or strong (2, the default)
#       -Speedrun             B111 / B112 (docs\SPEEDRUN.md): the speedrun timer ON (SKYO_SPEEDRUN=1) with the on-screen timer (SKYO_SPEEDRUN_HUD=1) and the start at Begin Mission (SKYO_SPEEDRUN_AUTOSTART); Numpad * = reset and start, Numpad / = reset
#       -SpeedrunMode run|mission|manual   with -Speedrun: run (default) = Begin Mission starts a run if none is running (full-run practice, later missions split into it); mission = every Begin Mission restarts the timer (single-mission practice); manual = keys only
#       -Ghost                B113 prototype (docs\SPEEDRUN.md "Ghost replays"): SKYO_GHOST=1: records your plane on every flight, saves the fastest clear per stage / mode / aircraft to saves\ghosts\, draws the best one as a ghost plane (flat chase views)
#       -UnlockPlanes         B125: SKYO_UNLOCK_PLANES=all (every aircraft selectable; off by default now)
#       -SrLog                test aid (B110): logs the timer's game signals, incl. the field of every PICITEM.DAT read; -LiveSplit also sends to LiveSplit (B111)
#       -Width 2560 -Height 1080   the window's size at start (default 1600 x 900; any size after that: drag the edge, F11 = borderless full screen)
#       -Windowed             start in a window (this is the default; the switch is only here to say it)
#       -Fullscreen           start in borderless full screen
#                             (a -Width / -Height that does not fit the monitor's work area also starts in borderless full screen; F11 then gives a window of 75 % of the work area, the next F11 goes back to full screen)
#       -Save <file>          another save card (default saves\skyo_owner.ps2: the same card as the VR build)
#       -Pnr <folder>         the runtime folder (default external\ps2-native-recomp); -Data <folder> the project folder that holds saves\ and build\farland\ (default: this project)
#       -InputProbe           B150: log-only input probe for this run (SKYO_INPUT_PROBE=1): input_probe.txt in the run's log folder
#       -Pause                wait for Enter before closing the window on an error
#       -Landing <mode>       the landing guide (25 pulsing yellow to red-orange plates in the air before a runway; docs\LANDING_GUIDE.md): any = on the approach to any runway (all stages, game modes and aircraft), trial = stage 4 and 7 with aircraft 0 to 2 (the trial's rules), off; needs a build that has it (skyo_flat_land, which starts with any)
#       -NoLanding            skyo_flat_land only: start with the landing guide OFF (F12 turns it on in flight)
#       -NoOpenWorld          skyo_flat_land only: start with the open world OFF (Free Flight keeps the game's forbidden areas; docs\OPEN_WORLD.md)
#       skyo_flat_shadow      flat10: the sun shadows of the land (docs\SHADOWS.md Gate B): our own land (build\farland\farland_ring.bin), the sun shadows, the landing guide and the open world, all ON; Shift+F10 = shadows on / off in flight
#       -NoLightning          skyo_flat_light and skyo_flat_menu: the lightning light OFF (the game's own bolt and flash as they are); default full (strength 0.35); Shift+F8 = on / off in flight
#       -NoHighFlight         skyo_flat_menu: Free Flight with the game's own height limit (the engine fades out from 2000 to 3000 m); default: SKYO_FLIGHT_CEILING=15000 (docs\ALTITUDE.md)
#       -NoSportsModel        the *sports builds (B65, docs\SPORTS_MODEL.md): SKYO_SPORTS_MODEL 1 -> 0 (the Sports Model entry, its flight and its look are gone: the ufo build)
#       -NoUfoLook / -NoUfoGlow / -NoDensityHold   the *ufo builds (B63): the UFO look (SKYO_UFO_LOOK 2 -> 0), the propulsion glow (SKYO_UFO_GLOW 1 -> 0), the air density hold above 15.4 km (SKYO_FLIGHT_DENSITY_HOLD 1 -> 0); -NoHighFlight also gives the game's own limit
#       -NoSharpMenus         skyo_flat_menu: menus and briefings as the GS picture again (SKYO_FLAT_MENU3D=0), no menu fog (SKYO_VR_MENU_FOG=0), black sides (SKYO_FLAT_SIDES=black); default: our sharp menu picture, GS fog, auto sides (key Scroll Lock cycles the sides: docs\MENUS.md)
#       -NoShadows            skyo_flat_shadow only: start with the shadows OFF (our land stays; Shift+F10 turns them on in flight)
#       -Build <name>         the game build (default skyo_flat; skyo_flat2 = flat plus the new HUD and the new picture work; skyo_flat3 = flat2 plus smooth motion in all views, docs\FLAT_MODE.md, SMOOTH_OUTSIDE.md; skyo_tex = flat3 plus the 4x texture packs from build\texpack, F10 = packs on / off, docs\TEXPACK.md section 8; skyo_flat5 = skyo_flat4b (stick camera, wide clip margin, clock keys) plus the sun fix, the texture packs (F10) and the hitch work: block timer, log writer thread, disc image in memory; docs\FLAT_MODE.md; skyo_flat6 = skyo_flat5 plus a stick camera whose ground queries cost no game time, no lost fields or flicker with the camera pulled back and low over the sea, docs\FLAT_MODE.md fault 23)
#       skyo_flat_light (default) = skyo_flat8 plus the landing guide (F12), the open world in Free Flight, sun shadows (Shift+F10) and lightning (Shift+F8)
#       skyo_flat8 = skyo_flat7 plus: calm shore foam (SKYO_VR_SEA_FOAM_STYLE), the minimap owner rule (SKYO_VR_MINIMAP_OWNER), F11 that always switches window / full screen (docs\FLAT_MODE.md fault 26)
# Other settings are SKYO_FLAT_* variables (FOV, resolution scale, MSAA, vsync, limiter, HUD safe width): see docs\FLAT_MODE.md. This script clears every SKYO_*/PS2_* variable first.
param([string]$Run = ("flat_" + (Get-Date -Format "yyyy-MM-dd_HH-mm")), [switch]$CheckOnly, [int]$Width = 0, [int]$Height = 0, [switch]$Windowed, [switch]$Fullscreen,
      [string]$Save = "", [string]$Pnr = "", [string]$Data = "", [switch]$Pause, [string]$Build = "skyo_flat_beta", [string]$Landing = "", [switch]$NoLanding, [switch]$NoOpenWorld, [switch]$NoShadows, [switch]$NoLightning, [switch]$NoSharpMenus, [switch]$NoHighFlight, [switch]$NoUfoLook, [switch]$NoUfoGlow, [switch]$NoDensityHold, [switch]$NoSportsModel, [switch]$SrLog, [switch]$UnlockPlanes, [switch]$Speedrun, [switch]$LiveSplit, [switch]$Ghost, [switch]$InputProbe, [switch]$NoCliffVary, [switch]$NoCliffRelief, [ValidateRange(1,2)][int]$CliffStrength = 2, [ValidateSet("manual","run","mission")][string]$SpeedrunMode = "run")

$root = Split-Path -Parent $PSScriptRoot
if ($Data) { $data = $Data }
elseif (Test-Path -LiteralPath (Join-Path $root "build\farland\farland.bin")) { $data = $root }
else { $data = (Resolve-Path (Join-Path $root "..\..") -ErrorAction SilentlyContinue).Path; if (-not $data) { $data = $root } }   # a git worktree under <project>\build\: the data lives in the project
$exeRelPath = "build\native-$Build\ps2run.exe"
if ($Pnr) { $game = $Pnr }
else {   # the runtime folder that holds the flat build: the worktree's own copy while the code is still in the worktree, else the shared one
    $game = $null
    foreach ($c in @((Join-Path $root "..\wt_shadow_pnr"), (Join-Path $data "build\wt_shadow_pnr"), (Join-Path $data "external\ps2-native-recomp"))) {
        if (Test-Path -LiteralPath (Join-Path $c $exeRelPath)) { $game = (Resolve-Path $c).Path; break }
    }
    if (-not $game) { $game = Join-Path $data "external\ps2-native-recomp" }
}
# window size: 2560 x 1440, or smaller when the monitor's work area is smaller (a title bar fits under it); -Width / -Height override
if ($Width -le 0 -or $Height -le 0) {
    $aw = 2560; $ah = 1440
    try { Add-Type -AssemblyName System.Windows.Forms; $wa = [System.Windows.Forms.Screen]::PrimaryScreen.WorkingArea; $aw = [math]::Min(2560, $wa.Width); $ah = [math]::Min(1440, $wa.Height - 40) } catch { }
    if ($Width -le 0) { $Width = $aw }
    if ($Height -le 0) { $Height = $ah }
}
$out  = Join-Path $data "build\flat_owner\$Run"
$outBase = $out; $runN = 1; while (Test-Path -LiteralPath $out) { $runN++; $out = "${outBase}_$runN" }   # B63: never write into an existing run folder: _2, _3 ...
if ($runN -gt 1) { Write-Host "The run folder name '$Run' already exists: using '${Run}_$runN' (logs: $out)." -ForegroundColor Yellow }

function Stop-WithMessage([string]$text) {
    Write-Host ""
    Write-Host $text -ForegroundColor Yellow
    if ($Pause) { Write-Host ""; Read-Host "Press Enter to close this window" | Out-Null }
    exit 1
}

# Start from a clean set, so nothing left over in the terminal can change the run.
Get-ChildItem Env: | Where-Object { $_.Name -like "SKYO_*" -or $_.Name -like "PS2_*" -or $_.Name -eq "XR_RUNTIME_JSON" } | ForEach-Object { Remove-Item ("Env:" + $_.Name) }
$isBeta = ($Build -like "*beta*")   # B69: skyo_flat_beta

if ($Width -lt 320 -or $Height -lt 240) { Stop-WithMessage "-Width / -Height too small (at least 320 x 240)." }
# every real setting is built into the exe (a "flat" set of the VR defaults, vr_bridge.cpp); here only: flat on, the window size, the logs
$settings = [ordered]@{
    SKYO_FLAT            = "1"
    SKYO_FLAT_W          = "$Width"
    SKYO_FLAT_H          = "$Height"
    SKYO_VR_FARLAND_FILE = $(if ($isBeta) { Join-Path $data "build\farland\farland_ring.bin" } else { Join-Path $data "build\farland\farland.bin" })   # (the beta: the ring file of our own land)
    PS2_FRAME_LOG        = (Join-Path $out "frames.txt")
    SKYO_VR_STEER_LOG    = (Join-Path $out "steer.log")
}
if ($Build -like "*land*" -or ($Build -like "*shadow*" -or $Build -like "*light*" -or ($Build -like "*menu*" -or $Build -match "fix|ufo|sports"))) {   # the landing test build (and the shadow test build, which has it too) (skyo_flat_land, docs\LANDING_GUIDE.md, docs\OPEN_WORLD.md): both options on unless switched off here
    if (-not $Landing) { $Landing = if ($NoLanding) { "off" } else { "any" } }
    $settings["SKYO_OPEN_WORLD"] = if ($NoOpenWorld) { "0" } else { "1" }
}
$ringFile = Join-Path $data "build\farland\farland_ring.bin"
if (($Build -like "*shadow*" -or $Build -like "*light*" -or ($Build -like "*menu*" -or $Build -match "fix|ufo|sports"))) {   # the shadow test build (skyo_flat_shadow, docs\SHADOWS.md Gate B): our own land (the ring file) and the sun shadows are ON; -NoShadows starts with the shadows off
    $settings["SKYO_VR_LAND_OWN"] = "1"
    $settings["SKYO_VR_SUN_SHADOWS"] = "1"
    if ($Build -like "*light*" -or ($Build -like "*menu*" -or $Build -match "fix|ufo|sports")) { $settings["SKYO_LIGHTNING"] = $(if ($NoLightning) { "0" } else { "full" }) }   # B58 lightning (docs\LIGHTNING.md): full by default; -NoLightning = off; Shift+F8 = on / off in flight
    $settings["SKYO_VR_FARLAND_FILE"] = $ringFile
    if ($NoShadows) { $settings["SKYO_VR_SHADOW_START"] = "0" }
}
if ($isBeta) {   # B69 (docs\PC_OPTIONS.md): the beta names have every feature built in as a default (vr_bridge.cpp) and a settings file (saves\skyo_settings.ini, written by the in-game PC OPTIONS menu); the switches below only turn one off for this run
    if ($NoLanding -and -not $Landing) { $Landing = "off" }
    if ($NoOpenWorld) { $settings["SKYO_OPEN_WORLD"] = "0" }
    if ($NoShadows) { $settings["SKYO_VR_SHADOW_START"] = "0" }
    if ($NoLightning) { $settings["SKYO_LIGHTNING"] = "0" }
    if ($NoHighFlight) { $settings["SKYO_FLIGHT_CEILING"] = "0" }
    if ($NoUfoLook) { $settings["SKYO_UFO_LOOK"] = "0"; $settings["SKYO_UFO_GLOW"] = "0" }
    if ($NoUfoGlow) { $settings["SKYO_UFO_GLOW"] = "0" }
    if ($NoDensityHold) { $settings["SKYO_FLIGHT_DENSITY_HOLD"] = "0" }
    if ($NoSportsModel) { $settings["SKYO_SPORTS_MODEL"] = "0" }
}
if ($Landing) {   # SKYO_LANDING_GUIDE (docs\LANDING_GUIDE.md): off unless asked for
    if ($Landing -notin @("trial", "any", "anyplane", "on", "1", "off", "0")) { Stop-WithMessage "-Landing: use any, trial or off." }
    $settings["SKYO_LANDING_GUIDE"] = $Landing
}
if ($NoSharpMenus) { $settings["SKYO_FLAT_MENU3D"] = "0"; $settings["SKYO_VR_MENU_FOG"] = "0"; $settings["SKYO_FLAT_SIDES"] = "black" }   # docs\MENUS.md: the menu pictures as before B60
if (($Build -like "*menu*" -or $Build -match "fix|ufo|sports")) { $settings["SKYO_FLIGHT_CEILING"] = $(if ($NoHighFlight) { "0" } elseif (($Build -like "*ufo*" -or $Build -like "*sports*")) { "30000" } else { "15000" }) }   # docs\ALTITUDE.md: Free Flight without the 3000 m engine fade-out; -NoHighFlight = the game's own limit
if (($Build -like "*ufo*" -or $Build -like "*sports*")) {   # B63 (docs\UFO_LOOK.md, docs\ALTITUDE.md): the UFO look B with the propulsion glow, and the air density held at its minimum above 15.4 km in Free Flight (ceiling 30000 m above)
    $settings["SKYO_UFO_LOOK"] = $(if ($NoUfoLook) { "0" } else { "2" })
    $settings["SKYO_UFO_GLOW"] = $(if ($NoUfoGlow -or $NoUfoLook) { "0" } else { "1" })
    $settings["SKYO_FLIGHT_DENSITY_HOLD"] = $(if ($NoDensityHold) { "0" } else { "1" })
}
if ($Build -like "*sports*") {   # B65 (docs\SPORTS_MODEL.md): the Sports Model, a third UFO in Free Flight (after the gold UFO in the Select Aircraft list); -NoSportsModel = exactly the ufo build
    $settings["SKYO_SPORTS_MODEL"] = $(if ($NoSportsModel) { "0" } else { "1" })
}
if ($UnlockPlanes) { $settings["SKYO_UNLOCK_PLANES"] = "all" }   # B125: every aircraft selectable (default OFF since B125; also PC OPTIONS > GAME > UNLOCK ALL PLANES); a game saved while ON keeps them
if ($SrLog) { $settings["SKYO_SR_LOG"] = "1" }   # B110 (docs\SPEEDRUN.md): test aid, logs the speedrun timer signals on change; no behaviour change
if ($Speedrun -or $LiveSplit) {   # B111 / B112 (docs\SPEEDRUN.md): the speedrun timer; Numpad * = reset and start, Numpad / = reset; split file saves\skyo_speedrun.ini
    $settings["SKYO_SPEEDRUN"] = "1"
    $settings["SKYO_SPEEDRUN_HUD"] = "1"   # B112: the on-screen timer
    $settings["SKYO_SPEEDRUN_AUTOSTART"] = $(switch ($SpeedrunMode) { "manual" { "0" } "run" { "1" } "mission" { "2" } })   # B112: Begin Mission starts the timer (run: if none runs; mission: every time; manual: Numpad * only)
}
if ($Ghost) { $settings["SKYO_GHOST"] = "1" }   # B113: the ghost prototype (records, saves, draws in the flat chase views); off without the switch
if ($LiveSplit) { $settings["SKYO_LIVESPLIT"] = "1" }   # B111: also sends starttimer / split / reset to LiveSplit's pipe (LiveSplit running, its server started)
if ($InputProbe) { $settings["SKYO_INPUT_PROBE"] = "1" }   # B150: log only
if ($NoCliffVary) { $settings["SKYO_VR_CLIFF_VARY"] = "0" }   # B277 (docs\CLIFFS.md): no strip shifting on rock walls
if ($NoCliffRelief) { $settings["SKYO_VR_CLIFF_RELIEF"] = "0" }   # B277: no relief on cliff faces
if ($PSBoundParameters.ContainsKey("CliffStrength")) { $settings["SKYO_VR_CLIFF_STRENGTH"] = "$CliffStrength" }   # B277: 1 subtle, 2 strong; without it PC OPTIONS > PICTURE > CLIFFS decides
foreach ($k in $settings.Keys) { Set-Item ("Env:" + $k) $settings[$k] }

if ($Save -and -not [IO.Path]::IsPathRooted($Save)) { $Save = Join-Path $data $Save }   # B153: a short path means the project folder (the game starts in another folder)
$savePath = if ($Save) { $Save } else { Join-Path $data "saves\skyo_owner.ps2" }
$exeRel = $exeRelPath
$files = @(
    @{ Path = (Join-Path $game $exeRel);                          What = "the game program ($exeRel)";                               Fix = "Build it first: bash tools/build_skyo_flat.sh (docs\FLAT_MODE.md)." },
    @{ Path = (Join-Path $game "games\$Build\patched\SLUS_201.34"); What = "the patched game file (games\$Build\patched\SLUS_201.34)"; Fix = "Build it first: bash tools/build_skyo_flat.sh." },
    @{ Path = (Join-Path $game "games\$Build\disc.iso");           What = "the disc image (games\$Build\disc.iso)";                  Fix = "It is a link to your Sky Odyssey disc image; the build step makes it." },
    @{ Path = (Join-Path $game "games\$Build\patches.txt");        What = "the patch list (games\$Build\patches.txt)";               Fix = "Build it first: bash tools/build_skyo_flat.sh." },
    @{ Path = (Join-Path $data "build\farland\farland.bin");       What = "the far-land data (build\farland\farland.bin)";           Fix = "Make it with: python tools\farland\build_farland.py" },
    @{ Path = $(if ($isBeta -or ($Build -like "*shadow*" -or $Build -like "*light*" -or ($Build -like "*menu*" -or $Build -match "fix|ufo|sports"))) { $ringFile } else { Join-Path $data "build\farland\farland.bin" }); What = "the land data of this build (the ring file for the shadow build)"; Fix = "Make it with: python tools\farland\build_farland.py --split-skirts --out build\farland\farland_ring.bin" },
    @{ Path = (Join-Path $data "build\farland\farobj.bin");        What = "the far-object data (build\farland\farobj.bin)";          Fix = "Make it with: python tools\farland\build_farobj.py" },
    @{ Path = $savePath;                                           What = "the save card ($savePath)";                                Fix = "Copy your save card to that place." }
)

if ($CheckOnly) {
    "build = $Build (flat screen; built-in flat defaults, only SKYO_FLAT*, the far-land file and two log files are set here)"
    Get-ChildItem Env: | Where-Object { $_.Name -like "SKYO_*" -or $_.Name -like "PS2_*" -or $_.Name -eq "XR_RUNTIME_JSON" } | ForEach-Object { "{0} = {1}" -f $_.Name, $_.Value }
    "start: $(if ($Fullscreen) { 'borderless full screen' } else { 'window' }) ${Width} x ${Height}"
    foreach ($f in $files) { "{0}: {1}" -f $f.What, (Test-Path -LiteralPath $f.Path) }
    "logs: $out"
    return
}

$missing = @($files | Where-Object { -not (Test-Path -LiteralPath $_.Path) })
if ($missing.Count -gt 0) {
    $t = "Sky Odyssey flat cannot start: something it needs is missing.`n"
    foreach ($m in $missing) { $t += "`n  - Missing: $($m.What)`n    $($m.Fix)`n" }
    Stop-WithMessage $t
}

# Tell background helpers to step aside (tools\helper_run.py stops its own runs when it sees this file), and give them a moment.
$lock = Join-Path $data "build\owner_playing.lock"
Set-Content -LiteralPath $lock -Value "$PID" -Encoding ascii
try {
for ($i = 0; $i -lt 20 -and (Get-Process ps2run -ErrorAction SilentlyContinue); $i++) { Start-Sleep -Milliseconds 500 }

if (Get-Process ps2run -ErrorAction SilentlyContinue) {
    Stop-WithMessage "The game is already running. Close it first, then start it again."
}

New-Item -ItemType Directory -Force $out | Out-Null
Set-Location $game
$card = '"' + $savePath + '"'
$mode = if ($Fullscreen) { "--fullscreen" } else { "--window" }
Write-Host "Starting Sky Odyssey FLAT ($Build), ${Width} x ${Height}. Logs: $out   (F11 = full screen on / off)"
$p = Start-Process -PassThru -FilePath ".\$exeRel" `
    -ArgumentList "games/$Build/patched/SLUS_201.34 --disc games/$Build/disc.iso $mode --game-dir games/$Build --memcard $card --patches games/$Build/patches.txt" `
    -RedirectStandardError (Join-Path $out "stderr.txt") -RedirectStandardOutput (Join-Path $out "stdout.txt")
Set-Content -LiteralPath $lock -Value "$PID $($p.Id)" -Encoding ascii
$p.WaitForExit()
Write-Host "Game closed."
} finally {   # the lock goes whatever happens: the game closing, an error, Ctrl+C
    Remove-Item -LiteralPath $lock -ErrorAction SilentlyContinue
}
