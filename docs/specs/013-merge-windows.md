# 013 拆开的窗口怎么合回去

用户原话：「分开完合不回去了咋整」。查到的原因：拆开以后每个窗口只剩一本，标签行自动藏起来了，没有标签可拖；能拖的只有顶栏正中的笔记名，看不出来能拖，另一个窗口还可能把它挡住。用户会去拖标题栏或顶栏，而那只会移动窗口。

规则由 Claude 定稿。先读 `docs/specs/006-separate-windows.md` 和 `007`，那里的规则继续有效，尤其是「笔记不能丢」。相关代码：`tabdrag.h`、`transfer.h`、`windowlayout.h`、`routing.h`、`notebooks.h`。

## 参考
- Chromium `chrome/browser/ui/views/tabs/dragging/tab_drag_controller.cc`：窗口里只剩一个标签时，拖它就是拖整个窗口；指针进到另一个窗口的标签行（上下各放宽 15 像素，触摸 50）就合过去。找目标窗口时跳过正在拖的那个。
- Qt-Advanced-Docking-System `src/FloatingDockContainer.cpp`：在 Windows 上听 `WM_ENTERSIZEMOVE`、`WM_MOVING`、`WM_EXITSIZEMOVE`，拖的时候显示预览，松手才合，Esc 取消。
只参考做法，不要抄代码（ADS 是 LGPL）。

## 一、拖整个窗口合并
- 有两个以上笔记窗口时，拖一个窗口（系统标题栏，或顶栏灰色空白处），指针到了另一个笔记窗口的**顶部**：标题栏、顶栏、标签行合起来的区域，往下再放宽 20 像素，就显示现有的合并预览（蓝框加「合到 某某」，不要布局条和名字小条）；离开就消失。松手合过去，拖的那个窗口的**全部标签**都跟着走，它当前那本在最前。
- 指针在另一个窗口的其他地方（纸面上）松手，只是移动窗口，和现在一样。
- 以真正看得见的窗口为准，跳过正在拖的窗口、预览浮层和看不见的系统窗口：目标的顶部被别的软件盖住时不合并。
- Esc 或松手前离开：不合并。合并失败或保存被取消：回到拖之前的位置和大小，笔记都在原窗口，提示一句。
- 合并后：拖之前两个窗口正好左右拼满屏幕的，剩下的最大化；否则目标窗口的位置大小不变，原来最大化的还是最大化。
- 系统标题栏和顶栏走 Windows 自己的移动循环时，用上面三个消息判断；只有 `WM_MOVING` 出现过才算移动，拉边改大小不算。顶栏自己跟随指针的那条路（笔驱动不给鼠标键时）用同一套判断。不要在窗口消息里直接合并，等消息处理完再做。
- 指针位置用 `QCursor::pos()`；判断窗口是否可见用 `IsWindowVisible`；测试工具会替换这两处。`DwmGetWindowAttribute` 查不到是否隐藏时，当作没有隐藏。

## 二、一点就合的按钮
- 有两个以上笔记窗口时，每个窗口的顶栏右侧、全屏按钮左边，多一个按钮，图标 `design/antigravity/toolbar/merge.svg`，大小、悬停和按下的样子、深浅色都和旁边的按钮一致。对象名 `PenDotMerge`，提示文字「合成一个窗口」。只剩一个窗口就消失。
- 点一下：其他笔记窗口的全部笔记都收到**这个**窗口里来，这个窗口当前那本仍在最前，撤销记录不动。完成后这个窗口最大化；它原来全屏就保持全屏。
- 有一本没存成就停下：没搬的原样留着，已经搬过来的留在这里，不能丢，也不能两边都开；提示一句。
- 笔、鼠标都能点。书架打开时按钮跟着窗口隐藏即可。

## 允许改的文件
`tabdrag.h`、`transfer.h`、`windowlayout.h`、`routing.h`、`notebooks.h`、`theme.h`、`pendot.cpp`，可以新建头文件。其他一律不碰，尤其 `QA/`、`design/`、`docs/`、`DESIGN.md`、`使用说明.md`、书架的文件（`shelf*.h`、`library.h`、`covers.h`、`pdfpages.h`）、`plugins/`、`Select/`、`*.exe`。不要运行 `build.py --install`，不要启动或结束 SpeedyNote，不要联网，不要 `git add`、提交或打包。

## 验证
```
python build.py
python QA/shapes_test.py
```
界面测试由 Claude 跑，预期在 `QA/cases.py` 的 `merge-*`，模拟标题栏的命令是 `QA/probe.cpp` 里的 `title`。

## 汇报必答
1. 改了哪些文件；2. 两条命令的真实输出；3. 自己决定的地方；4. 已知风险。
