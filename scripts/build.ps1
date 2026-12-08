param(
    [string]$QtDir = "$env:USERPROFILE\Qt\6.8.3\mingw_64",
    [string]$MingwDir = "$env:USERPROFILE\Qt\Tools\mingw1310_64",
    [string]$BuildType = "Release"
)

$cmake = "$env:USERPROFILE\Qt\Tools\CMake_64\bin\cmake.exe"
$ninja = "$env:USERPROFILE\Qt\Tools\Ninja\ninja.exe"
if (-not (Test-Path $cmake)) { $cmake = "cmake" }
if (-not (Test-Path $ninja)) { $ninja = "ninja" }

$env:PATH = "$MingwDir\bin;$QtDir\bin;$env:PATH"
$root = Split-Path -Parent $PSScriptRoot

& $cmake -S $root -B "$root\build" -G Ninja `
    -DCMAKE_PREFIX_PATH="$QtDir" `
    -DCMAKE_C_COMPILER="$MingwDir\bin\gcc.exe" `
    -DCMAKE_CXX_COMPILER="$MingwDir\bin\g++.exe" `
    -DCMAKE_MAKE_PROGRAM="$ninja" `
    -DCMAKE_BUILD_TYPE="$BuildType"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

& $cmake --build "$root\build"
exit $LASTEXITCODE