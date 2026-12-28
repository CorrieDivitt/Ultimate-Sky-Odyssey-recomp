# Starts Sky Odyssey VR. The MAIN build (native-skyo_vr) carries its run-40 settings built in (docs\MAIN_BUILD.md), so no SKYO_*/PS2_* variables are set here.
# Use:  powershell -ExecutionPolicy Bypass -File "F:\Sky Odyssey\tools\play_skyo_vr.ps1" run41
#       -CheckOnly            print what would be started, start nothing
#       -Speedrun             B111 / B112 (docs\SPEEDRUN.md): the speedrun timer ON (SKYO_SPEEDRUN=1) with the on-screen timer (SKYO_SPEEDRUN_HUD=1) and the start at Begin Mission (SKYO_SPEEDRUN_AUTOSTART); Numpad * = reset and start, Numpad / = reset
#       -SpeedrunMode run|mission|manual   with -Speedrun: run (default) = Begin Mission starts a run if none is running (full-run practice, later missions split into it); mission = every Begin Mission restarts the timer (single-mission practice); manual = keys only
#       -Ghost                B113 prototype (docs\SPEEDRUN.md "Ghost replays"): SKYO_GHOST=1: records your plane on every flight, saves the fastest clear per stage / mode / aircraft to saves\ghosts\, draws the best one as a ghost plane (flat chase views)
#       -HudQuad              B123: SKYO_VR_HUD_TARGET=quad: the game's menu panel as an OpenXR quad layer (the way before B123; since B123 the default is "eyes": the panel is drawn inside each eye)
#       -HudEyes              A/B test (VR menu flicker): SKYO_VR_HUD_TARGET=eyes: the game's menu panel is drawn inside each eye instead of as an OpenXR quad layer
#       -UnlockPlanes         B125: SKYO_UNLOCK_PLANES=all (every aircraft selectable; off by default now)
#       -SrLog                test aid (B110): logs the timer's game signals, incl. the field of every PICITEM.DAT read; -LiveSplit also sends to LiveSplit (B111)
#       -Build skyo_vf        the old test build, exactly as before (explicit settings kept below)
#       -Build skyo_rg        any other build folder: started like the main build (built-in defaults)
#       -Build skyo_next      the picture test build (docs\NEXT_BUILD.md): smooth motion, birds, see-through blending, rain and the new sea are ON by default; Home / End / L3 + D-pad down switch them live
#       -Build skyo_next7     run53: the main build plus calm shore foam (SKYO_VR_SEA_FOAM_STYLE=1) and the minimap owner rule (SKYO_VR_MINIMAP_OWNER=1), both ON by default there (docs\NEW_SEA.md)
#       -Build skyo_vland     run54: the main build plus the landing guide on the approach to any runway (F12 toggles it in flight) and the open world in Free Flight; both ON here (docs\LANDING_GUIDE.md, docs\OPEN_WORLD.md)
#       -NoLanding / -NoOpenWorld   skyo_vland only: start with the landing guide / the open world OFF
#       -Build skyo_vshadow   run55: the main build plus our own land and the sun shadows of the land (docs\SHADOWS.md Gate B), the landing guide and the open world; Shift+F10 = shadows on / off in flight
#       -NoLightning          the lightning light OFF (the game's own bolt and flash as they are); default reduced (strength 0.35); Shift+F8 = on / off in flight
#       -NoHighFlight         skyo_vmenu: Free Flight with the game's own height limit (the engine fades out from 2000 to 3000 m); default: SKYO_FLIGHT_CEILING=15000 (docs\ALTITUDE.md)
#       -NoSportsModel        the *sports builds (B65, docs\SPORTS_MODEL.md): SKYO_SPORTS_MODEL 1 -> 0 (the Sports Model entry, its flight and its look are gone: the ufo build)
#       -NoUfoLook / -NoUfoGlow / -NoDensityHold   the *ufo builds (B63): the UFO look (SKYO_UFO_LOOK 2 -> 0), the propulsion glow (SKYO_UFO_GLOW 1 -> 0), the air density hold above 15.4 km (SKYO_FLIGHT_DENSITY_HOLD 1 -> 0); -NoHighFlight also gives the game's own limit
#       -NoSharpMenus         skyo_vmenu: no GS fog on the pause / Game Over / briefing pictures (SKYO_VR_MENU_FOG=0), as before B60
#       -NoShadows            start with the shadows OFF (our land stays; Shift+F10 turns them on)
#       -Save <file>          another save card (default saves\skyo_owner.ps2)
#       -NoHotas              main build: HOTAS input off for this run (sets SKYO_HOTAS=0; HOTAS is on by default since 2026-12-15, docs\MAIN_BUILD.md)
#       -AltCap <m>           B86 test: above 6000 m altitude the game's own far limit is capped at <m> metres (SKYO_FAR_ALT_CAP); our far land still draws
#       -InputProbe           B150: log-only input probe for this run (SKYO_INPUT_PROBE=1): input_probe.txt in the run's log folder
#       -Pause                wait for Enter before closing the window on an error (used by "Play Sky Odyssey VR.cmd")
param([string]$Run = ("run_" + (Get-Date -Format "yyyy-MM-dd_HH-mm")), [switch]$CheckOnly, [string]$Build = "skyo_vr", [string]$Save = "", [switch]$Pause, [switch]$NoHotas, [switch]$NoLanding, [switch]$NoOpenWorld, [switch]$NoShadows, [switch]$NoLightning, [switch]$NoSharpMenus, [switch]$NoHighFlight, [switch]$NoUfoLook, [switch]$NoUfoGlow, [switch]$NoDensityHold, [switch]$NoSportsModel, [int]$AltCap = 0, [switch]$SrLog, [switch]$UnlockPlanes, [switch]$Speedrun, [switch]$LiveSplit, [switch]$Ghost, [switch]$InputProbe, [switch]$HudEyes, [switch]$HudQuad, [switch]$NoCliffVary, [switch]$NoCliffRelief, [ValidateRange(1,2)][int]$CliffStrength = 2, [ValidateSet("manual","run","mission")][string]$SpeedrunMode = "run")

$root = Split-Path -Parent $PSScriptRoot
$proj = if (Test-Path -LiteralPath (Join-Path $root "external\ps2-native-recomp")) { $root } else { (Resolve-Path (Join-Path $root "..\..")).Path }   # a git worktree under <project>\build\: the runtime, data and saves live in the project
$game = Join-Path $proj "external\ps2-native-recomp"
$isBeta = ($Build -like "*beta*")   # B69: skyo_beta
if (($isBeta -or $Build -like "*shadow*" -or $Build -like "*light*" -or ($Build -like "*menu*" -or $Build -match "fix|ufo|sports")) -and (Test-Path -LiteralPath (Join-Path $proj "build\wt_shadow_pnr\build\native-$Build\ps2run.exe"))) { $game = Join-Path $proj "build\wt_shadow_pnr" }   # the shadow build lives in its own runtime copy (it needs the land tag patch the main one does not have)
$out  = Join-Path $proj "build\vr_owner\$Run"
$outBase = $out; $runN = 1; while (Test-Path -LiteralPath $out) { $runN++; $out = "${outBase}_$runN" }   # B63: never write into an existing run folder: _2, _3 ...
if ($runN -gt 1) { Write-Host "The run folder name '$Run' already exists: using '${Run}_$runN' (logs: $out)." -ForegroundColor Yellow }
$full = ($Build -eq "skyo_vr" -or $Build -like "*shadow*" -or $Build -like "*light*" -or ($Build -like "*menu*" -or $Build -match "fix|ufo|sports"))   # builds with the landing guide, the open world, our own land and the sun shadows (the main build since run56)

function Stop-WithMessage([string]$text) {
    Write-Host ""
    Write-Host $text -ForegroundColor Yellow
    if ($Pause) { Write-Host ""; Read-Host "Press Enter to close this window" | Out-Null }
    exit 1
}

# Start from a clean set, so nothing left over in the terminal can change the run.
# (XR_RUNTIME_JSON is cleared for the old test build only; the main build picks SteamVR itself when it is unset, and keeps a value you set on purpose.)
Get-ChildItem Env: | Where-Object { $_.Name -like "SKYO_*" -or $_.Name -like "PS2_*" -or ($Build -eq "skyo_vf" -and $_.Name -eq "XR_RUNTIME_JSON") } |
    ForEach-Object { Remove-Item ("Env:" + $_.Name) }

$old = ($Build -eq "skyo_vf")
if ($old) {
    $settings = [ordered]@{
        XR_RUNTIME_JSON        = "C:\Program Files (x86)\Steam\steamapps\common\SteamVR\steamxr_win64.json"
        SKYO_FAR               = "12000"
        SKYO_FAR_VU0           = "0"
        SKYO_VR_NO_FOG         = "1"
        SKYO_VR_SKY_BAND       = "1"
        SKYO_VR_SKIP_GS3D      = "1"
        SKYO_UNLOCK_PLANES     = "all"
        SKYO_VR_FARLAND_FILE   = (Join-Path $proj "build\farland\farland.bin")
        SKYO_VR_HUD_LAYOUT     = "sphere"
        SKYO_VR_FAROBJ         = "1"
        SKYO_RING_DIST         = "8000"
        SKYO_MARKER_DIST       = "8000"
        SKYO_ANIM_TRIGGER      = "0"
        PS2_FRAME_LOG          = (Join-Path $out "frames.txt")
        SKYO_VR_STEER_LOG      = (Join-Path $out "steer.log")
    }
} else {
    # only the two log files; every real setting is built into the exe (an environment variable you set yourself would override it, but we cleared them above)
    $settings = [ordered]@{
        PS2_FRAME_LOG          = (Join-Path $out "frames.txt")
        SKYO_VR_STEER_LOG      = (Join-Path $out "steer.log")
    }
}
if ($NoHotas -and -not $old) { $settings["SKYO_HOTAS"] = "0" }   # the main build has HOTAS on by default; -Build skyo_vf keeps its own settings
if (($Build -like "*land*" -or $full) -and -not $old) {   # the landing test build: both options on unless switched off
    $settings["SKYO_LANDING_GUIDE"] = if ($NoLanding) { "0" } else { "any" }
    $settings["SKYO_OPEN_WORLD"] = if ($NoOpenWorld) { "0" } else { "1" }
}
$ringFile = Join-Path $proj "build\farland\farland_ring.bin"
if ($full -and -not $old) {   # the shadow test build: our own land (the ring file) and the sun shadows ON
    $settings["SKYO_VR_LAND_OWN"] = "1"
    $settings["SKYO_VR_SUN_SHADOWS"] = "1"
    if ($Build -eq "skyo_vr" -or $Build -like "*light*" -or ($Build -like "*menu*" -or $Build -match "fix|ufo|sports")) { $settings["SKYO_LIGHTNING"] = $(if ($NoLightning) { "0" } else { "reduced" }) }   # B58 lightning (docs\LIGHTNING.md): reduced by default; -NoLightning = off; Shift+F8 = on / off in flight
    $settings["SKYO_VR_FARLAND_FILE"] = $ringFile
    if ($NoShadows) { $settings["SKYO_VR_SHADOW_START"] = "0" }
}
if ($isBeta) { $settings["SKYO_VR_FARLAND_FILE"] = $ringFile; if ($NoLanding) { $settings["SKYO_LANDING_GUIDE"] = "0" } }   # B69: the beta: built-in defaults and the settings file; only our own land's ring file is named here
if ($isBeta) {   # B69 (docs\PC_OPTIONS.md): the beta names have every feature built in as a default (vr_bridge.cpp) and a settings file (saves\skyo_settings.ini, written by the in-game PC OPTIONS menu); the switches below only turn one off for this run
    if ($NoOpenWorld) { $settings["SKYO_OPEN_WORLD"] = "0" }
    if ($NoShadows) { $settings["SKYO_VR_SHADOW_START"] = "0" }
    if ($NoLightning) { $settings["SKYO_LIGHTNING"] = "0" }
    if ($NoHighFlight) { $settings["SKYO_FLIGHT_CEILING"] = "0" }
    if ($NoUfoLook) { $settings["SKYO_UFO_LOOK"] = "0"; $settings["SKYO_UFO_GLOW"] = "0" }
    if ($NoUfoGlow) { $settings["SKYO_UFO_GLOW"] = "0" }
    if ($NoDensityHold) { $settings["SKYO_FLIGHT_DENSITY_HOLD"] = "0" }
    if ($NoSportsModel) { $settings["SKYO_SPORTS_MODEL"] = "0" }
}
if ($NoSharpMenus) { $settings["SKYO_VR_MENU_FOG"] = "0" }   # docs\MENUS.md
if (($Build -like "*menu*" -or $Build -match "fix|ufo|sports") -and -not $old) { $settings["SKYO_FLIGHT_CEILING"] = $(if ($NoHighFlight) { "0" } elseif (($Build -like "*ufo*" -or $Build -like "*sports*")) { "30000" } else { "15000" }) }   # docs\ALTITUDE.md: Free Flight without the 3000 m engine fade-out; -NoHighFlight = the game's own limit
if (($Build -like "*ufo*" -or $Build -like "*sports*")) {   # B63 (docs\UFO_LOOK.md, docs\ALTITUDE.md): the UFO look B with the propulsion glow, and the air density held at its minimum above 15.4 km in Free Flight (ceiling 30000 m above)
    $settings["SKYO_UFO_LOOK"] = $(if ($NoUfoLook) { "0" } else { "2" })
    $settings["SKYO_UFO_GLOW"] = $(if ($NoUfoGlow -or $NoUfoLook) { "0" } else { "1" })
    $settings["SKYO_FLIGHT_DENSITY_HOLD"] = $(if ($NoDensityHold) { "0" } else { "1" })
}
if ($Build -like "*sports*") {   # B65 (docs\SPORTS_MODEL.md): the Sports Model, a third UFO in Free Flight (after the gold UFO in the Select Aircraft list); -NoSportsModel = exactly the ufo build
    $settings["SKYO_SPORTS_MODEL"] = $(if ($NoSportsModel) { "0" } else { "1" })
}
if ($SrLog) { $settings["SKYO_SR_LOG"] = "1" }   # B110 (docs\SPEEDRUN.md): test aid, logs the speedrun timer signals on change; no behaviour change
if ($Speedrun -or $LiveSplit) {   # B111 / B112 (docs\SPEEDRUN.md): the speedrun timer; Numpad * = reset and start, Numpad / = reset; split file saves\skyo_speedrun.ini
    $settings["SKYO_SPEEDRUN"] = "1"
    $settings["SKYO_SPEEDRUN_HUD"] = "1"   # B112: the on-screen timer
    $settings["SKYO_SPEEDRUN_AUTOSTART"] = $(switch ($SpeedrunMode) { "manual" { "0" } "run" { "1" } "mission" { "2" } })   # B112: Begin Mission starts the timer (run: if none runs; mission: every time; manual: Numpad * only)
}
if ($Ghost) { $settings["SKYO_GHOST"] = "1" }   # B113: the ghost prototype (records, saves, draws in the flat chase views); off without the switch
if ($UnlockPlanes) { $settings["SKYO_UNLOCK_PLANES"] = "all" }   # B125: every aircraft selectable (default OFF since B125; also PC OPTIONS > GAME > UNLOCK ALL PLANES); a game saved while ON keeps them
if ($HudEyes) { $settings["SKYO_VR_HUD_TARGET"] = "eyes" }   # menu panel inside each eye instead of an OpenXR quad layer (vr_render.cpp reads SKYO_VR_HUD_TARGET); off without the switch
if ($HudQuad) { $settings["SKYO_VR_HUD_TARGET"] = "quad" }   # B123: the way back to the XR quad layer (the default since B123 is eyes)
if ($LiveSplit) { $settings["SKYO_LIVESPLIT"] = "1" }   # B111: also sends starttimer / split / reset to LiveSplit's pipe (LiveSplit running, its server started)
if ($InputProbe) { $settings["SKYO_INPUT_PROBE"] = "1" }   # B150: log only
if ($NoCliffVary) { $settings["SKYO_VR_CLIFF_VARY"] = "0" }   # B277 (docs\CLIFFS.md): no strip shifting on rock walls
if ($NoCliffRelief) { $settings["SKYO_VR_CLIFF_RELIEF"] = "0" }   # B277: no relief on cliff faces
if ($PSBoundParameters.ContainsKey("CliffStrength")) { $settings["SKYO_VR_CLIFF_STRENGTH"] = "$CliffStrength" }   # B277: 1 subtle, 2 strong; without it PC OPTIONS > PICTURE > CLIFFS decides
foreach ($k in $settings.Keys) { Set-Item ("Env:" + $k) $settings[$k] }

$saveDefault = (Join-Path $proj "saves\skyo_owner.ps2")
if ($Save -and -not [IO.Path]::IsPathRooted($Save)) { $Save = Join-Path $proj $Save }   # B153: a short path means the project folder; the game starts in another folder and would make a new empty card and saves folder there
$savePath = if ($Save) { $Save } else { $saveDefault }
$exeRel = "build\native-$Build\ps2run.exe"
$files = @(
    @{ Path = (Join-Path $game $exeRel);                          What = "the game program ($exeRel)";                               Fix = "Build it first: see docs\MAIN_BUILD.md." },
    @{ Path = (Join-Path $game "games\$Build\patched\SLUS_201.34"); What = "the patched game file (games\$Build\patched\SLUS_201.34)"; Fix = "Build it first: see docs\MAIN_BUILD.md." },
    @{ Path = (Join-Path $game "games\$Build\disc.iso");           What = "the disc image (games\$Build\disc.iso)";                  Fix = "It is a link to your Sky Odyssey disc image; the build step makes it." },
    @{ Path = (Join-Path $game "games\$Build\patches.txt");        What = "the patch list (games\$Build\patches.txt)";               Fix = "Build it first: see docs\MAIN_BUILD.md." },
    @{ Path = (Join-Path $proj "build\farland\farland.bin");       What = "the far-land data (build\farland\farland.bin)";           Fix = "Make it with: python tools\farland\build_farland.py" },
    @{ Path = $(if ($isBeta -or ($Build -like "*shadow*" -or $Build -like "*light*" -or ($Build -like "*menu*" -or $Build -match "fix|ufo|sports"))) { $ringFile } else { Join-Path $proj "build\farland\farland.bin" }); What = "the land data of this build (the ring file for the shadow build)"; Fix = "Make it with: python tools\farland\build_farland.py --split-skirts --out build\farland\farland_ring.bin" },
    @{ Path = (Join-Path $proj "build\farland\farobj.bin");        What = "the far-object data (build\farland\farobj.bin)";          Fix = "Make it with: python tools\farland\build_farobj.py" },
    @{ Path = $savePath;                                           What = "the save card ($savePath)";                                Fix = "Copy your save card to that place." }
)

if ($CheckOnly) {
    "build = $Build ($(if ($old) { 'old test build, explicit settings' } else { 'built-in defaults, no SKYO_*/PS2_* variables set here' }))"
    Get-ChildItem Env: | Where-Object { $_.Name -like "SKYO_*" -or $_.Name -like "PS2_*" -or $_.Name -eq "XR_RUNTIME_JSON" } |
        ForEach-Object { "{0} = {1}" -f $_.Name, $_.Value }
    foreach ($f in $files) { "{0}: {1}" -f $f.What, (Test-Path -LiteralPath $f.Path) }
    "logs: $out"
    return
}

$missing = @($files | Where-Object { -not (Test-Path -LiteralPath $_.Path) })
if ($missing.Count -gt 0) {
    $t = "Sky Odyssey VR cannot start: something it needs is missing.`n"
    foreach ($m in $missing) { $t += "`n  - Missing: $($m.What)`n    $($m.Fix)`n" }
    Stop-WithMessage $t
}

# Tell background helpers to step aside (tools\helper_run.py stops its own runs when it sees this file), and give them a moment.
$lock = Join-Path $proj "build\owner_playing.lock"
Set-Content -LiteralPath $lock -Value "$PID" -Encoding ascii
for ($i = 0; $i -lt 20 -and (Get-Process ps2run -ErrorAction SilentlyContinue); $i++) { Start-Sleep -Milliseconds 500 }

if (Get-Process ps2run -ErrorAction SilentlyContinue) {
    Remove-Item -LiteralPath $lock -ErrorAction SilentlyContinue
    Stop-WithMessage "The game is already running. Close it first, then start it again."
}

New-Item -ItemType Directory -Force $out | Out-Null
$env:SKYO_RUN_DIR = $out   # B84: the game writes pause_nofit_dump.txt here (SKYO_PAUSE_NOFIT_DIFF)
if ($isBeta) { $env:SKYO_SPLIT_LOG = "1" }   # B86: the owner's runs log how each split frame is joined (rate-limited); this launcher is not in the beta zip
if ($AltCap -gt 0) { $env:SKYO_FAR_ALT_CAP = "$AltCap"; Write-Host "test: the game's own far limit is capped at $AltCap m above 6000 m altitude (SKYO_FAR_ALT_CAP)" }   # B86 experiment: -AltCap <metres>
Set-Location $game
$card = if ($Save) { '"' + $savePath + '"' } else { "../../saves/skyo_owner.ps2" }
Write-Host "Starting Sky Odyssey VR ($Build). Logs: $out"
$p = Start-Process -PassThru -FilePath ".\$exeRel" `
    -ArgumentList "games/$Build/patched/SLUS_201.34 --disc games/$Build/disc.iso --window --game-dir games/$Build --memcard $card --patches games/$Build/patches.txt" `
    -RedirectStandardError (Join-Path $out "stderr.txt") -RedirectStandardOutput (Join-Path $out "stdout.txt")
Set-Content -LiteralPath $lock -Value "$PID $($p.Id)" -Encoding ascii
$p.WaitForExit()
Remove-Item -LiteralPath $lock -ErrorAction SilentlyContinue
Write-Host "Game closed."
