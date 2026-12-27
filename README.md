# Personal Tools

两个可以单独使用的小工具。HDR Region 用于在 Windows HDR 桌面上截取矩形区域。离线练习册可以直接在浏览器里答题，也能用自己的 JSON 题库生成一份单文件练习册。

| 工具 | 直接下载 | 运行条件 |
| --- | --- | --- |
| [HDR Region](hdr-region/) | [Windows x64 便携版](https://github.com/Zhangwujiu/personal-tools/releases/latest/download/hdr-region-windows-x64.zip) | Windows 11 x64，解压后运行 `HdrRegion.exe` |
| [离线练习册](offline-quiz/) | [单文件网页](https://github.com/Zhangwujiu/personal-tools/releases/latest/download/practice.html) · [网页压缩包](https://github.com/Zhangwujiu/personal-tools/releases/latest/download/offline-quiz.zip) | 用现代浏览器打开 `practice.html` |
| 自建题库 | [练习册打包工具及示例](https://github.com/Zhangwujiu/personal-tools/releases/latest/download/quiz-builder.zip) | Python 3.10 或更高版本，只用标准库 |

[全部版本与文件校验值](https://github.com/Zhangwujiu/personal-tools/releases) · [截图工具构建说明](hdr-region/README.md) · [自建题库格式](offline-quiz/README.md)

## HDR Region

在 HDR 桌面上截网页、文档或游戏商店时，浅色背景容易变得一片白。HDR Region 从显示器读取线性像素和当前 SDR 参考白，转换成 8 位 sRGB 图像。选区内保留原图，选区外加暗色遮罩。松开鼠标后，程序将截图复制到剪贴板、保存为 PNG 并退出。

可以直接运行，也可以在 Windows 默认应用中为 `MS-SCREENCLIP` 选择 HDR Region，继续使用 Win + Shift + S。工具没有后台服务或全局键盘钩子。

![合成色阶图上，矩形选区内外的色带边缘保持连续](hdr-region/preview.png)

## 离线练习册

示例包含两组共 12 道原创题。可以按主题筛选、查看解析、放大题图，也可以把答错的题集中起来重练。题目和图片都随 HTML 保存，浏览器在本机记录最近一次作答。

![离线练习册示例页，左侧是读图题，右侧是进度和答题卡](offline-quiz/preview.png)
