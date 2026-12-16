# Copies the shared memory card to saves\backup\<timestamp>.ps2 (never overwrites the card itself).
$root = Split-Path -Parent $PSScriptRoot
$card = Join-Path $root "saves\skyo_owner.ps2"
$dir  = Join-Path $root "saves\backup"
New-Item -ItemType Directory -Force $dir | Out-Null
$dst = Join-Path $dir ((Get-Date -Format "yyyyMMdd_HHmmss") + ".ps2")
Copy-Item -LiteralPath $card -Destination $dst
Write-Host "backed up to $dst"
