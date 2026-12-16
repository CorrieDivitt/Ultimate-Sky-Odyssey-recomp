# Builds build\texpack\bc7wrap.dll from tools\texpack\bc7wrap.cpp + bc7enc_rdo (MIT, fetched into build\texpack_dl\bc7enc_rdo).
# Needs git and a x86-64 g++ (MinGW / MSYS2 UCRT) on PATH. Run from anywhere.
$ErrorActionPreference = "Stop"
$root = Split-Path (Split-Path $PSScriptRoot)
$dl = Join-Path $root "build\texpack_dl\bc7enc_rdo"
if (-not (Test-Path $dl)) {
  git clone https://github.com/richgel999/bc7enc_rdo.git $dl
  git -C $dl checkout b9438627eef73a1157e84201b6fa6eb2ffd6d9f0
}
New-Item -ItemType Directory -Force (Join-Path $root "build\texpack") | Out-Null
g++ "-O3" "-std=c++17" -shared "-msse4.1" -static -o (Join-Path $root "build\texpack\bc7wrap.dll") `
  (Join-Path $PSScriptRoot "bc7wrap.cpp") (Join-Path $dl "bc7enc.cpp") (Join-Path $dl "bc7decomp.cpp") -I $dl
if ($LASTEXITCODE -ne 0) { throw "g++ failed" }
Write-Host "built build\texpack\bc7wrap.dll"
