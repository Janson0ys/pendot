# 圆点版（PenDot）

给手写笔记软件 [SpeedyNote](https://github.com/alpha-liu-01/SpeedyNote) 加功能的插件。它在启动时加载进去，不改原版的任何文件，直接打开原版就没有这些功能。

**这是个人做的非官方版本，和 SpeedyNote 的作者无关。** 圆点版出的问题请提到这里，不要去打扰原作者。

> PenDot is an unofficial plugin for SpeedyNote 2.0.0-alpha1 on Windows x64. It adds a dot cursor for the pen, shapes and dashed lines, hold-to-tidy strokes, notebooks in separate windows, and a bookshelf with real folders. Install SpeedyNote first, unzip the package from Releases, and start the exe inside: it finds SpeedyNote by itself. The interface and the manual are in Chinese only.

## 加了什么

- **圆点笔尖**：用钢笔写字时，光标是一个小圆点。
- **图形和虚线**：直线、箭头、圆、椭圆、矩形、三角形，实线和虚线一点就换。笔的颜色和粗细平时收起来，点一下才展开。
- **停住变形**：画完一笔停住 1 秒，歪的圆变圆，弯的线变顺，不抬笔还能接着拉大缩小。
- **独立窗口**：把标签拖出去就成了另一个窗口，各有各的工具栏和笔色。点一下或拖回去就能合上。
- **插入 PDF 先问放哪里**：当前页后面、最前面或最后面，PDF 存进笔记里；页面栏下面多一个"加一页"。
- **书架**：文件夹分类、封面、多选、搜索、回收站，笔记和文件夹都是硬盘上真正的文件。
- **贴图片**：在别处复制一张图，回到笔记按 Ctrl+V，或者点工具栏的图片按钮。
- **页面栏**：收藏、多选，把几页复制到另一本笔记，旋转，导出成 PDF。
- **选图和右键菜单**：套索能选图片，复制后点哪里就放到哪里。
- **绘王 B830 的板键和笔键**：截图、插页、换笔色。

详细用法见 [使用说明](使用说明.md)。

## 怎么用

1. 先装好 [SpeedyNote 2.0.0-alpha1](https://github.com/alpha-liu-01/SpeedyNote/releases/tag/v2.0.0-alpha1)，选 `amd64` 的安装程序。别的版本用不了。
2. 到 [Releases](https://github.com/Janson0ys/pendot/releases) 下载 `PenDot-…-win-x64.zip`，**整个解压**到一个固定的文件夹。
3. 退出正在运行的 SpeedyNote，双击 `SpeedyNote 圆点试用.exe`。它会自己找到 SpeedyNote，找不到时可以自己选位置。

**第一次打开时，Windows 会提示“已保护你的电脑”。** 这个程序没有买签名证书，下载的人也少，所以会这样。源代码都在这里，愿意用的话点“更多信息”，再点“仍要运行”；不放心就自己编译。开着“智能应用控制”的电脑会直接拦下，没有这个按钮，官方的 SpeedyNote 安装程序也一样会被拦。

**不想用了**，直接打开原来的 SpeedyNote，或者删掉解压出来的文件夹。删之前看一眼书架左下角的路径，别把放在里面的笔记一起删了。新建的笔记默认存在 `D:\SpeedyNotes`，没有 D 盘就存在「文档」里的 `SpeedyNotes`。

只支持 Windows x64。在一台全新的 Windows 11 虚拟机里从零装过，平时只有作者自己在用。SpeedyNote 2.0 还是测试版，圆点版也很新，**重要的笔记请另外备份**。

## 自己编译

需要 Python 3、放在 `PenDot` 旁边的 SpeedyNote（`v2.0.0-alpha1\{app}\speedynote.exe`，`{app}` 就是文件夹的名字），还有 `PenDot\sdk\` 里的两样东西：

- `sdk\clang64\`：MSYS2 的 `mingw-w64-clang-x86_64-qt6-base` 6.12.1
- `sdk\llvm-mingw-*\`：[llvm-mingw](https://github.com/mstorsjo/llvm-mingw) 的 x86_64 ucrt 版

```
python -X utf8 build.py             # 编译到 build\
python -X utf8 build.py --install   # 换上新插件，并重做启动器
python -X utf8 build.py --pack 0.1  # 打成别人能下载的压缩包
```

启动器只认和它一起做出来的那个插件，所以两个要一起换。自动测试的跑法见 [QA/说明.md](QA/说明.md)。

## 谁写的

需求和取舍由 [Janson0ys](https://github.com/Janson0ys) 定，代码、界面和测试由 AI 协助完成（Claude、GPT、Antigravity）。

## 许可证

Copyright (C) 2026 Janson0ys

本项目使用 [GNU GPL v3.0](LICENSE)，和 SpeedyNote 一样。软件按现状提供，不作任何担保。

图形识别改写自 inksnap，曲线拟合改写自 fit-curve，两者都是 MIT 许可证，原文见 [THIRD_PARTY.md](THIRD_PARTY.md)。
