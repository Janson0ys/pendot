# 018 页面栏：收藏、多选、复制粘贴、导出、删除

用户原话：「我希望你的那个侧边栏做的稍微功能多一点（参考 GoodNotes）。它可以选中标注收藏，左上角有 3 个点，点开会出现一个 select pages，这个一定要有。多选完之后可以进行 copy，或者说 rotate，或者说 export，或者说其他的方式。然后它可以在这个页面内进行粘贴，或者可以到另一个笔记本把这几页粘贴复制到另一边去。然后你这个动效也稍微做一点点。」

规则由 Claude 定，样子由 Antigravity 定（`design/sidebar/设计说明.md` 第一、三、四节，画面稿 `design/sidebar/sidebar.html` 里可以点，参考截图在 `design/sidebar/ref/`）。两边不一致时按这张任务单。SpeedyNote 是闭着用的程序，插件从外面调它；它这一版的源码放在 `build/sn-source/`，只读参考。

## 现成的，直接用，不改

- `native.h`：收藏、从别的笔记导入页、读没打开的笔记、导出 PDF。都在测试副本里试过。用前看一次 `Native::ready()`，不成立就不装这个页面栏。
- `motion.h`：`motion(ms)` 遵守 Windows 的动画开关，`animate`、`appear`。
- `addpage.h` 的 `pageList(win)`、`insertpdf.h` 的 `PageState`、页码解析（`InsertPdf::parse`，要共用就提成函数）、`shelfdialogs.h` 的 `Dialog`、`theme.h` 的 `Look`、`tintedSvg`、`PenButton`、`Theme::menu`、`notebooks.h` 的 `noteWindows`、`NotebookIndex`、`findPaper`、`selection.h` 的 `toast`。

## 现状（已查实）

- `PagePanel`：竖向布局，第一个是它自己的多选条（平时隐藏，默认栏宽下文字被切掉），第二个是 `PagePanelListView`；`AddPage` 在最后加了底条，按钮浮在列表上。
- 列表模型角色：`Qt::UserRole+1` 页号（从 0 数），`+3` 是不是当前页，`+6` 高宽比。模型只有一个，换标签、分屏换边时重置。一格里：缩略图宽 = `sizeHintForIndex` 的宽 − 16，水平居中，上边距离见 `PageThumbnailDelegate`；下面是「Page N」。栏宽到 340 左右会变成两列。
- 它自己的多选：给 `PagePanelActionBar` 发信号 `selectModeToggled(bool)`，`PagePanel` 就进出多选，并发 `selectModeChanged(bool)`。多选时列表的选择模式是 `NoSelection`，选中的页在 `selectionModel()` 里（可以由代码改），左上角圆圈由它画；从已选中的缩略图开始拖，可以拖到分屏的另一边。换笔记会自动退出多选。浮在旁边的操作条上有个箭头图标的按钮，也是开关这个多选。
- 单击缩略图跳到那一页。笔点下来时，列表收到的是系统补的鼠标事件（`source()` 不是 `NotSynthesized`），它按"触摸"处理：按住拖动是滚动，抬起算点击，长按开始换位置。
- 删页：`PagePanel` 发信号 `deleteSelectedRequested(QList<int>)`，主窗口会删掉、一步撤销、刷新、标记未保存。不许删光。
- 收藏 `Page::isBookmarked` 会随笔记保存，但 SpeedyNote 没有界面。`Native::hasBookmark` 会把没载入的页从磁盘读进来，长 PDF 一次全读会卡。`Native::setBookmark` 改完要让标签变成"未保存"（发一次 `DocumentViewport` 的 `documentModified()`）。
- 导入页支持源笔记就是自己；一步撤销；PDF 底图、图片都会跟着过去，存盘时收进这本笔记。

## 要做成

新文件 `pagepanel.h`。每个笔记窗口一套。

### 1. 标题行（一直在，列表上方）
- ⋯：菜单「选择页面」；有复制好的页时，加一条线和「粘贴 N 页到第 M 页后面」（M 是当前页）。
- 筛选：「全部页面」/「只看收藏」。只看收藏时按钮写「收藏」，列表只留收藏的页；没有收藏时中间写「点缩略图右上角的书签就能收藏」。换笔记回到「全部页面」。只看收藏时不许拖动换位置，隐藏「加一页」。取消了最后一个收藏、撤销、加删页以后，列表都要对。
- 页是一点一点查的：每次事件循环最多花 8 毫秒读没载入的页，查过的记住（按页的编号记）；画的时候绝不读磁盘。

### 2. 每张缩略图
- 右上角书签：空心 / 实心，点一下收藏或取消，不跳页。
- 页码右边 ⌄：菜单「收藏」或「取消收藏」、「复制」、「粘贴 N 页到后面」（有才显示）、「旋转 90°」、「导出…」、「删除」。
- 多选时这两个都不显示。画在盖住列表视口的一层透明子控件上，它不吃鼠标；点击在视口的事件过滤器里判断。不要换掉 SpeedyNote 的 delegate。
- 点在书签或 ⌄ 上：按下和抬起都在同一个热区里才算；从那里开始拖动不能变成换页位置。

### 3. 选择页面
- 从 ⋯ 或旁边那个箭头按钮进入，都用它自己的多选，但它的多选条一直藏着，换成我们的两行：
  - 「全选 / 全不选」、「已选 N 页」、「完成」。
  - 「复制」「旋转」「导出」「更多」。更多里：「收藏」（选中的全是收藏时写「取消收藏」）、「按页码选…」、「删除」。一页没选时，除了「按页码选…」都灰掉。
- 点缩略图任何地方（包括圆圈）就选中或取消，不跳页。笔或触摸拖动照旧滚动。从已选中的开始拖，照旧能拖到分屏另一边。
- 「按页码选…」：一个小对话框（`Dialog`），输入框占位「例如 3-7, 12」，确定后选中这些页（替换原来的选择），写错时的提示和插入 PDF 一样。
- Esc 等于「完成」（焦点在这个窗口、没有别的东西先接走时）。

### 4. 复制和粘贴
- 复制：记住这本笔记是谁、这几页的编号（按页的先后，不按点的先后），整个程序共用一份。复制后退出多选，提示「已复制 N 页 · 到任何一本笔记里粘贴」。这时存不存盘都行，粘贴时读的是最新的内容。
- 复制了以后，**每个**笔记窗口的标题行下面出现粘贴条「粘贴 N 页到第 M 页后面」和 ✕，M 跟着当前页变。多选时、无限画布时不出现。贴完，所有窗口的粘贴条收起；点 ✕ 也是所有窗口收起。收起以后，⋯ 和 ⌄ 里仍然能贴，直到复制了别的。
- 粘贴：插到指定的页后面，滚到插进去的第一页，提示「已粘贴 N 页 · 按第 2 键撤销」。
  - 源笔记开着（在任何窗口）就用开着的那份 `Document`，注意它可能在另一个窗口；没开着就 `Native::load(路径)`，用完就放掉。
  - 源笔记找不到了，或者那几页已经被删了：「原来的页找不到了，没有粘贴」，粘贴条收起，清掉这份记录。只找到一部分就贴找到的，说实际页数。
  - 贴成功后，和插 PDF 一样给 `DocumentViewport` 设上「撤销记录里有插入的页」的标记（`insertpdf.h` 的 `PageActions`），我们删页成功后也设上：道理相同，后面有人在前面插页、换位置时，它按旧页号撤销会删错页。

### 5. 旋转
由下一张任务单做。这次先建 `turnpages.h`，里面只有 `static void turnPages(QWidget *view,const QList<int> &rows)`，提示「旋转还没做好」。按钮和菜单接到它。旋转完保持多选和选中。

### 6. 导出
- 系统保存窗口：标题「导出 PDF」，默认名「笔记名 第1-2页.pdf」（不连续写成 `第1-2,5页`，太长时只写「笔记名 N页」，去掉文件名不许用的字符）。起始文件夹和插入 PDF 用同一个记录，选完写回。
- 先导到同一文件夹里的临时文件，成功后再换成目标名，这样覆盖一份正在当底图用的 PDF 也不会坏；换不过去、写不进去：「没能导出，请换个位置或名字」，删掉临时文件。
- 导出时鼠标变成等待，完成后提示「已导出 N 页」。多选保持。

### 7. 删除
- 不弹确认。提示「已删除 N 页 · 按第 2 键撤销」。选中了全部页：「至少要留一页」，不删。删完留在多选，选中清空。

### 8. 其他
- 栏宽 156–400 都要能用，不裁字；小于 176 时操作行只留图标，带悬停提示。
- 深浅跟着页面栏自己走，判断方法见 `AddPage::place`。
- 笔和鼠标都能点，一次点击只算一次（`PenButton`）。按钮不抢键盘焦点。
- 笔记窗口、标签在对话框开着时被关掉不能崩（`QPointer`）。
- `AddPage` 要继续正确：多选、只看收藏时隐藏，其余情况位置不变。

### 9. 动效
设计说明第三节 2a、2b、3a、3b、4、5a。用 `motion.h`。菜单用 `appear`（120 毫秒，4 像素）。侧栏总宽和画布不动。

## 对象名（测试要用）

标题行 `PenDotPages`，里面 `PenDotPages.more`、`.filter`、`.all`、`.count`、`.done`、`.copy`、`.turn`、`.export`、`.other`；粘贴条 `PenDotPageClip`，里面 `.paste`、`.close`；空状态文字 `PenDotPages.empty`；标记层 `PenDotPageMarks`；菜单 `PenDotPagesMenu`，动作名 `pd.select`、`pd.paste`、`pd.everything`、`pd.favourites`、`pd.mark`、`pd.copy`、`pd.turn`、`pd.export`、`pd.delete`、`pd.range`；对话框 `PenDotPageRange`。标记层给测试留两个可以用元对象调的函数：`Q_INVOKABLE QRect markRect(int row)`、`Q_INVOKABLE QRect moreRect(int row)`，返回视口坐标里的热区。

## 允许改的文件

新建 `pagepanel.h`、`turnpages.h`；改 `addpage.h`、`insertpdf.h`、`pendot.cpp`，`theme.h` 需要时小改。其他一律不碰，尤其 `native.h`、`motion.h`、`selection.h`、`draw.h`、`toolicons.h`、`shelfdialogs.h`、`QA/`、`design/`、`docs/`、`plugins/`、`Select/`、`*.exe`、`*.cs`、`*.md`。另一个人同时在改 `selection.h`、`draw.h`、`theme.h`、`toolicons.h`、`shelfdialogs.h` 和 `pendot.cpp` 的 `Board`、`InsertPoint`，`pendot.cpp` 里只改和你有关的几行（引入和安装）。

写法跟现有文件一致：能复用就复用，不加没人用的参数和设置，注释用英文、只写"为什么"。估计 600 行上下，明显超出就先想想是不是写复杂了。图标从 `design/sidebar/icons/` 嵌进代码，不读磁盘文件。

不要运行 `build.py --install`、`--pack`，不要启动或结束 SpeedyNote，不要联网，不要 `git add`、提交。

## 验证

`python -X utf8 build.py` 编译通过、没有警告。界面测试由 Claude 跑。

## 汇报必答

1. 改了哪些文件；2. 编译命令的真实输出；3. 任务单没写、自己决定的地方；4. 已知风险。
