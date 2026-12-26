# 011 书架的界面

用 010 的文件层做一个新书架，盖住 SpeedyNote 自带的那个。规则已定，不要另改；实现方式由你定。

先读：`DESIGN.md` 的「书架」一节（尺寸和颜色以它为准）、`design/shelf/shelf.html` 和 `shelf.png`（样子照它画）、`docs/shelf.md`（查清的事实）、`library.h`、`covers.h`、`docs/specs/010-library.md`、`notebooks.h`、`routing.h`、`transfer.h`（哪本笔记开在哪个窗口、怎么保存和关闭，直接用，不要另写一套）、`toolicons.h`、`theme.h`。SpeedyNote 的源码在 `build/speedynote-src/`，只读。墨匣的界面在 `D:\Antigravity_daily\inkfolio\src\`，同一作者，交互可以照它。

## 接入
- `Launcher` 第一次显示时，在它的 `centralWidget()` 上放一个 `PenDotShelf`，铺满，跟着缩放。已实测：不产生新的原生窗口，淡入淡出、Esc 返回照旧。原来的书架留在下面不动，不删不改它的控件。
- 找不到需要的东西（`TimelineModel`、`centralWidget()`）就什么都不装，用户看到原来的书架。
- 读「最近打开」：`TimelineModel` 按 `roleNames()` 取 `bundlePath`、`lastAccessed`。里面不在书库目录下的笔记，就是「书库外」。它的 `dataReloaded()` 触发重新读取。
- 打开笔记：`Library::prepareOpen` → 对 `Launcher` 调 `notebookSelected(QString)`。已经开着的笔记不要动它的文件，直接调，`routing.h` 会把那个窗口提到前面。判断开没开用 `findPaper`：只给路径查到的就是这一本；只给编号查到的是另一本编号相同的，把它传进 `prepareOpen` 的 `open`，打开前换编号。
- 导出：对 `StarredView` 调 `exportToPdfRequested(QStringList)`、`exportToSnbxRequested(QStringList)`。开着而且有改动的先保存。
- 返回：`Launcher` 的 `returnToMainWindowRequested()`。
- 书库目录：`preferences.ini` 的 `shelf/root`，没有就是 `D:\SpeedyNotes`，没有 D 盘用「文档」里的 `SpeedyNotes`。环境变量 `SN_PENDOT_LIBRARY` 优先，测试用。`shelf/root` 设过、现在却找不到（硬盘没接上），显示「找不到书库 …」，不能写，也不能另建一个空的。
- 扫描和画封面都在工作线程（封面每次只排看得见的和前后各一屏，滚走了的不再画），结果回主线程时先核对是不是最新一次。书架显示、窗口激活、每次操作以后重新扫描，保持滚动位置、选中项、当前文件夹。

## 动文件之前先关笔记
改名、移动、删除、移进书库涉及的笔记（文件夹里的也算）只要开着：保存 → 确认存了 → 关掉 → 确认关了 → 再动文件。书架在前面时笔记窗口是隐藏的，已实测 `saveDocument`、`tabCloseRequested`、最后一个标签 `close()` 整个窗口都能用。任何一步没成就停下，文件不动，提示「「X」没能保存，没有移动」。关掉以后不自动重新打开，在提示里说明：「已移动，「X」已保存并关闭」。

创建副本只保存，不关：副本里要有还没存的字，接着在原件上写的字要留在原件里。

## 画面
从左到右、从上到下照画稿。对象名供测试用，必须照写。

**左栏**：图标和「圆点书架」；`PenDotShelf.back` 返回笔记（有开着的笔记时才出现）；导航 `PenDotShelf.nav.all`（书架）、`.recent`（最近打开）、`.starred`（收藏）、`.pdf`（PDF）、`.outside`（书库外，有才出现，带数量）；文件夹树 `PenDotShelf.tree`（`QTreeView` 或它的子类，节点文字就是文件夹名）；`PenDotShelf.nav.trash` 回收站；`PenDotShelf.root` 书库路径，点开菜单：在文件管理器中打开、换一个文件夹…、换回原来的书架。

**顶栏**：后退 `PenDotShelf.prev`、前进 `PenDotShelf.next`；当前位置，进了文件夹是一级一级可点的路径（`PenDotShelf.crumb.0` 是「书架」，`.1` 起是各级文件夹）；`PenDotShelf.search`、`PenDotShelf.newFolder`、`PenDotShelf.import`、`PenDotShelf.newNote`。窄了先把按钮收成图标，再收窄搜索框。

**二级栏**：数量；`PenDotShelf.sort`（修改时间、打开时间、名字、页数；再选一次同一项就反过来）、`PenDotShelf.select`、`PenDotShelf.grid`、`PenDotShelf.list`。多选时整条换成：「已选 3 项」、全选、移动到…、收藏、导出、删除、完成（`PenDotShelf.batch.all`、`.move`、`.star`、`.export`、`.remove`、`.done`）。

**内容** `PenDotShelf.canvas`：自己画，只画看得见的。
- 书架首页：继续写（最近打开的，最多 4 张，每张不窄于 380，放不下就少放）→ 文件夹 → 没进文件夹的笔记。进了文件夹：子文件夹 → 里面的笔记，没有「继续写」。继续写里包括书库外的。
- 最近打开、收藏、PDF、书库外、搜索结果：平铺，每本第三行写所在文件夹。最近打开固定按时间排。
- 排序时文件夹总在前面，按名字；名字用中文 `QCollator`，数字按大小。
- 列表：每行 44 高，书脊色、名字、文件夹、页数、修改时间、星。
- 封面用 `Shelf::cover`，按屏幕缩放倍率取，不能发糊；还没画好时先是白纸加书脊，不转圈。损坏的写「打不开」，不能打开，只能在文件管理器中显示和删除。
- 笔记封面右上角：鼠标移上去出现星（收藏了的一直在名字右边）；名字右边移上去出现「⋯」。PDF 封面右上角小字 PDF。
- 时间写法：刚刚、12 分钟前、今天 22:10、昨天 22:10、前天、5 天前、12 月 3 日、2025 年 12 月 3 日。
- 空的时候：一句话加该用的按钮。书架首页是空的而有书库外的笔记时，写「另有 11 本放在别的文件夹里」，加「去看看」。

`PenDotShelf.canvas` 上给测试用的三个 `Q_INVOKABLE`：`QStringList items()` 按画面顺序列出 `recent:名字`、`folder:名字`、`note:名字`、`trash:名字`；`QStringList picked()` 列出选中的；`QRect itemRect(QString)` 给出它在 canvas 里的位置（滚出去的也给），`star:名字`、`more:名字` 给出星和「⋯」能点的范围。

## 操作
**点**：单击打开笔记或进文件夹。右键或「⋯」出菜单。按住不动 0.5 秒进多选并选中它。按 Ctrl 点也是选中。多选时单击是选中或取消。
**拖**：按住移动 8 像素开始拖。跟着指针的是缩小的封面或文件夹，多于一个时写数量。能放的地方：文件夹卡片、左栏的树和「书架」、顶栏路径里的上级；指到时用蓝色细边。拖到上下边缘自动滚动，树上停 0.6 秒自动展开。松在别处就取消，Esc 也取消。书库外的笔记拖进文件夹等于移进书库。
**笔**：笔当鼠标用。在空白处按住拖动是滚动。侧键（右键）出菜单。
**键盘**：Ctrl+F 或 `/` 搜索；Esc 依次是取消拖动、清空搜索、退出多选、返回笔记；方向键移动、回车打开、F2 改名、Delete 删除、Ctrl+A 全选（多选时）、Alt+左右 前进后退。其余按键交还给 `Launcher`。焦点在哪要看得出来。
**外面拖进来**：PDF 导入到当前文件夹；`.snb`、`.snbx` 交还给 `Launcher` 处理。

**菜单**
- 笔记：打开；收藏 / 取消收藏；重命名…；移动到…；创建副本；书脊颜色 ▸（自动和 8 个色块）；导出 ▸（PDF…、SNBX 笔记包…）；在文件管理器中显示；删除。
- 文件夹：打开；重命名…；移动到…；颜色 ▸；在文件管理器中显示；删除。
- 书库外：打开；移进书库…；导出 ▸；在文件管理器中显示。
- 回收站里的：还原；彻底删除…。回收站页面右上有「清空回收站…」（`PenDotShelf.emptyTrash`）。
- 空白处：新建笔记…；新建文件夹…；导入 PDF…。

**新建笔记**（对话框 `PenDotNewNote`）：名字 `.name`（空着就叫「未命名」）；纸 `.lines`、`.grid`、`.blank`、`.canvas`，画成小样；大小 A4、A5、B5、Letter `.size`；横向 `.landscape`；书脊颜色；取消、`.create` 创建并打开。建在当前文件夹，不在文件夹里就建在最外层。记住上次选的纸、大小、方向（`shelf/paper` 等），第一次是横线、A4、纵向。选画布时大小和方向变灰。纸的颜色、线色和间距读 SpeedyNote 的设置（`QSettings(组织,"App")` 的 `background/color`、`gridColor`、`gridSpacing`、`lineSpacing`，默认见 `MainWindow.cpp` 的 `addNewTab`，组织名照 `penDotOrganization()`），只读。
**新建文件夹、改名**（`PenDotName`，`.name`、`.ok`）：新建时可以选颜色。名字不合格就在框下面写原因，不关对话框。
**移动到**（`PenDotMove`，`.tree`、`.ok`）：文件夹树，最上面是「书架」，可以在里面新建文件夹。不能选的变灰。
**导入** 菜单：PDF…（能选多个）；SNBX 笔记包…（发 `FloatingActionButton` 的 `importPackage()`，`BatchImportDialog` 出现时把目标文件夹填成当前文件夹）。导入一个 PDF 就直接打开，多个就留在书架上并提示数量。
**删除**：笔记不确认，直接进回收站，提示条带「撤销」（`PenDotShelf.toast`、`PenDotShelf.undo`）。文件夹里有东西时先问「「电路」和里面的 6 本笔记会一起移进回收站」。「彻底删除」和「清空回收站」必须问，写明「找不回来」，默认按钮是取消。这几个确认框都叫 `PenDotAsk`，确认按钮 `PenDotAsk.ok`。
**移动、改名、副本** 成功也用提示条说一句；移动也能撤销：按原来的文件夹分组移回去，有一组没成就说明是哪几本。
**慢的操作**（复制、导入、跨盘移进来）在工作线程做，期间提示条写「正在复制…」，别的文件操作不能点，书架还能滚动。关窗口要等它做完。

**换回原来的书架**：`shelf/native` 记住，立刻收起新书架。原书架左栏最下面放一个「圆点书架」按钮 `PenDotShelfBack` 换回来。

## 细节
- 亮暗跟着 SpeedyNote 走，运行中切换也要跟。`Launcher` 的样式表会传到子控件上，自己的控件样式要写全。
- 所有图标是单色 SVG，编进代码，照 `toolicons.h` 的办法按倍率取，不能发糊。线宽 1.75。
- 书架第一次出现不超过 150 毫秒，300 本时滚动不卡。笔记窗口里写字的路径一点都不能变慢：书架藏起来时不扫描、不画封面。
- 按钮和自画的内容都要有 `accessibleName`；提示文字只给图标按钮。
- 文案照这里写的，不加解释性的副标题。

## 允许改的文件
新增 `shelf.h`、`shelfview.h`、`shelfdialogs.h`、`shelficons.h`（可以少于这几个，不要更多）；改 `pendot.cpp`（只为包含和安装）、`theme.h`（只为和书架有关的那几行）；`library.h`、`covers.h`、`pdfpages.h` 有缺陷或缺少接口时可以改，改了要让 `QA/library_test.py` 仍然全过。别的都不要碰，尤其 `QA/`、`DESIGN.md`、`design/`、`docs/`、`使用说明.md`、`plugins/`、`Select/`、`*.exe`、`notebooks.h`、`routing.h`、`transfer.h`。

不要运行 `build.py --install`，不要启动或结束 SpeedyNote、墨匣、Xournal++，不要联网，不要 `git add` 或提交。`sdk/` 和 `../v2.0.0-alpha1` 是目录联接，只读。代码风格照现有的头文件：紧凑，少而准的英文注释，不留调试输出和没用到的代码。`-Wall -Wextra` 零警告。

## 验证
```
python QA/library_test.py
python build.py
```
界面测试由 Claude 跑，预期在 `QA/shelf_cases.py`，可以读；命令在 `QA/shelfprobe.h`。

## 汇报必答
1. 改了哪些文件；2. 命令的真实输出；3. 自己决定的地方；4. 已知风险，尤其是什么情况下笔记可能丢、哪些地方和画稿不一样。
