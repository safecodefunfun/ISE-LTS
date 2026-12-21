# ISE(LTS) Windows 便携版打包（内置工具链：Node.js + silinx-fpga / iverilog / GHDL / Adept 安装器 / MCP）
# 用法: powershell -File scripts/package-win.ps1 [-QtDir <Qt mingw_64 目录>] [-Version <版本>]
#       [-NodeExe <node.exe>] [-SilinxPkg <silinx-fpga 包目录>] [-IverilogDir <mingw64 目录>]
#       [-GhdlDir <ghdl 目录>] [-AdeptDir <Adept 安装器目录>] [-NoTools]
# -NoTools 仅打包应用本体（旧行为）；默认尽可能收集并内置全部工具，缺失项给出警告。
param(
    [string]$QtDir = "$env:USERPROFILE\Qt\6.8.3\mingw_64",
    [string]$Version = "0.8.0",
    [string]$NodeExe = '',
    [string]$SilinxPkg = '',
    [string]$IverilogDir = "$env:USERPROFILE\tools\iverilog\pkg\mingw64",
    [string]$GhdlDir = "$env:USERPROFILE\tools\ghdl",
    [string]$AdeptDir = "$env:USERPROFILE\tools\adept",
    [switch]$NoTools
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

$warnings = @()

if (-not $NoTools) {
    $tools = Join-Path $dist "tools"
    New-Item -ItemType Directory -Force $tools | Out-Null

    # ---- 1) Node.js + silinx-fpga（构建核心，开箱即用）----
    if (-not $NodeExe) { $NodeExe = (Get-Command node.exe -ErrorAction SilentlyContinue).Source }
    if (-not $SilinxPkg) {
        $candidates = @()
        $cmd = (Get-Command silinx-fpga -ErrorAction SilentlyContinue).Source
        if ($cmd) { $candidates += Join-Path (Split-Path $cmd -Parent) "node_modules\silinx-fpga" }
        $npmGlobal = $null
        try { $npmGlobal = (& npm prefix -g 2>$null) } catch {}
        if ($npmGlobal) { $candidates += Join-Path $npmGlobal "node_modules\silinx-fpga" }
        $candidates += "$env:APPDATA\npm\node_modules\silinx-fpga"
        foreach ($c in $candidates) { if (Test-Path (Join-Path $c 'package.json')) { $SilinxPkg = $c; break } }
    }
    if ($NodeExe -and (Test-Path $NodeExe) -and $SilinxPkg -and (Test-Path (Join-Path $SilinxPkg 'package.json'))) {
        $nodeDir = Join-Path $tools "node"
        New-Item -ItemType Directory -Force (Join-Path $nodeDir "node_modules") | Out-Null
        Copy-Item $NodeExe (Join-Path $nodeDir "node.exe")
        Write-Output "内置 silinx-fpga: $SilinxPkg"
        Copy-Item $SilinxPkg (Join-Path $nodeDir "node_modules\silinx-fpga") -Recurse
        # npm 风格 shim：GUI ProcessRunner 与 MCP resolveCommand 均解析为 node + JS 直启
        Set-Content -Path (Join-Path $nodeDir "silinx-fpga.cmd") -Value @'
@ECHO off
"%~dp0node.exe" "%~dp0node_modules\silinx-fpga\bin\silinx-fpga.js" %*
'@ -Encoding ascii
    } else {
        $warnings += "未找到 node.exe 或 silinx-fpga 包，构建工具链未内置（用户需 npm install -g silinx-fpga）"
    }

    # ---- 2) Icarus Verilog（Verilog 仿真）----
    if (Test-Path (Join-Path $IverilogDir "bin\iverilog.exe")) {
        $iv = Join-Path $tools "iverilog"
        New-Item -ItemType Directory -Force $iv | Out-Null
        Copy-Item (Join-Path $IverilogDir "bin") (Join-Path $iv "bin") -Recurse
        Copy-Item (Join-Path $IverilogDir "lib") (Join-Path $iv "lib") -Recurse
        # MinGW 运行库随 iverilog/bin 放置，脱离 Qt 安装环境也可运行
        if ($mingwBin) {
            foreach ($dll in 'libgcc_s_seh-1.dll','libstdc++-6.dll','libwinpthread-1.dll') {
                $src = Join-Path $mingwBin $dll
                $dst = Join-Path $iv "bin\$dll"
                if ((Test-Path $src) -and -not (Test-Path $dst)) { Copy-Item $src $dst }
            }
        }
    } else {
        $warnings += "未找到 iverilog（$IverilogDir），Verilog 仿真未内置"
    }

    # ---- 3) GHDL（VHDL 仿真，mcode 便携版）----
    if (Test-Path (Join-Path $GhdlDir "bin\ghdl.exe")) {
        $gh = Join-Path $tools "ghdl"
        New-Item -ItemType Directory -Force $gh | Out-Null
        foreach ($sub in 'bin','lib','include') {
            if (Test-Path (Join-Path $GhdlDir $sub)) { Copy-Item (Join-Path $GhdlDir $sub) (Join-Path $gh $sub) -Recurse }
        }
    } else {
        $warnings += "未找到 GHDL（$GhdlDir），VHDL 仿真未内置"
    }

    # ---- 4) Digilent Adept 安装器（USB 驱动需系统安装，附安装程序引导）----
    if ((Test-Path (Join-Path $AdeptDir "runtime.exe")) -and (Test-Path (Join-Path $AdeptDir "utilities.exe"))) {
        $ad = Join-Path $tools "adept"
        New-Item -ItemType Directory -Force $ad | Out-Null
        Copy-Item (Join-Path $AdeptDir "runtime.exe") (Join-Path $ad "digilent-adept-runtime.exe")
        Copy-Item (Join-Path $AdeptDir "utilities.exe") (Join-Path $ad "digilent-adept-utilities.exe")
        Set-Content -Path (Join-Path $ad "安装说明.txt") -Value @'
烧录功能需要安装 Digilent Adept（USB 驱动无法随便携包直接运行）：
1. 以管理员身份运行 digilent-adept-runtime.exe（Runtime，含 USB 驱动）
2. 运行 digilent-adept-utilities.exe（Utilities，含 djtgcfg.exe）
安装完成后 ISE(LTS) 会自动检测到 djtgcfg，无需手动配置路径。
'@ -Encoding utf8
    } else {
        $warnings += "未找到 Adept 安装器（$AdeptDir 下 runtime.exe / utilities.exe），烧录驱动引导未内置"
    }

    # ---- 5) MCP 服务 + AI Skill（用包内 node 即可驱动）----
    $mcpSrc = Join-Path $repo "mcp"
    if (Test-Path (Join-Path $mcpSrc "server.mjs")) {
        $mcpDst = Join-Path $dist "mcp"
        New-Item -ItemType Directory -Force $mcpDst | Out-Null
        foreach ($f in 'server.mjs','package.json','package-lock.json','README.md','test-client.mjs','test-suite.mjs','test-m5.mjs','test-m6.mjs') {
            if (Test-Path (Join-Path $mcpSrc $f)) { Copy-Item (Join-Path $mcpSrc $f) $mcpDst }
        }
        if (Test-Path (Join-Path $mcpSrc "node_modules")) {
            Copy-Item (Join-Path $mcpSrc "node_modules") (Join-Path $mcpDst "node_modules") -Recurse
        } else {
            $warnings += "mcp/node_modules 不存在，MCP 需先 npm install"
        }
    }
    $skillSrc = Join-Path $repo "skills"
    if (Test-Path $skillSrc) { Copy-Item $skillSrc (Join-Path $dist "skills") -Recurse }

    # ---- 6) 第三方许可声明 ----
    $silinxVer = ''
    $pj = Join-Path $tools "node\node_modules\silinx-fpga\package.json"
    if (Test-Path $pj) { $silinxVer = (Get-Content $pj -Raw | ConvertFrom-Json).version }
    $nodeVer = ''
    if (Test-Path (Join-Path $tools "node\node.exe")) { $nodeVer = (& (Join-Path $tools "node\node.exe") -v) }
    Set-Content -Path (Join-Path $dist "THIRD-PARTY-NOTICES.md") -Value @"
# 第三方组件声明

ISE(LTS) 发行包内置以下第三方组件（均为独立可执行程序/脚本，经命令行调用，不构成代码链接）：

| 组件 | 版本 | 许可 | 位置 | 上游 |
| --- | --- | --- | --- | --- |
| Node.js | $nodeVer | MIT | tools/node/node.exe | https://nodejs.org / https://github.com/nodejs/node/blob/main/LICENSE |
| silinx-fpga（含 Yosys/WASM、nextpnr、器件数据库） | $silinxVer | Apache-2.0 | tools/node/node_modules/silinx-fpga | https://www.npmjs.com/package/silinx-fpga |
| Icarus Verilog | 便携版 | GPL-2.0 | tools/iverilog | https://github.com/steveicarus/iverilog （源码可经上游获取） |
| GHDL（mcode） | 便携版 | GPL-2.0+ | tools/ghdl | https://github.com/ghdl/ghdl （源码可经上游获取） |
| Digilent Adept 安装程序 | 官方原版 | Digilent 免费软件（再分发见其许可条款） | tools/adept | https://digilent.com/reference/software/adept/start |
| Qt 运行库 | 6.8（LGPL-3.0） | LGPL-3.0 | exe 同目录 DLL | https://www.qt.io |

- silinx-fpga 的 LICENSE / NOTICE / THIRD-PARTY-NOTICES.md 已随包保留于 tools/node/node_modules/silinx-fpga/。
- GPL 组件（Icarus Verilog、GHDL）为未修改的官方构建，对应源码可从上游仓库获取。
- 本应用自身代码为 Apache-2.0（见 LICENSE）。
"@ -Encoding utf8
}

foreach ($w in $warnings) { Write-Warning $w }

$zip = Join-Path $repo "dist\ISE-LTS-$Version-win64.zip"
if (Test-Path $zip) { Remove-Item $zip -Force }
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
[System.IO.Compression.ZipFile]::CreateFromDirectory($dist, $zip, [System.IO.Compression.CompressionLevel]::Optimal, $true)
Write-Output "打包完成: $zip ($([math]::Round((Get-Item $zip).Length / 1MB, 1)) MB)"