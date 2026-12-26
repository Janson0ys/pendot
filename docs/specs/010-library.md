# 010 书库：扫描、移动、回收站、封面

给圆点版做一个新书架。这张单只做**文件层**，不碰界面：读书库、管笔记文件、画封面。界面在 011。

先读：`docs/shelf.md`（查清的事实，已实测，直接用）、`docs/specs/006-separate-windows.md`（笔记安全的要求）、`shapes.h`（代码风格）。SpeedyNote 的源码在 `build/speedynote-src/`，只读，不能改，也不能链接它的符号。`Document.cpp` 的 `saveBundle` / `loadBundle` / `toJson` 是 `.snb` 的格式，`ContainerFile.*` 是页文件的另一种写法，`PageBackground.cpp`、`VectorStroke.h`、`ImageObject.cpp`、`TextBoxObject.cpp` 是怎么画的。墨匣的同类代码在 `D:\Antigravity_daily\inkfolio\desktop\library.cjs`，同一作者，可以照它的思路。

**笔记不能丢，这是最重要的一条。** 任何一步失败，磁盘要回到操作之前的样子；绝不覆盖已有的文件；除了回收站里的「彻底删除」，不永久删除任何笔记。

## 文件
新增 `library.h`（书库）、`covers.h`（封面）、`pdfpages.h`（读 PDF）、`QA/library_test.cpp`、`QA/library_test.py`。别的文件都不要改，尤其 `build.py`、`pendot.cpp`、`QA/` 里已有的。`pendot.cpp` 由 011 来包含这几个头文件。

- 不依赖 QtWidgets，不用 `Q_OBJECT`（要异步就用 `QThreadPool` 和回调），只用已经链接的 QtCore、QtGui 和 Windows 自带的库。**不能加新的 `-l`**：`windows.data.pdf`、`combase` 等在运行时用 `LoadLibrary` / `GetProcAddress` 取。
- 放在 `namespace Shelf`。风格照 `shapes.h`：紧凑，少而准的英文注释，只写为什么。不留调试输出、没用到的代码和配置项。`-Wall -Wextra -Werror` 零警告，`-fno-exceptions -fno-rtti`。

## 书库
一个真实目录。文件夹就是真实文件夹，一本笔记就是一个 `名字.snb` 文件夹。书库自己的东西放在 `<根>/.pendot/`（设成隐藏）：`catalog.json`、`catalog.backup.json`、`trash/`、`work/`。根目录和 `.pendot` 都在第一次要写的时候才建，光是看不建。

### 数据
```cpp
struct Note {
    QString path;          // 绝对路径，正斜杠，和 QFileInfo::absoluteFilePath() 一致
    QString id, name;      // notebook_id；document.json 的 name，空就用文件夹名
    QString folder;        // 相对根目录，正斜杠，根是 ""
    QString pdf;           // PDF 文件名，不是 PDF 笔记就空
    QDateTime modified, opened;
    int pages=0, page=0;   // page 从 0 起，是 last_accessed_page
    QSizeF size;           // 第一页的大小
    bool canvas=false, starred=false, broken=false;
    int spine=-1;          // 用户选的书脊颜色 0-7，-1 自动
};
struct Folder { QString path, name; int colour=-1; };   // path 相对根目录
struct Trashed { QString id; int item; QString name, from; QDateTime when; int notes=0; bool folder=false; };
struct Shelved { QList<Note> notes; QList<Folder> folders; QString error; };
struct Outcome { bool ok=false; QString error, undo; QStringList paths; };   // paths 是操作后的位置，和传入的顺序一致
enum class Paper { Blank, Grid, Lines, Canvas };
struct PaperLook { QColor paper, line; int grid=32, lines=32; };
```
`error` 是给用户看的中文短句。

### 扫描
`static Shelved scan(const QString &root)`：线程安全，只读磁盘，不碰目录表。跳过以 `.` 开头的、符号链接和目录联接。`.snb` 里没有能读懂的 `document.json` 时 `broken=true`，照样列出来。一个文件夹读不了，不能让整个书架是空的。`modified` 取 `last_modified`，没有才用文件时间。300 本要在 0.1 秒内（文件已在缓存里时）。

`Shelved merge(Shelved)`：主线程，把星标、书脊、文件夹颜色、打开时间补上，并更新目录表。

### 目录表
`catalog.json`：`{version:1, notes:[{id,path,starred,spine,opened}], folders:[{path,colour}]}`。
- 对应关系：路径和编号都相同的优先；路径没了而编号还在别处，就跟过去（用户在文件管理器里挪了）；一个编号有几本时，只有路径相同的那本认领，不能两本抢同一条。
- 笔记暂时不见了，它的记录留 30 天再丢。
- 先写临时文件再替换。启动后第一次写之前留一份 `catalog.backup.json`。文件坏了就改名成 `catalog.damaged-<时间>.json`，用备份的，并从 `QString notice()` 说明；`version` 大于 1 时只读不写。
- 目录表坏了、写不了，都不影响看笔记和打开笔记。

### 操作
`class Library` 在主线程用，构造时给根目录。每个操作先重新核对磁盘，再动手。

| 函数 | 做什么 |
|---|---|
| `createFolder(parent,name,colour)` | 新建文件夹 |
| `createNote(folder,name,Paper,QSizeF,spine,PaperLook)` | 写一本能直接打开的笔记。分页的带一个空白页文件，画布的不带 |
| `importPdf(folder,file,spine)` | PDF 复制成 `名字.snb/source.pdf`，每页一条 `page_metadata`（宽高取整，带 `pdf_page`），不写页文件；`pdf_path` 写绝对路径，`pdf_relative_path` 写 `source.pdf`。打不开、要密码的拒绝 |
| `rename(path,name)` | 笔记（同时改 `document.json` 的 `name`）或文件夹 |
| `move(paths,folder)` | 可以混着笔记和文件夹。不能把文件夹放进自己里面。选中的东西里有上下级关系的，只动最上面的 |
| `duplicate(path)` | 副本叫「名字 副本」，**换新的 `notebook_id`** |
| `adopt(paths,folder)` | 把书库外的笔记移进来，见下 |
| `remove(paths)` | 移进回收站，`undo` 是这一批的编号 |
| `trash()`、`restore(id,item)` | 列出回收站；还原一项，`item=-1` 还原一批。原来的文件夹没了就重建，名字被占就用「名字 (2)」 |
| `purge(id,item)`、`emptyTrash()` | 彻底删除，只能删 `trash/` 里面的 |
| `star(paths,bool)`、`setSpine(path,int)`、`setColour(folder,int)`、`opened(path,QDateTime)` | 只改目录表。`opened` 只会往后推 |
| `prepareOpen(path)` | 打开之前调用，见下 |

共同的规则：
- 同名：新建、导入、复制自动加「 (2)」；改名、移动遇到同名就整个不做，说明是哪一本。只改大小写的改名要能成。
- 名字：去掉首尾空格，拒绝 Windows 不允许的字符和保留名、以 `.` 开头或结尾、以 `.snb` 结尾的文件夹名。导入 PDF 的名字不合格时替换掉那些字符。整条路径太长（笔记文件夹的路径加 90 个字符超过 259）时拒绝并说明。
- 一次动多个：先全部检查完再动第一个；中途失败，把已经动过的放回去。
- 新的一本先在 `.pendot/work/<编号>/` 里做完整，再一次改名放到位。
- 改 `document.json`：保留所有不认识的字段，用 `QSaveFile`，写完把文件的修改时间改回原来的，免得改名变成「刚修改」。
- 移动、改名、还原以后，目录表里的记录跟着走，文件夹里面的也一样。
- `.pendot/work` 里超过 1 小时的残留在构造时清掉。
- 动文件夹时，里面每一本的 PDF 位置都要校正（见下）。

**PDF 位置**。SpeedyNote 先认 `pdf_path`（绝对），找不到才用 `pdf_relative_path`；而且保存时拿失效的绝对路径去重算相对路径，两个一起失效，底稿就丢了（实测）。所以每次移动、改名、复制、还原以后，以及 `prepareOpen` 里，都要把两个写成对的：笔记里有 `source.pdf` 而且原来指的就叫 `source.pdf`，用它；否则绝对路径还在就用它；否则相对路径找得到就用它；都找不到就不动。`pdf_sources[]` 里的每一项同样处理，其中 `source.pdf` 那条只对 `primary` 的一项。已经正确的不要重写文件。

**`prepareOpen(path)`**：校正 PDF 位置；如果磁盘上另一本笔记（扫描结果里，或者传进来的「现在开着的」编号里）和它编号相同，给它换一个新编号，否则 SpeedyNote 会把它当成另一本（实测，见 `docs/shelf.md`）。签名你定，要能传入开着的笔记的路径和编号。

**`adopt`**：同一个盘直接改名。不同盘：复制到 `work/`，核对文件个数和每个文件的大小，放到位，原来的用 `QFile::moveToTrash` 移进 Windows 回收站；移不进去就把新的那份撤掉并报错。PDF 不在笔记里而找得到的，复制进来成为 `source.pdf`，原来的 PDF 不动。

复制大文件会慢：`duplicate`、`importPdf`、跨盘的 `adopt` 要能放到工作线程里跑（内部不能碰主线程的状态，或者拆成「线程里做文件」和「主线程登记」两步）。界面会保证同一时间只有一个操作。

## 封面
`QImage page(const QString &bundle,int page,int width)`，线程安全，`page=-1` 表示上次看到的那一页。
- 分页：纸色、方格或横线、图片、文字框、笔迹（粗细随压感，荧光笔按它的透明度），图层隐藏的不画。画出来要和 SpeedyNote 里看到的一致，线宽不足 1 像素时按透明度变淡，不要变粗。
- PDF：底是 PDF 那一页，上面是笔迹。没有页文件的页也要能画。
- 画布：以 `last_position` 附近为准，取一块 3:4 的区域；空的就画纸。
- 不认识的内容跳过，坏文件返回空图。单页超过 40 MB 的不画。
- `QImage cover(const Note &,int page,int width)` 带磁盘缓存：`QStandardPaths::CacheLocation` 下的 `pendot-covers/`，文件名由路径、页、宽度和相关文件的修改时间算出来。总量超过 200 MB 时先删最久没用的。

`pdfpages.h`：用 Windows 自带的 `Windows.Data.Pdf`（WinRT）取页数、每页大小（它给的就是 1/96 英寸）、画一页。SDK 里没有头文件，需要的接口自己声明，编号和函数顺序照 `D:\tools\msvc\sdk\Windows Kits\10\Include\10.0.22621.0\winrt\windows.data.pdf.h`（只读，编译时不能依赖它）。要在工作线程里用，自己初始化和收尾 COM。349 页的文件读完页数和大小不超过 1 秒。中文路径要能用。同一个文件连续读多页时不要每次重新打开。

## 测试
`QA/library_test.py` 照 `QA/shapes_test.py` 的样子编译并运行 `library_test.cpp`，在 `build/library-test/` 里建假书库，跑完清掉。不要碰 `D:\SpeedyNotes`、`D:\Notes`、任何真实笔记和真实的 SpeedyNote 设置。至少测到：

1. 扫描：多层文件夹、坏的 `.snb`、隐藏目录、目录联接、中文名、300 本的耗时。
2. 新建三种纸和画布；导入 PDF（自己生成一个三页、横竖不同的）；读回来核对 `page_order` 和 `page_metadata`、页数一致。
3. 改名、移动、混选、上下级、同名、只改大小写、路径太长、无效名字、中途失败能放回去（自己想办法制造失败，例如占住文件）。
4. 移动文件夹以后，里面 PDF 笔记的两个路径都对，修改时间没变，不认识的字段还在。
5. 副本编号不同，两边的页文件逐字节相同；`prepareOpen` 只给重复的那本换编号。
6. 回收站：删、撤销、单项还原、原文件夹没了、名字被占、清空；`purge` 拒绝 `trash/` 以外的东西，包括用 `..` 或联接绕出去的。
7. 目录表：改名、移动、文件管理器里挪动后，星标和颜色跟着；两本同编号不抢；坏文件用备份；高版本不写。
8. 封面：横线纸、方格纸、带图片和红色笔迹的页，在几个点上核对颜色；PDF 底加笔迹；坏页返回空图。

## 限制
不要改别的文件，不要 `git add` 或提交，不要运行 `build.py --install`，不要启动或结束 SpeedyNote、墨匣、Xournal++，不要联网。`sdk/` 和 `../v2.0.0-alpha1` 是指到别处的目录联接：只读，不要删、不要往里写。

## 验证
```
python QA/library_test.py
python build.py
```

## 汇报必答
1. 改了哪些文件；2. 两条命令的真实输出；3. 自己决定的地方，包括最后的函数签名；4. 已知风险，尤其是什么情况下笔记可能丢、断电时停在哪一步会怎样。
