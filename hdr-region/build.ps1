#Requires -Version 7.0
[CmdletBinding()]
param([switch]$Tests)
$ErrorActionPreference = 'Stop'
if (-not $IsWindows -or -not [Environment]::Is64BitProcess) { throw '请在 64 位 Windows PowerShell 7 中构建。' }

# 从 VS 安装器定位已安装的 x64 编译器，由开发者 Shell 选择配套的 SDK。
$locator = Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path -LiteralPath $locator)) { throw '请先安装 Visual Studio 或 Build Tools 和 C++ 桌面开发工具。' }
$vs = & $locator -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw '找不到 MSVC x64，请在 Visual Studio Installer 中添加 C++ 桌面开发工具。' }
& (Join-Path $vs 'Common7\Tools\Launch-VsDevShell.ps1') -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
if (-not $env:WindowsSdkDir) { throw '请安装 Windows 10 或 11 SDK。' }
$bin = Join-Path $PSScriptRoot 'bin'
[void][IO.Directory]::CreateDirectory($bin)

# /MT 将运行库静态链接。正式程序和检测工具默认构建，桌面测试需要显式指定 -Tests。
$programs = @('HdrRegion','probe')
if ($Tests) { $programs += @('test_selection','test_frame','test_window') }
Push-Location -LiteralPath $bin
try {
    foreach ($name in $programs) {
        $subsystem = if ($name -eq 'HdrRegion') { '/SUBSYSTEM:WINDOWS' } else { '/SUBSYSTEM:CONSOLE' }
        $file = Join-Path $PSScriptRoot "$name.cpp"
        & cl.exe /nologo /std:c++20 /O2 /EHsc /W4 /utf-8 /MT /DUNICODE /D_UNICODE /permissive- $file /link $subsystem /Brepro user32.lib gdi32.lib d3d11.lib dxgi.lib dwmapi.lib ole32.lib windowscodecs.lib shell32.lib
        if ($LASTEXITCODE -ne 0) { throw "编译失败 $name" }
    }
} finally {
    Pop-Location
}
Write-Host "构建完成 $bin"
