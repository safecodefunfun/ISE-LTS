# ISE(LTS) Windows 便携版打包
# 用法: powershell -File scripts/package-win.ps1 [-QtDir <Qt mingw_64 目录>]
param(
    [string]$QtDir = "$env:USERPROFILE\Qt\6.8.3\mingw_64",
    [string]$Version = "0.6.0"
)
$ErrorActionPreference = "Stop"
$repo = Split-Path $PSScriptRoot -Parent
$exe = Join-Path $repo "build\iselts.exe"
if (-not (Test-Path $exe)) { throw "先编译: cmake --build build" }

$env:PATH = "$QtDir\bin;" + $env:PATH
# windeployqt --compiler-runtime 需要 MinGW 运行库目录（Qt 安装树下的 Tools/mingw*_64/bin）
$qtRoot = Split-Path (Split-Path $QtDir -Parent) -Parent
$mingwBin = Get-ChildItem -Path (Join-Path $qtRoot "Tools") -Directory -Filter "mingw*_64" -ErrorAction SilentlyContinue |
    Select-Object -First 1 | ForEach-Object { Join-Path $_.FullName "bin" }
if ($mingwBin -and (Test-Path $mingwBin)) { $env:PATH = "$mingwBin;" + $env:PATH }
$dist = Join-Path $repo "dist\ISE-LTS-$Version-win64"
if (Test-Path $dist) { Remove-Item $dist -Recurse -Force }
New-Item -ItemType Directory -Force $dist | Out-Null

Copy-Item $exe $dist
& "$QtDir\bin\windeployqt.exe" --release --no-translations --compiler-runtime (Join-Path $dist "iselts.exe")
if ($LASTEXITCODE -ne 0) { throw "windeployqt 失败" }

Copy-Item (Join-Path $repo "README.md") $dist
Copy-Item (Join-Path $repo "LICENSE") $dist
$ex = Join-Path $dist "examples\blinky"
New-Item -ItemType Directory -Force $ex | Out-Null
Copy-Item (Join-Path $repo "examples\blinky\top.v") $ex
Copy-Item (Join-Path $repo "examples\blinky\basys2.ucf") $ex
Copy-Item (Join-Path $repo "examples\blinky\blinky.ilsproj") $ex
$vh = Join-Path $dist "examples\vhdl_counter"
New-Item -ItemType Directory -Force $vh | Out-Null
Copy-Item (Join-Path $repo "examples\vhdl_counter\counter.vhd") $vh
Copy-Item (Join-Path $repo "examples\vhdl_counter\tb.vhd") $vh
Copy-Item (Join-Path $repo "examples\vhdl_counter\vhdl_counter.ilsproj") $vh

$zip = Join-Path $repo "dist\ISE-LTS-$Version-win64.zip"
if (Test-Path $zip) { Remove-Item $zip -Force }
Compress-Archive -Path $dist -DestinationPath $zip
Write-Output "打包完成: $zip ($([math]::Round((Get-Item $zip).Length / 1MB, 1)) MB)"