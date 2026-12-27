# 圆点版（PenDot）

给手写笔记软件 [SpeedyNote](https://github.com/alpha-liu-01/SpeedyNote) 加功能的插件。它在启动时加载进去，不改原版的任何文件，直接打开原版就没有这些功能。

**这是个人做的非官方版本，和 SpeedyNote 的作者无关。** 圆点版出的问题请提到这里，不要去打扰原作者。

> PenDot is an unofficial plugin for SpeedyNote 2.0.0-alpha1 on Windows x64. It adds a dot cursor for the pen, shapes and dashed lines, hold-to-tidy strokes, notebooks in separate windows, and a bookshelf with real folders. The interface and the manual are in Chinese only. The launcher currently expects a fixed folder layout, described below.

## 加了什么

- **圆点笔尖**：用钢笔写字时，光标是一个小圆点。
- **图形和虚线**：直线、箭头、圆、椭圆、矩形、三角形，实线和虚线一点就换。
- **停住变形**：画完一笔停住 1 秒，歪的圆变圆，弯的线变顺，不抬笔还能接着拉大缩小。
- **独立窗口**：把标签拖出去就成了另一个窗口，各有各的工具栏和笔色。点一下或拖回去就能合上。
- **书架**：文件夹分类、封面、多选、搜索、回收站，笔记和文件夹都是硬盘上真正的文件。
- **选图和右键菜单**：套索能选图片，复制后点哪里就放到哪里。
- **绘王 B830 的板键和笔键**：截图、插页、换笔色。

详细用法见 [使用说明](使用说明.md)。

## 现在能不能用

目前只在作者自己的一台电脑上用过，别人的电脑上没有试过。

- 只支持 Windows x64 上的 **SpeedyNote 2.0.0-alpha1**。启动器会核对版本，对不上就不启动。
- 启动器还不会自己找 SpeedyNote 装在哪，只认下面这种摆法：

```
任意文件夹\
├─ v2.0.0-alpha1\
│  └─ {app}\            ← SpeedyNote 2.0.0-alpha1 的全部程序文件，文件夹就叫 {app}
│     └─ speedynote.exe
└─ PenDot\              ← 这个仓库
   └─ SpeedyNote 圆点试用.exe
```

想试的话，先退出 SpeedyNote，再双击 `SpeedyNote 圆点试用.exe`。不想用了，直接打开原版，或者删掉 `PenDot` 文件夹。书架里新建的笔记默认存在 `D:\SpeedyNotes`，没有 D 盘就存在「文档」里，删插件不会删笔记。

SpeedyNote 2.0 还是测试版，圆点版也很新，**重要的笔记请另外备份**。

## 自己编译

需要 Python 3，按上面的位置放好的 SpeedyNote，还有 `PenDot\sdk\` 里的两样东西：

- `sdk\clang64\`：MSYS2 的 `mingw-w64-clang-x86_64-qt6-base` 6.12.1
- `sdk\llvm-mingw-*\`：[llvm-mingw](https://github.com/mstorsjo/llvm-mingw) 的 x86_64 ucrt 版

```
python -X utf8 build.py             # 编译到 build\
python -X utf8 build.py --install   # 换上新插件，并重做启动器
```

启动器只认和它一起做出来的那个插件，所以两个要一起换。`--install` 还会写到 `Select\plugins\generic\`，要先建好这个文件夹。自动测试的跑法见 [QA/说明.md](QA/说明.md)。

## 谁写的

需求和取舍由 [Janson0ys](https://github.com/Janson0ys) 定，代码、界面和测试由 AI 协助完成（Claude、GPT、Antigravity）。

## 许可证

Copyright (C) 2026 Janson0ys

本项目使用 [GNU GPL v3.0](LICENSE)，和 SpeedyNote 一样。软件按现状提供，不作任何担保。

图形识别改写自 inksnap，曲线拟合改写自 fit-curve，两者都是 MIT 许可证，原文见 [THIRD_PARTY.md](THIRD_PARTY.md)。
