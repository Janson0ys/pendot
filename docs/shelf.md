# 书架：查到的事实和定下的方向（2026-12-27）

第二段写任务单时用。标「试过」的是在改名副本（`SpeedyNQB`）里实测的，其余是读源码得出的，出处写在括号里。SpeedyNote 源码为 `v2.0.0-alpha1`，墨匣为 `71dd850`。

## 会影响做法的事实

- **书单改不动**。`NotebookLibrary` 是单例，方法都没有开放给外面；它把整份书单放在内存里，每次改动后 1 秒整个重写 `notebook_library.json`。从外面写进文件的内容会被盖掉（试过）。所以分类、封面、收藏要存在插件自己的文件里。
- **书单读得到**。`Launcher` 下的 `TimelineModel` 是普通的 `QAbstractItemModel`，用 `roleNames()` 能取到路径、名字、最近打开时间、缩略图路径（试过）。只有在这个软件里打开过的笔记才在书单里。
- **真实文件夹可行**。`.snb` 挪进子文件夹后用 `notebookSelected(新路径)` 能打开、写、存；旧记录留在内存里，下次启动时它自己清掉（试过；清掉一条是 `NotebookLibrary::load`）。
- **开着的笔记不能动**。在磁盘上移动开着的笔记，再写再存，旧位置会生成一份残本：清单在，没改过的页全部缺失（试过）。必须先存、再关、确认关了，才能移动、改名、删除。
- **自带的「复制」会串**。`duplicateNotebook` 原样拷贝，`notebook_id` 不变；原件开着时点副本，不会打开副本，显示的仍是原件，之后写的存进副本（试过，`openFileInNewTab` 里按编号判重后 `setDocumentPath`）。自己做复制时要换新的 `notebook_id`。
- **自带的「删除」是永久删除**。`deleteNotebooks` 用 `removeRecursively`，不进回收站，确认框也写着不能撤销。
- **自带的改名和删除只管第一个窗口**。它们用 `findExistingMainWindow()` 找窗口再关笔记；有多个独立窗口时，开在另一个窗口里的不会被关掉（读源码，没试）。
- 插件的页面可以盖住整个书架（`centralWidget()` 的子控件），跟着窗口缩放，Esc 返回和淡入淡出照旧，不产生新的原生窗口（试过）。
- 导出可以直接借用：对 `StarredView` 调 `exportToPdfRequested(QStringList)`，会弹出它自己的导出窗口（试过；`exportToSnbxRequested` 同一写法，没试）。新建、打开 PDF、导入是 `Launcher` 和 `FloatingActionButton` 的信号。
- 缩略图在 `缓存目录/thumbnails/<notebook_id>.png`，由 SpeedyNote 在保存或关闭笔记时生成，没打开过的没有。
- `document.json` 里有 `page_count`、`last_accessed_page`。扫 300 本：第一次 1.7 秒，之后 0.02 秒（试过）。要放后台扫。
- 桌面版没有定时自动保存，非正常退出后没有备份可找回（`autoSaveModifiedDocuments` 只在手机平台调用）。
- 纸张只有空白、方格、横线（`Page::BackgroundType`）。康奈尔、点阵、田字格没有。
- 墨匣把所有子文件夹都当文件夹（`library.cjs` 的 `scan`），`.snb` 放进 `D:\Notes` 会显示成空文件夹。两边的书库要分开。

## 方向

插件自己画书架，盖在 `Launcher` 上，打开仍走 `notebookSelected`。原书架留着不拆，出错时退回它。

- 书库是一个真实目录，默认 `D:\SpeedyNotes`，可以换。文件夹就是真实文件夹，笔记就是 `.snb`。
- 封面、收藏、文件夹颜色、最近打开存在书库里的 `.pendot/`，和墨匣的 `.inkfolio/` 同样的写法：先写临时文件再改名，启动时留一份备份。
- 删除进 `.pendot/trash`，能撤销，也能在「回收站」里还原。
- 书单里有、但不在书库里的笔记，列在「书库外」，可以移进来，不自动搬。
- 画面要求见 `design/shelf/brief.md`。
