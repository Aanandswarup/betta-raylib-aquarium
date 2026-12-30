param(
    [ValidateSet("all", "aquarium", "sonnet", "helium", "critic")]
    [string]$Target = "all"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $MyInvocation.MyCommand.Path

# Auto-detect portable deps/ toolchain or fall back to system g++ / raylib
$localGpp = Join-Path $root "deps\w64devkit\bin\g++.exe"
$localRaylibInc = Join-Path $root "deps\raylib-6.2_win64_mingw-w64\include"
$localRaylibLib = Join-Path $root "deps\raylib-6.2_win64_mingw-w64\lib"

if (Test-Path $localGpp) {
    $env:PATH = "$(Join-Path $root 'deps\w64devkit\bin');$env:PATH"
    $gpp = $localGpp
} else {
    $gpp = "g++"
}

$flags = @("-std=c++17", "-O2", "-Wall", "-Wextra", "-Wno-missing-field-initializers")
if ((Test-Path $localRaylibInc) -and (Test-Path $localRaylibLib)) {
    $flags += @("-I$localRaylibInc", "-L$localRaylibLib")
}
$libs = @("-lraylib", "-lopengl32", "-lgdi32", "-lwinmm")

function Build-App([string]$Src, [string]$Out) {
    Write-Host "Building $Out from $Src..."
    & $gpp (Join-Path $root $Src) -o (Join-Path $root $Out) @flags @libs
    if ($LASTEXITCODE -ne 0) { throw "Build failed for $Src ($LASTEXITCODE)" }
    Write-Host "  OK -> $Out"
}

if ($Target -in @("all", "sonnet"))   { Build-App "main.cpp"            "bita.exe" }
if ($Target -in @("all", "helium"))   { Build-App "betta_ai.cpp"        "betta_ai.exe" }
if ($Target -in @("all", "critic"))   { Build-App "betta_realistic.cpp" "betta_realistic.exe" }
if ($Target -in @("all", "aquarium")) { Build-App "aquarium.cpp"        "aquarium.exe" }
