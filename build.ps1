# Builds the SW_RACER_RE dinput.dll mod.
# Usage:  .\build.ps1                      (build only)
#         .\build.ps1 -GameDir "C:\GOG Games\Star Wars Racer"   (also copies dinput.dll into the game)
#
# Needs CMake, Ninja and llvm-mingw in a "tools" folder (tools\cmake, tools\ninja, tools\llvm-mingw),
# either inside this repo or next to it (e.g. Desktop\SWEP1R\tools beside Desktop\SWEP1R\SW_RACER_RE),
# and Python 3.12 in its default per-user install folder.
param([string]$GameDir = "")

$repo = $PSScriptRoot
$t = @("$repo\tools", "$repo\..\tools") | Where-Object { Test-Path "$_\llvm-mingw" } | Select-Object -First 1
if (-not $t) {
    Write-Error "No tools folder with cmake, ninja and llvm-mingw found in $repo\tools or $repo\..\tools."
    exit 1
}
$t = (Resolve-Path $t).Path
$env:LLVM_MINGW_ROOT = "$t\llvm-mingw"
$env:PATH = "$t\cmake\bin;$t\ninja;$t\llvm-mingw\bin;$env:USERPROFILE\AppData\Local\Programs\Python\Python312;$env:PATH"

Set-Location $repo
$py = "$env:USERPROFILE/AppData/Local/Programs/Python/Python312/python.exe" -replace '\\','/'
$args = @("--preset", "clang-release", "-DPYTHON_EXECUTABLE=$py")
if ($GameDir) { $args += "-DGAME_DIR=$($GameDir -replace '\\','/')" }
cmake @args
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
cmake --build --preset clang-release
