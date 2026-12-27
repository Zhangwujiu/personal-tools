#Requires -Version 7.0
[CmdletBinding(SupportsShouldProcess)]
param([switch]$Remove)
$ErrorActionPreference = 'Stop'
if (-not $IsWindows) { throw '此工具仅适用于 Windows。' }

# 直接注册已解压的程序。源码构建时，程序位于 bin 子目录。
$exe = Join-Path $PSScriptRoot 'HdrRegion.exe'
if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) { $exe = Join-Path $PSScriptRoot 'bin\HdrRegion.exe' }
if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) { throw '请先解压完整发布包或运行 build.ps1。' }
$command = '"{0}" "%1"' -f $exe
$icon = '"{0}",0' -f $exe
$cap = 'Software\HdrRegion\Capabilities'
$progId = 'HdrRegion.ScreenClip'
$class = "Software\Classes\$progId"
$owner = 'Software\RegisteredApplications'
$description = 'HDR 桌面矩形截图，复制并保存 PNG，使用后退出'
$registry = [Microsoft.Win32.Registry]::CurrentUser

# 只维护自己的候选项。保留已有的系统默认选择和其他程序的注册。
$records = [ordered]@{
    $class = @{ '' = 'HDR Region'; 'URL Protocol' = ''; FriendlyTypeName = 'HDR Region' }
    "$class\Application" = @{ ApplicationName = 'HDR Region'; ApplicationDescription = $description; ApplicationIcon = $icon }
    "$class\DefaultIcon" = @{ '' = $icon }
    "$class\shell\open\command" = @{ '' = $command }
    $cap = @{ ApplicationName = 'HDR Region'; ApplicationDescription = $description; ApplicationIcon = $icon }
    "$cap\URLAssociations" = @{ 'ms-screenclip' = $progId }
    $owner = @{ HdrRegion = $cap }
}
foreach ($path in $records.Keys) {
    $node = $registry.OpenSubKey($path)
    if (-not $node) { continue }
    try {
        foreach ($name in $records[$path].Keys) {
            $value = $node.GetValue($name)
            if ($null -ne $value -and $value -ne $records[$path][$name]) {
                throw "检测到不同版本的注册项 $path。请先在原目录注销，避免覆盖其他版本。"
            }
        }
    } finally { $node.Dispose() }
}

if ($Remove) {
    $choice = Get-ItemPropertyValue -LiteralPath 'HKCU:\Software\Microsoft\Windows\Shell\Associations\UrlAssociations\ms-screenclip\UserChoice' -Name ProgId -ErrorAction SilentlyContinue
    if ($choice -eq $progId) { throw '请先在 Windows 默认应用中将 MS-SCREENCLIP 改回截图工具，再注销本程序。' }
    if (-not $PSCmdlet.ShouldProcess($exe, '注销当前用户的 HDR Region 候选项')) { return }
    foreach ($path in $records.Keys) {
        $node = $registry.OpenSubKey($path, $true)
        if (-not $node) { continue }
        try {
            foreach ($name in $records[$path].Keys) { $node.DeleteValue($name, $false) }
        } finally { $node.Dispose() }
    }
    # 从最深层开始移除空键。保留其他值和子项，永远不删除共享注册路径。
    foreach ($path in @("$class\shell\open\command","$class\shell\open","$class\shell","$class\DefaultIcon","$class\Application",$class,"$cap\URLAssociations",$cap,'Software\HdrRegion')) {
        $node = $registry.OpenSubKey($path)
        if (-not $node) { continue }
        try { $empty = ($node.ValueCount -eq 0 -and $node.SubKeyCount -eq 0) }
        finally { $node.Dispose() }
        if ($empty) { $registry.DeleteSubKey($path, $false) }
    }
    Write-Host '已注销候选项。可自行移除解压目录，已保存的截图不受影响。'
} else {
    if (-not $PSCmdlet.ShouldProcess($exe, '注册为当前用户的 MS-SCREENCLIP 候选应用')) { return }
    foreach ($path in $records.Keys) {
        $node = $registry.CreateSubKey($path)
        try {
            foreach ($entry in $records[$path].GetEnumerator()) {
                $node.SetValue($entry.Key, $entry.Value, [Microsoft.Win32.RegistryValueKind]::String)
            }
        } finally { $node.Dispose() }
    }
    Write-Host '请在 Windows 设置 → 应用 → 默认应用中搜索 MS-SCREENCLIP，选择 HDR Region。'
}
