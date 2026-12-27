# 019 旋转页面；从别的笔记粘贴过来的页不能丢底图

页面栏（018）里已经有「旋转」的按钮和菜单，`turnpages.h` 里的 `turnPages(view, rows)` 现在只弹一句「旋转还没做好」。这次把它做出来，并补上跨笔记粘贴的一个漏洞。

`native.h` 里新加了要用的函数，下面每一步都在测试副本里单独试通过，直接用，不改。SpeedyNote 源码在 `build/sn-source/`，只读参考。

## 一、旋转

每次把选中的页顺时针转 90 度。整批算一步撤销。

### 页的数据
`Native::pageJson(Native::page(d,i))`。宽 w、高 h，点 (x,y) 变成 (h−y, x)，宽高对调。
- `layers[].strokes[].points[]` 的 `x`、`y`。压感等其他字段不动。
- `objects[]`：`x`、`y` 是没旋转时的左上角，`rotation`（度，顺时针）绕中心。中心按上面的式子变，宽高不变，左上角由新中心算回来；`rotation` 加 90，收在 −180 到 180。`type` 是 `link` 的只挪中心、不加角度；它的 `region.rects[]`（`x,y,w,h`）按矩形变，宽高对调。
- 收藏、背景颜色、网格、`uuid` 等原样。横线纸转了以后线仍然是横的，不处理。

### PDF 底图（`backgroundType` 为 1）
SpeedyNote 不会转底图，所以做一份转好的 PDF，把这几页指过去：
1. 找底图：`Native::pdfSource(d, pdfSourceId)`。`path` 的文件存在，就用 `path` 和 `pdfPageNumber`；否则用笔记文件夹里的 `bundledFile` 和 `bundledPages[pdfPageNumber]`。都没有：「有一页的 PDF 底图找不到，没有旋转」，什么都不改。
2. 用程序目录里已经载入的 `libmupdf.dll`（1.28.7，`GetModuleHandleW`/`GetProcAddress`）写新 PDF。选中的 PDF 页按顺序放进同一份，每页的 `Rotate` 是原来的（用可继承的查法）加 90。选中的页里有 `/Annots` 的源文件，先 `pdf_bake_document(ctx,src,1,1)`，免得批注丢掉（只改内存，不存回源文件）。同一源文件只打开一次、共用一个 graft map。
   已验证的调用顺序：`fz_new_context_imp(NULL,NULL,64<<20,"1.28.7")`；`if(!setjmp(*fz_push_try(ctx)))if(fz_do_try(ctx)){…}`；`if(fz_do_catch(ctx)){失败}`；`pdf_open_document(ctx,utf8路径)`；`pdf_create_document(ctx)`；`pdf_new_graft_map(ctx,dst)`；`pdf_graft_mapped_page(ctx,map,-1,src,n)`；`pdf_lookup_page_obj(ctx,doc,n)`；`pdf_dict_gets_inheritable(ctx,obj,"Rotate")`；`pdf_to_int`；`pdf_dict_puts_drop(ctx,obj,"Rotate",pdf_new_int(ctx,int64_t))`；`pdf_save_document(ctx,doc,utf8路径,NULL)`；`pdf_drop_graft_map`、`pdf_drop_document`、`fz_drop_context`。try 里改、catch 后还要用的局部变量要 `volatile`，try 里不能有会析构的 C++ 对象，不能从里面 return。
3. 新 PDF 写在笔记文件夹 `source-<uuid>.pdf`（笔记还没有文件夹时写在系统临时文件夹）。`Native::fromPdf` 打开它，`Native::adoptSource(d, 它, "")` 得到新的 `pdfSourceId`，页号是在新 PDF 里的序号。
4. 换完页以后调 `Native::bundleSources(d)`，它会把用到的页收进笔记自己的 `pdfs/`。收好了（`pdfSource(...)->bundled` 而且 `bundledPages` 里有这几页）就删掉第 3 步那份文件；没收好就留着。

### 换页
- `Native::forgetObjects(view)` 先调一次。每页 `removePage(d,i)` 再 `restorePage(d,i,新数据)`，编号不变。
- 整本只有一页时 `removePage` 会拒绝：先在末尾 `restorePage` 一张临时空白页（自己的 uuid），做完再删掉它。
- 中途任何一步失败，把已经换掉的页换回去，提示「没能旋转」。不能少页。
- 换完 `Native::refreshAfterImport(win, view, 当前页号)`，再发一次 `documentModified()`。停在当前页；页面栏的多选和选中要保持（刷新会清掉选中，`pagepanel.h` 里重新选上）。
- 提示「已旋转 N 页 · 按第 2 键撤销」。

### 撤销和重做
- 每次旋转有一个编号（从 1 开始，整个程序递增），记下每一页的编号（uuid）、转之前和转之后的完整数据。`Native::pushStep(view, 编号)` 在 SpeedyNote 的撤销记录里放一步什么也不做的记录。
- 每个 `DocumentViewport` 接它的信号 `pageStructureChangedByUndo(int)`：这次旋转现在是"已转"，而 `Native::topStep(view,true)` 等于它的编号，说明刚撤销，把"转之前"的数据换回去；现在是"没转"，而 `Native::topStep(view,false)` 等于它的编号，说明刚重做，换成"转之后"的。换的时候收藏（`isBookmarked`、`bookmarkLabel`）用页现在的值。找不到的页跳过。换完刷新。
- 转之前、之后用到的 `pdfSourceId` 都调一次 `Native::keepSource`，不然存盘时会被清掉，撤销就没底图了。
- 转之前写的字的撤销记录都不用清：撤销是按顺序的，要先撤掉旋转才轮到它们，那时数据已经完全复原。

## 二、跨笔记粘贴不丢底图（`pagepanel.h` 的粘贴）

- 粘贴成功后，调 `Native::bundleSources(目标 Document)`。不然直到关掉这本笔记之前，底图都还指着原来那本，原来那本被删了就空白。
- 源笔记里，某页的底图 `path` 已经不存在、只有收在 `bundledFile` 里的那份时，SpeedyNote 导入过来会是空白页（它只认原始文件和原页号）。粘贴前先处理：用同一个 MuPDF 写法做一份临时 PDF，页数等于 `pages`，每个收着的页放在它原来的页号上，其余位置随便放一页占位；导入期间把源 `Document` 里这个 `PdfSource` 的 `path` 换成它，导入后立刻换回来；目标那边 `bundleSources` 收好后删掉临时文件，没收好就移进目标笔记的文件夹并改目标那条的 `path`。
- 源笔记就是自己时，`path` 不存在也没关系，不用做这一步。

## 允许改的文件

`turnpages.h`、`pagepanel.h`；写 PDF 的部分可以新建 `pdfwrite.h`；`pendot.cpp` 需要时小改。其他一律不碰，尤其 `native.h`、`motion.h`、`selection.h`、`insertpdf.h`、`library.h`、`QA/`、`design/`、`docs/`、`plugins/`、`Select/`、`*.exe`、`*.cs`、`*.md`。

写法跟现有文件一致：能复用就复用，不加没人用的参数和设置，注释用英文、只写"为什么"。估计 250 行上下。

不要运行 `build.py --install`、`--pack`，不要启动或结束 SpeedyNote，不要联网，不要 `git add`、提交。

## 验证

`python -X utf8 build.py` 编译通过、没有警告。界面测试由 Claude 跑。

## 汇报必答

1. 改了哪些文件；2. 编译命令的真实输出；3. 任务单没写、自己决定的地方；4. 已知风险。
