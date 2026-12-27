# 离线练习册

把一份 JSON 题库和题图打包为单个 HTML 文件。答题、判分、解析、按主题筛选和错题订正都在浏览器里完成。

## 直接练习

[下载单文件网页](https://github.com/Zhangwujiu/personal-tools/releases/latest/download/practice.html)，或者[下载压缩包](https://github.com/Zhangwujiu/personal-tools/releases/latest/download/offline-quiz.zip)后解压。用现代浏览器打开 `practice.html` 即可。示例有 12 道原创题，分为「读图与统计」和「单位与计算」两组。

- 先选择题组，再按主题筛选。点击答题卡可以跳题，点击题图或解析图可以放大。
- 每题保留最近一次作答。错题本收集所有未订正的题。订正期间保持本轮题号，重新进入时移除已答对的题。
- 浏览器会尝试在本地存储进度。更换设备、移动文件、清除浏览器数据或使用隐私模式后，进度可能丢失。浏览器禁止存储时仍可在当前窗口作答。
- 同一份练习文件包含题目、答案和解析，适合自测。请勿将它用于需要保密答案的考试。

## 自建题库

[下载打包工具和示例](https://github.com/Zhangwujiu/personal-tools/releases/latest/download/quiz-builder.zip)，或直接使用源码中的本目录。需要 Python 3.10 或更新版本，运行时只依赖标准库。

在本目录运行 `python pack.py` 即可构建示例。要换成自己的题库，请复制 `example` 到本地目录，编辑 `bank.json`，将题图放在该 JSON 同一目录下。

~~~powershell
python .\pack.py .\local\bank.json -o .\dist
~~~

输出为 `dist/practice.html` 和只含这份网页的 `dist/offline-quiz.zip`。再次打包会更新同名输出。分享其中任一文件即可，无需发送题库目录。题库内容变化时会使用新的进度记录，旧作答不会影响新版判分。

## 题库格式

文件使用 UTF-8 编码。下面是一份可直接打包的最小示例。

~~~json
{
  "title": "计算练习",
  "questions": [
    {
      "id": "sum-1",
      "deck": "基础题",
      "topic": "加法",
      "prompt": "哪些算式的和等于 6？",
      "options": ["2 + 4", "2 + 5", "3 + 3"],
      "answer": "AC",
      "why": "2 + 4 和 3 + 3 都等于 6。"
    },
    {
      "id": "time-1",
      "deck": "基础题",
      "topic": "时间",
      "prompt": "半分钟等于多少秒？",
      "answer": 30,
      "unit": "s",
      "tol": 0,
      "why": "一分钟有 60 秒，60 ÷ 2 = 30。"
    }
  ]
}
~~~

| 字段 | 说明 |
| --- | --- |
| `id` | 全题库唯一的非空字符串 |
| `deck`、`topic` | 题组与主题，按首次出现的顺序展示 |
| `prompt`、`why` | 题目和解析，使用普通文本 |
| `options` | 选择题填写 2 到 26 个选项。两个选项用于判断题，数值题省略此字段 |
| `answer` | 选择题使用选项字母，多选如 `"AC"`，需选全。数值题填写 JSON 数字，不加引号 |
| `unit`、`tol` | 数值题可选。单位如 `"ms"`，允许的绝对误差默认是 0。输入时可带指定单位，也可只填数字 |
| `figure`、`solution` | 可选的题图、解析图。使用 `{"file":"samples.png","alt":"各批样本数量"}`，解析图只在作答后显示 |
| `ref` | 可选的文字出处或提示，在解析下方显示 |

题图只接受同一目录内的 PNG 或 JPEG 普通文件。图片会整张嵌入，包括原图中的元数据。分享前请检查题目和图片是否含个人资料，以及是否允许分发。网页不会从网络载入资源。

## 测试

运行 `python test_pack.py -v` 检查打包结果、题库隔离、错误答案格式、重复题号和无效图片路径。

浏览器回归测试为可选步骤，需 Node.js 和 Playwright。在本目录构建默认示例后，安装开发依赖并运行测试。

~~~powershell
python pack.py
npm install --no-save --no-package-lock playwright
npx playwright install chromium
node test_browser.cjs
~~~

若已有 Microsoft Edge，可跳过 Chromium 下载，在运行测试之前设置 `$env:QUIZ_BROWSER = 'msedge'`。测试使用独立的无界面浏览器，断网检查 1280、390、320 像素三种宽度，覆盖示例题的判分、刷新、订正、筛选、重置和题图缩放。
