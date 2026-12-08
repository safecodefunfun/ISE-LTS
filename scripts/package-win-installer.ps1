# 生成 Windows exe 安装包（Inno Setup）。
# 用法: powershell -File scripts/package-win-installer.ps1 [-IsccPath <ISCC.exe 路径>]
# 先确保 dist\ISE-LTS-<ver>-win64 已由 package-win.ps1 生成。
param(
    [string]$IsccPath = ''
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$ver = '0.7.0'
$payload = Join-Path $root "dist\ISE-LTS-$ver-win64"
if (-not (Test-Path (Join-Path $payload 'iselts.exe'))) {
    & (Join-Path $PSScriptRoot 'package-win.ps1')
}
if (-not $IsccPath) {
    $candidates = @(
        'C:\Program Files (x86)\Inno Setup 6\ISCC.exe',
        'C:\Program Files\Inno Setup 6\ISCC.exe',
        'C:\Program Files (x86)\Inno Setup 7\ISCC.exe',
        'C:\Program Files\Inno Setup 7\ISCC.exe',
        (Join-Path $env:USERPROFILE 'innosetup-pkg\tools\ISCC.exe')
    )
    foreach ($c in $candidates) { if (Test-Path $c) { $IsccPath = $c; break } }
}
if (-not $IsccPath -or -not (Test-Path $IsccPath)) {
    throw '未找到 ISCC.exe，请安装 Inno Setup 或用 -IsccPath 指定'
}
& $IsccPath (Join-Path $PSScriptRoot 'installer.iss')
if ($LASTEXITCODE -ne 0) { throw "ISCC 失败: $LASTEXITCODE" }
$out = Join-Path $root "dist\ISE-LTS-$ver-win64-setup.exe"
Write-Output ("安装包完成: {0} ({1:N1} MB)" -f $out, ((Get-Item $out).Length / 1MB))