# HDR Region

为开启 HDR 的 Windows 桌面设计的矩形截图工具。支持将常见 SDR 内容保存为 8 位 sRGB PNG，适合网页、文档和应用窗口。程序按需启动，不改显示亮度，不注册开机启动项。

## 直接使用

1. [下载 Windows x64 便携版](https://github.com/Zhangwujiu/personal-tools/releases/latest/download/hdr-region-windows-x64.zip)，解压到一个可长期保留的目录。
2. 将鼠标移到要截图的显示器上，运行 `HdrRegion.exe`。拖动鼠标左键框选，松开后自动复制并保存到 Windows 的「图片 → 屏幕截图」。
3. 按 Esc 或单击右键取消。切换到其他应用或约 90 秒后也会退出。取消时不保存截图，也不改剪贴板。

程序使用 MSVC 静态运行库。当前发布包未进行代码签名。下载后可用 `Get-FileHash .\hdr-region-windows-x64.zip -Algorithm SHA256` 对照同一版本的 `SHA256SUMS.txt`。

## 可选的系统截图快捷键

在 Windows 11 上可将应用注册为 `MS-SCREENCLIP` 的候选项。直接运行程序无需此步骤。

1. 打开解压目录，在 PowerShell 7 中运行下面的注册命令。脚本只注册当前用户，并使用此目录的程序路径。
2. 打开「设置 → 应用 → 默认应用」，搜索 `MS-SCREENCLIP`，选择 **HDR Region**，确认设置默认值。
3. 按 Win + Shift + S 测试。若想使用 PrtSc，请在 Windows「辅助功能 → 键盘」中打开使用 Print Screen 键启动屏幕截图的设置。快捷键实际行为取决于系统版本和其他热键软件。

~~~powershell
pwsh -NoProfile -File .\register.ps1
~~~

需要迁移或卸载时，先把 `MS-SCREENCLIP` 改回 Windows 截图工具，再在原目录运行下面的命令。注销后可移除解压目录。程序不会删除已有截图。

~~~powershell
pwsh -NoProfile -File .\register.ps1 -Remove
~~~

注册和注销均支持 `-WhatIf` 预览。如果脚本提示另一个版本已注册，请先从原目录注销。脚本不代替用户选择默认应用。

## 截图原理与限制

- `capture.h` 通过 DXGI Desktop Duplication 获取鼠标所在显示器的一帧画面。HDR 输出使用 FP16 scRGB，按当前显示器的 SDR 白电平归一化，再编码为 sRGB。举例来说，当参考白为 240 尼特时，线性像素按 240 ÷ 80 = 3 的比例换算。
- `HdrRegion.cpp` 使用同一帧绘制选区和生成截图，处理局部位图的纵坐标转换。`output.h` 编码 PNG 并生成兼容传统粘贴目标的 DIB。
- 输出面向 SDR。超过 SDR 白的原生 HDR 高光、超出 sRGB 色域的颜色可能被裁剪。程序不生成 HDR 格式的照片。
- 一次只处理一块横向显示器，只支持矩形。旋转屏、跨屏、受保护视频、独占全屏或禁用桌面复制的会话不在验证范围内。如需批注、窗口截图或录屏，可以直接打开 Windows 截图工具。
- 捕获的整屏帧只在内存中用于预览。确认后仅保存选区。程序不上传截图。若启用了系统剪贴板同步或图片目录同步，文件和剪贴板仍遵循系统设置。

## 构建

使用 64 位 Windows、PowerShell 7 和带有「使用 C++ 的桌面开发」组件的 Visual Studio 或 Build Tools。需要 MSVC、Windows SDK 和 C++/WinRT 头文件。已在 MSVC 14.51 和 Windows SDK 10.0.26100.0 上构建。构建脚本通过 vswhere 定位工具链。

在本目录运行下面的命令。默认只生成 `bin\HdrRegion.exe` 和 `bin\probe.exe`。

~~~powershell
pwsh -NoProfile -File .\build.ps1
.\bin\probe.exe
~~~

`probe.exe` 读取鼠标所在屏幕的一帧画面，并在控制台显示 HDR 状态、SDR 参考白、格式、尺寸和耗时。它不写入截图文件。

## 开发测试

~~~powershell
pwsh -NoProfile -File .\build.ps1 -Tests
Set-Location .\bin
.\test_selection.exe
~~~

`test_selection.exe` 在内存中检查正反向、贴边、窄条和整屏框选，并对 4K 画布连续重绘 84 帧。当前目录会写出三张以 `preview_test_` 开头的合成色阶图。

**以下两个程序会短暂显示彩色测试窗口并自动关闭。** 请在方便时分别运行，测试期间不要切换窗口或遮挡画面。它们不保存桌面内容，也不操作剪贴板。

~~~powershell
.\test_frame.exe
.\test_window.exe
~~~

- `test_frame.exe` 要求 HDR 主屏。它显示一张合成图，比较 GDI 与 FP16 捕获，并验证 PNG 解码结果及 DIB 行序。
- `test_window.exe` 要求 3840 × 2160 的 HDR 主屏。它复用窗口绘制逻辑，比较五次选框的实际合成像素与预期裁剪结果，并抽查外侧遮罩。

在 3840 × 2160、150% 缩放、SDR 参考白 240 尼特的测试环境中，五次选区共比较 11,301,706 个像素，错位为 0。PNG 和 DIB 各比较 264,480 个像素，差异均为 0。这些数据只对应上述合成图和测试环境。

[微软屏幕捕获说明](https://learn.microsoft.com/zh-cn/windows/apps/develop/media-authoring-processing/screen-capture) · [SDR 白电平换算](https://learn.microsoft.com/zh-cn/windows/win32/api/wingdi/ns-wingdi-displayconfig_sdr_white_level)
