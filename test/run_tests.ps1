# Build the offline test harness, run all scenes, and convert the montage to PNG.
#
# Usage:
#   powershell -NoProfile -ExecutionPolicy Bypass -File test\run_tests.ps1
#
# NOTE: keep this file ASCII-only (Windows PowerShell 5.1 reads BOM-less .ps1 as ANSI).
$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot

$clang = Get-ChildItem (Join-Path $root 'toolchain') -Recurse -Depth 4 `
            -Filter 'clang++.exe' -ErrorAction SilentlyContinue |
         Select-Object -First 1 -ExpandProperty FullName
if (-not $clang) { throw 'clang++ not found. Run: node tools\fetch-toolchain.js' }

$aex = Join-Path $root 'build\PolyAnnotate.aex'
if (-not (Test-Path $aex)) { throw "missing $aex - run tools\build.ps1 first" }

$outDir = Join-Path $root 'test\out'
New-Item -ItemType Directory -Force -Path $outDir | Out-Null

Write-Host '==> Compiling harness' -ForegroundColor Cyan
$harness = Join-Path $root 'test\harness.exe'
& $clang @(
    '-O1', '-std=c++17', '-static', '-static-libgcc', '-g',
    '-D_WINDOWS', '-DMSWindows', '-D_CRT_SECURE_NO_WARNINGS',
    '-I', (Join-Path $root 'sdk\Headers'),
    '-I', (Join-Path $root 'plugin\sdk_stubs'),
    (Join-Path $root 'test\harness.cpp'),
    '-o', $harness, '-luser32'
)
if ($LASTEXITCODE -ne 0) { throw 'harness compile failed' }

Write-Host '==> Rendering scenes' -ForegroundColor Cyan
$rgba = Join-Path $outDir 'montage.rgba'
$log  = Join-Path $outDir 'log.txt'
Push-Location $root
try {
    & $harness $aex $rgba 15 30 2>&1 | Tee-Object -FilePath $log
    if ($LASTEXITCODE -ne 0) { throw "harness failed ($LASTEXITCODE)" }
} finally { Pop-Location }

Write-Host '==> Converting to PNG' -ForegroundColor Cyan
& node (Join-Path $root 'tools\rgba2png.js') $rgba (Join-Path $outDir 'montage.png')
if ($LASTEXITCODE -ne 0) { throw 'png conversion failed' }

Write-Host ''
Write-Host 'Test OK. See test\out\montage.png (3 columns x 5 rows, scenes 0..14).' -ForegroundColor Green
Write-Host 'Full harness log: test\out\log.txt'
