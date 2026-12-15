<#
  Build the After Effects annotation plug-in (.aex).

  Usage:
      powershell -NoProfile -ExecutionPolicy Bypass -File tools\build.ps1
      (or just run build.cmd)

  Requires: toolchain\  (portable llvm-mingw fetched by tools\fetch-toolchain.js)
  Output:   build\PolyAnnotate.aex

  NOTE: keep this file ASCII-only. Windows PowerShell 5.1 reads .ps1 files as
  ANSI when they have no BOM, which corrupts non-ASCII string literals.
#>
$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot

# Locate the toolchain by searching, so we never depend on a text file that
# would have to survive an encoding round-trip through a non-ASCII path.
$clang = Get-ChildItem (Join-Path $root 'toolchain') -Recurse -Depth 4 `
            -Filter 'clang++.exe' -ErrorAction SilentlyContinue |
         Select-Object -First 1 -ExpandProperty FullName
if (-not $clang) {
    throw 'clang++ not found. Run: node tools\fetch-toolchain.js'
}
$binDir  = Split-Path -Parent $clang
$windres = Join-Path $binDir 'windres.exe'
foreach ($t in @($clang, $windres)) {
    if (-not (Test-Path $t)) { throw "missing tool: $t" }
}

$pluginDir = Join-Path $root 'plugin'
$sdkDir    = Join-Path $root 'sdk\Headers'
$stubDir   = Join-Path $pluginDir 'sdk_stubs'
$buildDir  = Join-Path $root 'build'
$tmpDir    = Join-Path $buildDir 'obj'
New-Item -ItemType Directory -Force -Path $buildDir, $tmpDir | Out-Null

function Step($msg) { Write-Host "==> $msg" -ForegroundColor Cyan }
function Run([string]$exe, [string[]]$argv, [string]$workdir) {
    Push-Location $workdir
    try {
        & $exe @argv
        if ($LASTEXITCODE -ne 0) { throw "command failed ($LASTEXITCODE): $exe $($argv -join ' ')" }
    } finally { Pop-Location }
}

# ---- 1. PiPL resource (effect name / category, GBK encoded) ----------------
Step 'Generating PiPL resource'
Run 'node' @('tools\make_pipl.js') $root

# ---- 2. Compile resources --------------------------------------------------
Step 'Compiling resources (windres)'
$resFile = Join-Path $tmpDir 'pipl.res'
Run $windres @('-i', 'pipl.rc', '-o', $resFile) $pluginDir

# ---- 3. Compile sources ----------------------------------------------------
Step 'Compiling sources (clang++)'
$objFile = Join-Path $tmpDir 'AE_PolyAnnotate.obj'
Run $clang @(
    '-c',
    '-O2',
    '-std=c++17',
    '-D_WINDOWS',
    '-DMSWindows',
    '-D_CRT_SECURE_NO_WARNINGS',
    '-I', $sdkDir,
    '-I', $stubDir,
    'AE_PolyAnnotate.cpp',
    '-o', $objFile
) $pluginDir

# ---- 4. Link the .aex ------------------------------------------------------
# -static pulls libstdc++ / libgcc / winpthread in, so After Effects needs no
# extra MinGW runtime DLLs next to the plug-in.
Step 'Linking .aex'
$outFile = Join-Path $buildDir 'PolyAnnotate.aex'
Run $clang @(
    '-shared',
    '-static',
    '-static-libgcc',
    '-o', $outFile,
    $objFile,
    $resFile,
    '-luser32'
) $root

# ---- 5. Self check ---------------------------------------------------------
Step 'Self check'
$size = (Get-Item $outFile).Length
Write-Host ("    output: {0}  ({1:N0} bytes)" -f $outFile, $size)
$nm = Join-Path $binDir 'x86_64-w64-mingw32-nm.exe'
if (Test-Path $nm) {
    $exports = & $nm -g --defined-only $outFile 2>$null |
        Select-String -Pattern '\b(EffectMain|PluginDataEntryFunction2?|DllMain)\b'
    if ($exports) {
        Write-Host '    exports:' -ForegroundColor Green
        $exports | ForEach-Object { Write-Host "      $_" }
    } else {
        throw 'no exported entry points found - link problem?'
    }
}
Write-Host 'Build OK.' -ForegroundColor Green

# ---- 6. Publish to Release\ ------------------------------------------------
Step 'Publishing to Release'
$ver    = '1.2'
$relDir = Join-Path $root 'Release'
New-Item -ItemType Directory -Force -Path $relDir | Out-Null
$relVer = Join-Path $relDir "PolyAnnotate_v$ver.aex"
$relAny = Join-Path $relDir 'PolyAnnotate.aex'
Copy-Item $outFile $relVer -Force
Copy-Item $outFile $relAny -Force
Write-Host "    $relVer"
Write-Host "    $relAny"
Write-Host 'All done.' -ForegroundColor Green
