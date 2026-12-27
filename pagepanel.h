#pragma once
#include "insertpdf.h"
#include "native.h"
#include "motion.h"
#include "turnpages.h"
#include <QGraphicsOpacityEffect>
#include <QPixmapCache>

namespace Pages {
// Paths from design/sidebar/icons, sharing a view box and stroke.
enum Glyph {None,More,Chevron,Bookmark,Marked,Copy,Rotate,Export,Paste,Close};
static QPixmap icon(Glyph glyph,const QColor &ink,int size,qreal dpr){
    const auto key=QString("pd.pages.%1.%2.%3.%4").arg(glyph).arg(ink.name()).arg(size).arg(dpr);
    QPixmap out;
    if(QPixmapCache::find(key,&out))return out;
    static const char *paths[]={
        "",
        R"(<g fill="#000000" stroke="none"><circle cx="5" cy="12" r="1.5"/><circle cx="12" cy="12" r="1.5"/><circle cx="19" cy="12" r="1.5"/></g>)",
        R"(<polyline points="6,9.5 12,15.5 18,9.5"/>)",
        R"(<path d="M6 4.5C6 3.67 6.67 3 7.5 3H16.5C17.33 3 18 3.67 18 4.5V20.5L12 16.5L6 20.5V4.5Z"/>)",
        R"(<path fill="#000000" d="M6 4.5C6 3.67 6.67 3 7.5 3H16.5C17.33 3 18 3.67 18 4.5V20.5L12 16.5L6 20.5V4.5Z"/>)",
        R"(<rect x="8.5" y="8.5" width="11" height="12" rx="1.8"/><path d="M5.5 15.5H5A1.5 1.5 0 0 1 3.5 14V5A1.5 1.5 0 0 1 5 3.5H14A1.5 1.5 0 0 1 15.5 5V5.5"/>)",
        R"(<path d="M19.5 12A7.5 7.5 0 1 1 17.3 6.7M13.5 7.2H17.5V3.2"/>)",
        R"(<path d="M4.5 14.5V18A2 2 0 0 0 6.5 20H17.5A2 2 0 0 0 19.5 18V14.5M12 15V4.5M8 8.5L12 4.5L16 8.5"/>)",
        R"(<path d="M9 5H6.5A1.5 1.5 0 0 0 5 6.5V19A1.5 1.5 0 0 0 6.5 20.5H17.5A1.5 1.5 0 0 0 19 19V6.5A1.5 1.5 0 0 0 17.5 5H15M9 12H15M9 16H13"/><rect x="9" y="3" width="6" height="4" rx="1"/>)",
        R"(<path d="M6 6L18 18M18 6L6 18"/>)"
    };
    auto svg=QByteArray(R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="24" height="24" fill="none" stroke="#000000" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">)")+paths[glyph]+"</svg>";
    out=tintedSvg(svg,ink,{size,size},dpr);
    QPixmapCache::insert(key,out);
    return out;
}

class Button final:public PenButton {
    const Look &c;
    const Glyph glyph;
    const bool primary;
    void paintEvent(QPaintEvent *)override{
        const bool hot=underMouse()&&isEnabled(),down=isDown(),dark=c.dark();
        const bool accent=glyph==Chevron && text()=="收藏";
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.setPen(Qt::NoPen);
        if(primary || hot || down){
            p.setBrush(primary?(hot?QColor(dark?0xdcdfe4:0x303236):c.text):down?QColor(dark?0x22262a:0xd9dce1):c.hover);
            p.drawRoundedRect(rect(),6,6);
        }
        QColor ink=!isEnabled()?QColor(dark?0x666b73:0x9a9ea5):primary?QColor(dark?0x1b1b1b:0xffffff):accent?c.accent:c.text;
        const QColor line=hot||down||!isEnabled()||accent||glyph==Paste?ink:c.quiet;
        auto draw=[&](int x,int y,int size){p.drawPixmap(x,y,Pages::icon(glyph,line,size,devicePixelRatioF()));};
        auto f=font();if(primary||accent)f.setWeight(QFont::DemiBold);
        p.setFont(f);p.setPen(ink);
        if(glyph==Paste){
            draw(8,(height()-16)/2,16);
            p.drawText(rect().adjusted(30,0,-6,0),Qt::TextWordWrap|Qt::AlignVCenter,text());
        }else if(glyph==Chevron){
            p.drawText(rect().adjusted(8,0,-22,0),Qt::AlignVCenter,text());draw(width()-22,11,14);
        }else if(glyph==None)p.drawText(rect(),Qt::AlignCenter,text());
        else{
            const int size=glyph==Close?14:18;
            const bool label=height()==44 && glyph!=Close;
            draw((width()-size)/2,label?4:(height()-size)/2,size);
            if(label)p.drawText(rect().adjusted(0,23,0,0),Qt::AlignCenter,text());
            if(glyph==Close){p.setPen(QColor(dark?0x3a3c40:0xe4e6ea));p.drawLine(0,7,0,height()-8);}
        }
    }
public:
    Button(QWidget *parent,const Look &look,QString id,QString label,Glyph g):PenButton(label,parent),c(look),glyph(g),primary(id=="done"){
        setObjectName((g==Paste||g==Close?"PenDotPageClip.":"PenDotPages.")+id);
        setFocusPolicy(Qt::NoFocus);setAttribute(Qt::WA_Hover);
        QFont f("Microsoft YaHei UI");f.setPixelSize(g==None||g==Chevron?13:12);setFont(f);
        setToolTip(g==Rotate?"旋转 90°":g==Export?"导出…":label);
    }
};

class Menu final:public QMenu {
    const Look c;
    void paintEvent(QPaintEvent *e)override{
        QMenu::paintEvent(e);
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        for(auto *a:actions()){
            const bool current=a->property("current").toBool();
            if(!current && (a->objectName()!="pd.delete" || !a->isEnabled()))continue;
            const auto r=actionGeometry(a);
            p.setPen(Qt::NoPen);
            p.setBrush(activeAction()==a?QColor(c.dark()?0x3f4349:0xe8eaed):QColor(c.dark()?0x2b2c2f:0xffffff));
            p.drawRoundedRect(r,4,4);
            if(current){p.setBrush(c.accent);p.drawEllipse(QPoint(r.left()+10,r.center().y()),3,3);}
            p.setPen(current?c.accent:QColor(c.dark()?0xf2958b:0xb3372b));
            p.drawText(r.adjusted(20,0,0,0),Qt::AlignVCenter,a->text());
        }
    }
    void hideEvent(QHideEvent *e)override{
        // Let Qt release the popup grab immediately. Only the last frame fades out.
        if(motion(80) && parentWidget()->isVisible()){
            auto *frame=new QLabel(parentWidget(),Qt::ToolTip|Qt::FramelessWindowHint|Qt::NoDropShadowWindowHint|Qt::WindowTransparentForInput);
            frame->setAttribute(Qt::WA_ShowWithoutActivating);frame->setAttribute(Qt::WA_TranslucentBackground);
            frame->setPixmap(grab());frame->setGeometry(geometry());frame->show();
            animate(frame,"fade",windowOpacity(),0,80,[frame](qreal t){frame->setWindowOpacity(t);},
                    [frame]{frame->deleteLater();},QEasingCurve::OutQuad);
        }
        QMenu::hideEvent(e);
    }
public:
    Menu(QWidget *win,Look look):QMenu(win),c(look){
        setObjectName("PenDotPagesMenu");setAttribute(Qt::WA_DeleteOnClose);
        setAttribute(Qt::WA_TranslucentBackground);setWindowFlag(Qt::NoDropShadowWindowHint);
        setStyleSheet(Theme::menu(c)+"QMenu{font:14px 'Microsoft YaHei UI';}QMenu::item{padding:9px 26px 9px 20px;}");
        connect(this,&QMenu::aboutToHide,this,&QObject::deleteLater);
    }
};

class Range final:public Shelf::DialogDetail::Dialog {
public:
    QBitArray pages;
    Range(QWidget *win,int n):Dialog(win,"PenDotPageRange","按页码选"),pages(n){
        input({},"例如 3-7, 12");name->setAccessibleName("页码");
        auto *r=row();r->addStretch();
        auto *cancel=button<PenButton>("cancel","取消"),*ok=button<PenButton>("ok","确定");
        cancel->setFocusPolicy(Qt::NoFocus);ok->setFocusPolicy(Qt::NoFocus);
        r->addWidget(cancel);r->addWidget(ok);ok->setProperty("primary",true);ok->setDefault(true);
        connect(cancel,&QPushButton::clicked,this,&QDialog::reject);
        connect(ok,&QPushButton::clicked,this,[this]{
            const auto error=parsePageRange(name->text(),pages);
            if(error.isEmpty()){accept();return;}
            reason->setText(error);reason->show();adjustSize();name->setFocus();
        });
    }
};

struct Clip {
    QPointer<QWidget> source;
    Notebook book;
    QStringList ids;
    bool showing=false;
};

static bool pastePages(QWidget *view,Document *from,const QString &dir,const QStringList &ids,int at){
    auto *to=Native::document(view);
    struct Copy {QString file,hash;QSet<int> needed;};
    QHash<Native::PdfSource*,Copy> copies;
    auto repeated=view->property("pdRepeatedSources").toStringList();
    for(const auto &id:ids){
        const int i=Native::pageIndex(from,id);
        auto *p=i<0?nullptr:Native::page(from,i);
        if(!p)continue;
        const auto page=Native::pageJson(p);
        if(page.value("backgroundType").toInt()!=1)continue;
        const auto key=page.value("pdfSourceId").toString();
        if(from==to){
            if(!key.isEmpty() && !repeated.contains(key))repeated<<key;
            continue;
        }
        auto *s=const_cast<Native::PdfSource*>(Native::pdfSource(from,key));
        if(!s)return false;
        if(QFileInfo(s->path).isFile())continue;
        const int n=page.value("pdfPageNumber").toInt(-1);
        if(n<0 || (s->pages>0 && n>=s->pages) || s->bundledPages.value(n,-1)<0)return false;
        copies[s].needed.insert(n);
    }
    auto discard=[&]{for(const auto &c:std::as_const(copies))if(!c.file.isEmpty())QFile::remove(c.file);};
    for(auto [s,c]:copies.asKeyValueRange()){
        const auto path=bundledFile(s,dir);
        if(path.isEmpty()){discard();return false;}
        int count=s->pages;
        if(count<=0)for(int n:s->bundledPages.keys())count=qMax(count,n+1);
        QList<PdfWrite::Page> pages;
        // The importer keeps original page numbers, even for a sparse mini-PDF.
        for(int i=0;i<count;++i)pages.append({path,s->bundledPages.value(i,0)});
        c.file=newPdf({});
        if(!PdfWrite::write(c.file,pages,false)){discard();return false;}
    }
    auto swapSources=[&]{
        for(auto [s,c]:copies.asKeyValueRange()){
            s->path.swap(c.file);
            // Deduplicating by the original hash can reuse a different, incomplete mini-PDF.
            s->hash.swap(c.hash);
        }
    };
    const auto next=Native::pageId(to,at);
    swapSources();
    const bool ok=Native::importPages(view,from,ids,at);
    swapSources();
    if(!ok){discard();return false;}
    if(from==to)view->setProperty("pdRepeatedSources",repeated);
    bundleSources(view);
    if(copies.isEmpty())return true;
    // The importer can skip deleted UUIDs and assigns new source IDs in the destination.
    QHash<QString,Native::PdfSource*> targets;
    for(int i=at;i<at+ids.size() && Native::pageId(to,i)!=next;++i){
        auto *p=Native::page(to,i);
        if(!p)continue;
        const auto page=Native::pageJson(p);
        auto *s=const_cast<Native::PdfSource*>(Native::pdfSource(to,page.value("pdfSourceId").toString()));
        if(s)targets.insert(s->path,s);
    }
    const auto dest=folder(view);
    for(const auto &c:std::as_const(copies)){
        auto *s=targets.value(c.file);
        if(!s)continue;
        if(std::all_of(c.needed.begin(),c.needed.end(),[s](int n){return bundled(s,n);}))QFile::remove(c.file);
        else if(!dest.isEmpty()){
            const auto local=QDir(dest).filePath(QFileInfo(c.file).fileName());
            if(QFile::rename(c.file,local))s->path=local;
        }
    }
    return true;
}

class PageMarks final:public QWidget {
    Q_OBJECT
    static inline Pages::Clip clip;
    QListView *list;
    QAbstractItemModel *model;
    QItemSelectionModel *selection;
    QWidget *panel,*nativeHeader,*bar,*head,*tools,*strip;
    QFrame *card;
    Pages::Button *more,*filter,*all,*done,*paste,*closeClip;
    QList<Pages::Button*> actions;
    QLabel *count,*empty;
    Look c;
    bool multi=false,favourites=false;
    QPointer<QWidget> view;
    QStringList ids;
    QHash<QString,bool> marks;
    QTimer reader;
    QList<int> checking;
    QPointer<QAction> markAction;
    bool unmark=false;
    int next=0,marked=0,current=-1;
    QPoint hover{-1,-1},start;
    enum Hit {Free,Mark,Menu,Select} hit=Free;
    int pressed=-1;
    bool moved=false,wasSelected=false;
    QHash<int,qreal> fading;
    qreal fill=0;
    int changing=-1;

    int total()const{return model->rowCount();}
    QModelIndex index(int row)const{return model->index(row,0);}
    bool valid()const{return view && view==activePaper(window()) && Native::document(view) && ids.size()==total() && total()>0;}
    QList<int> selected()const{
        QList<int> rows;
        for(const auto &i:selection->selectedIndexes())rows<<i.row();
        std::sort(rows.begin(),rows.end());
        return rows;
    }
    void choose(const QBitArray &pages){
        QItemSelection set;
        for(int i=0;i<pages.size();++i)if(pages.testBit(i)){
            const int first=i;
            while(i+1<pages.size() && pages.testBit(i+1))++i;
            set.select(index(first),index(i));
        }
        selection->select(set,QItemSelectionModel::ClearAndSelect);
    }
    void allPages(){
        QBitArray pages(total());
        if(selection->selectedIndexes().size()!=(favourites?marked:total()))
            for(int i=0;i<total();++i)pages.setBit(i,!list->isRowHidden(i));
        choose(pages);
    }
    void mode(bool on){
        QMetaObject::invokeMethod(bar,"selectModeToggled",Qt::DirectConnection,Q_ARG(bool,on));
    }
    static void syncClip(){
        for(auto *win:noteWindows())if(auto *m=win->findChild<PageMarks*>("PenDotPageMarks"))m->refresh();
    }
    QString pasteText()const{return QString("粘贴 %1 页到第 %2 页后面").arg(clip.ids.size()).arg(current+1);}
    void copyPages(const QList<int> &rows){
        if(!valid() || rows.isEmpty())return;
        clip={view,Notebook::read(folder(view)),{},true};
        for(int i:rows)clip.ids<<ids[i];
        if(multi)mode(false);
        syncClip();
        toast(window(),QString("已复制 %1 页 · 到任何一本笔记里粘贴").arg(rows.size()),2300);
    }
    void insert(int at){
        if(!valid() || at<1 || at>total() || clip.ids.isEmpty())return;
        auto *source=clip.source.data();
        if(!source || !PaperTab(source).bar)source=findPaper(clip.book);
        Native::Closed closed;
        if(!source && clip.book.matchesBundle(Notebook::read(clip.book.path)))closed=Native::load(clip.book.path);
        auto *doc=source?Native::document(source):closed.get();
        const int before=total();
        const QPersistentModelIndex first=index(0);
        clip.showing=false;
        if(!doc || !pastePages(view,doc,source?folder(source):clip.book.path,clip.ids,at)){
            clip={};toast(window(),"原来的页找不到了，没有粘贴",2300);
        }else{
            view->setProperty("pdImported",true);
            // The active viewport normally refreshes the panel synchronously via pageStructureChangedByUndo.
            if(first.isValid())Native::refreshAfterImport(window(),view,at);
            toast(window(),QString("已粘贴 %1 页 · 按第 2 键撤销").arg(total()-before),2300);
        }
        syncClip();
    }
    void turnSelected(){
        if(!valid())return;
        const auto rows=selected();
        if(rows.isEmpty())return;
        turnPages(view,rows);
        if(!multi)mode(true);
        QBitArray pages(total());
        for(int i:rows)pages.setBit(i);
        choose(pages);
    }
    void removePages(const QList<int> &rows){
        if(!valid() || rows.isEmpty())return;
        const int before=total();
        if(rows.size()>=before){toast(window(),"至少要留一页",1800);return;}
        QMetaObject::invokeMethod(panel,"deleteSelectedRequested",Qt::DirectConnection,Q_ARG(QList<int>,rows));
        if(view && total()<before){
            view->setProperty("pdImported",true);
            toast(window(),QString("已删除 %1 页 · 按第 2 键撤销").arg(before-total()),2300);
        }
    }
    void openDialog(QDialog *d){
        d->setAttribute(Qt::WA_DeleteOnClose);
        connect(view,&QObject::destroyed,d,&QDialog::reject);
        connect(model,&QAbstractItemModel::modelAboutToBeReset,d,&QDialog::reject);
        d->open();
    }
    void range(){
        auto *d=new Pages::Range(window(),total());
        connect(d,&QDialog::accepted,this,[this,d]{
            if(!valid() || !multi)return;
            // Explicit page numbers refer to the book, never act on an invisible selection.
            if(favourites)for(int i=0;i<total();++i)if(d->pages.testBit(i)&&list->isRowHidden(i)){filterBy(false);break;}
            choose(d->pages);
        });
        openDialog(d);
    }
    void exportPages(const QList<int> &rows){
        using namespace Shelf::LibraryFiles;
        if(!valid() || rows.isEmpty())return;
        QBitArray bits(total());for(int i:rows)bits.setBit(i);
        const auto pages=pageRanges(bits);
        const PaperTab tab(view);
        auto title=tab.bar?tabTitle(tab.bar,tab.index):QString("笔记");
        title.remove(QRegularExpression(R"(\.(snb|pdf)$)",QRegularExpression::CaseInsensitiveOption));
        title.removeIf(bad);
        const auto suffix=pages.size()>40?QString(" %1页").arg(rows.size()):" 第"+pages+"页";
        auto *d=new QFileDialog(window(),"导出 PDF",pdfDirectory(),"PDF (*.pdf)");
        d->setAcceptMode(QFileDialog::AcceptSave);d->setDefaultSuffix("pdf");
        d->selectFile(sanitise(title.left(150))+suffix+".pdf");
        connect(d,&QDialog::accepted,this,[this,d,pages]{
            const auto path=d->selectedFiles().value(0);
            if(path.isEmpty() || !valid())return;
            pdfDirectory(path);
            const auto tmp=QFileInfo(path).dir().filePath(uuid()+".pdf");
            QApplication::setOverrideCursor(Qt::WaitCursor);
            const auto result=Native::exportPdf(Native::document(view),{tmp,pages});
            const bool ok=result.ok && result.bytes>0 && MoveFileExW(native(tmp).c_str(),native(path).c_str(),
                                                                       MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
            if(!ok)QFile::remove(tmp);
            QApplication::restoreOverrideCursor();
            toast(window(),ok?QString("已导出 %1 页").arg(result.pages):"没能导出，请换个位置或名字",2200);
        });
        openDialog(d);
    }

    bool markedAt(int row)const{return marks.value(ids.value(row));}
    void remember(int row,bool on){
        marked+=int(on)-int(markedAt(row));
        marks.insert(ids[row],on);
        if(favourites && list->isRowHidden(row)==on)list->setRowHidden(row,!on);
    }
    void filterBy(bool on){
        favourites=on;list->setProperty("pdFavourites",on);
        for(int i=0;i<total();++i)list->setRowHidden(i,on && !markedAt(i));
        if(!multi)list->setDragDropMode(on?QListView::NoDragDrop:QListView::InternalMove);
        list->doItemsLayout();measure.start();reader.start();
        refresh();
    }
    Q_SLOT void reset(){
        hit=Free;changing=-1;fading.clear();reader.stop();
        auto *v=activePaper(window());
        const bool changed=!view || view!=v;
        view=v;
        checking.clear();markAction=nullptr;
        const auto previous=std::move(marks);
        marks.clear();
        ids.clear();marked=next=0;
        current=PageState(window()).current;
        if(auto *doc=view?Native::document(view):nullptr){
            for(int i=0;i<total();++i){
                const auto id=Native::pageId(doc,i);
                ids<<id;
                // Drop deleted UUIDs: undo can restore an earlier snapshot under the same ID.
                if(!changed && previous.contains(id))marks.insert(id,previous.value(id));
                else if(Native::isPageLoaded(doc,i))marks.insert(id,Native::hasBookmark(doc,i));
                if(marks.value(id))++marked;
            }
        }
        filterBy(!changed && favourites);
    }
    void scan(){
        if(!valid() || !list->isVisible())return;
        auto *doc=Native::document(view);
        QElapsedTimer clock;clock.start();
        // Resolve the menu first so an unread bookmark never reverses a batch action.
        while(markAction && !checking.isEmpty() && clock.elapsed()<8){
            const int i=checking.takeLast();
            if(!marks.contains(ids[i]) || !Native::isPageLoaded(doc,i))remember(i,Native::hasBookmark(doc,i));
            unmark=unmark && markedAt(i);
            if(checking.isEmpty()){
                markAction->setText(unmark?"取消收藏":"收藏");
                markAction->setEnabled(true);
            }
        }
        // Ordinary browsing only needs the thumbnails on screen. Filtering needs the whole book.
        if(!favourites)for(int i:visible.keys()){
            if(i>=total() || marks.contains(ids[i]))continue;
            if(clock.elapsed()>=8){reader.start();break;}
            remember(i,Native::hasBookmark(doc,i));
        }
        while(favourites && next<total() && clock.elapsed()<8){
            const int i=next++;
            if(!marks.contains(ids[i]))remember(i,Native::hasBookmark(doc,i));
        }
        if((favourites && next<total()) || (markAction&&!checking.isEmpty()))reader.start();
        if(favourites)refresh();else update();
    }
    void bookmark(const QList<int> &rows,bool on){
        if(!valid() || rows.isEmpty())return;
        auto *doc=Native::document(view);
        for(int i:rows){
            if(markedAt(i)==on)continue;
            Native::setBookmark(doc,i,on);
            remember(i,on);
        }
        QMetaObject::invokeMethod(view,"documentModified",Qt::DirectConnection);
        if(favourites && !on)selection->clearSelection();
        if(rows.size()==1 && !multi){
            changing=rows.first();
            animate(this,"bookmark",on?0:1,on?1:0,on?120:100,[this](qreal t){fill=t;update();},
                    [this]{changing=-1;update();},on?QEasingCurve::OutCubic:QEasingCurve::OutQuad);
        }
        refresh();
    }
    void menu(Pages::Button *anchor,int row=-1){
        if(!valid())return;
        auto *m=new Pages::Menu(window(),c);
        auto add=[&](QString id,QString label,auto run,bool enabled=true){
            auto *a=m->addAction(label);a->setObjectName("pd."+id);a->setEnabled(enabled);
            connect(a,&QAction::triggered,this,[this,run]{if(valid())run();});
            return a;
        };
        if(anchor==more){
            add("select","选择页面",[this]{mode(true);});
            if(!clip.ids.isEmpty()){m->addSeparator();add("paste",pasteText(),[this]{insert(current+1);});}
        }else if(anchor==filter){
            auto *a=add("everything","全部页面",[this]{filterBy(false);});
            auto *b=add("favourites","只看收藏",[this]{filterBy(true);});
            (favourites?b:a)->setProperty("current",true);   // checkable would indent the other one
        }else{
            const auto rows=multi?selected():QList<int>{row};
            markAction=add("mark","收藏",[this,rows]{bookmark(rows,!unmark);},false);
            checking=rows;unmark=true;
            if(!rows.isEmpty())scan();
            if(multi)add("range","按页码选…",[this]{range();});
            else{
                add("copy","复制",[this,rows]{copyPages(rows);});
                if(!clip.ids.isEmpty())add("paste",QString("粘贴 %1 页到后面").arg(clip.ids.size()),[this,row]{insert(row+1);});
                add("turn","旋转 90°",[this,rows]{turnPages(view,rows);});
                add("export","导出…",[this,rows]{exportPages(rows);});
            }
            m->addSeparator();
            add("delete","删除",[this,rows]{removePages(rows);},!rows.isEmpty());
        }
        connect(model,&QAbstractItemModel::modelAboutToBeReset,m,&QMenu::close);
        if(anchor){
            anchor->setDown(true);
            connect(m,&QMenu::aboutToHide,anchor,[anchor]{anchor->setDown(false);});
        }
        m->popup(anchor?anchor->mapToGlobal(QPoint(0,anchor->height())):mapToGlobal(moreRect(row).bottomLeft()));
        appear(m,120,4);
    }

    void fold(QWidget *row,int height){
        if(row->property("target").toInt()==height)return;
        row->setProperty("target",height);
        auto *effect=static_cast<QGraphicsOpacityEffect*>(row->graphicsEffect());
        if(height){
            (row==tools?strip:tools)->hide();
            row->show();
        }
        row->setEnabled(height>0);
        animate(row,"opacity",effect->opacity(),height?1:0,height?160:80,[effect](qreal t){effect->setOpacity(t);});
        animate(row,"height",row->height(),height,height?160:130,[this,row](qreal t){
            row->setFixedHeight(qRound(t));head->setFixedHeight(44+qMax(tools->height(),strip->height()));
        },[row,height]{if(!height)row->hide();});
    }
    void refresh(){
        const int w=head->width(),pad=w<176?4:6;
        const bool compact=w<176;
        more->setVisible(!multi);filter->setVisible(!multi);
        filter->setText(favourites?"收藏":"全部页面");filter->setToolTip(filter->text());
        more->setGeometry(6,4,36,36);filter->setGeometry(46,4,favourites?62:86,36);
        all->setVisible(multi);count->setVisible(multi);done->setVisible(multi);
        if(multi){
            const int n=selection->selectedIndexes().size();
            const bool full=n>0 && n==(favourites?marked:total());
            all->setText(full?"全不选":"全选");all->setToolTip(all->text());
            all->setGeometry(pad,4,full?(compact?46:52):44,36);
            const int end=compact?40:46;
            done->setGeometry(w-pad-end,4,end,36);
            count->setGeometry(all->x()+all->width(),4,done->x()-all->x()-all->width(),36);
            count->setText(QString("已选 %1 页").arg(n));
            QFont f("Microsoft YaHei UI");f.setPixelSize(12);
            const int need=QFontMetrics(f).horizontalAdvance(count->text());
            if(need>count->width())f.setStretch(qBound(1,count->width()*100/need,100));
            count->setFont(f);
            tools->setGeometry(0,44,w,tools->height());
            for(int i=0;i<4;++i){
                const int x=6+i*(w-10)/4;
                actions[i]->setGeometry(x,4,4+(i+1)*(w-10)/4-x,compact?36:44);
                actions[i]->setEnabled(n || i==3);
            }
        }
        fold(tools,multi?(compact?44:52):0);
        const bool offer=!multi && clip.showing && current>=0 && total()>0;
        int h=0;
        if(offer){
            paste->setText(pasteText());paste->setToolTip(paste->text());
            const int pw=w-16-2-32;
            h=qMax(36,paste->fontMetrics().boundingRect(0,0,qMax(1,pw-36),1000,Qt::TextWordWrap,paste->text()).height()+12);
            strip->setGeometry(0,44,w,strip->height());
            card->setGeometry(8,6,w-16,h+2);
            paste->setGeometry(1,1,pw,h);closeClip->setGeometry(pw+1,1,32,h);
        }
        fold(strip,offer?h+14:0);
        empty->setVisible(favourites && !marked && next>=total());
        update();
    }
    void theme(){
        const bool dark=list->styleSheet().contains("#2a2e32",Qt::CaseInsensitive);
        c=dark?Look{0x2a2e32,0x363b40,0xb4b8be,0xececec,0x4d4d4d,0x8ab4f8}
              :Look{0xf5f5f5,0xe6e8eb,0x43484f,0x1b1b1b,0xc9ccd1,0x1a73e8};
        head->setStyleSheet(QString("#PenDotPages{background:%1;border-bottom:1px solid %2;}").arg(c.bar.name(),dark?"#3e4349":"#d9dce1"));
        card->setStyleSheet(QString("QFrame{background:%1;border:1px solid %2;border-radius:6px;}").arg(dark?"#363b40":"white",c.line.name()));
        auto sub=QString("color:%1;background:transparent;").arg(dark?"#a4a9b0":"#5a6068");
        count->setStyleSheet(sub);empty->setStyleSheet(sub+"font:13px 'Microsoft YaHei UI';");
        head->update();update();
    }
    void controls(QVBoxLayout *layout){
        nativeHeader=layout->itemAt(0)->widget();nativeHeader->hide();nativeHeader->setFixedSize(0,0);
        head=new QFrame(panel);head->setObjectName("PenDotPages");head->setFixedHeight(44);
        layout->insertWidget(0,head);
        tools=new QWidget(head);strip=new QWidget(head);strip->setObjectName("PenDotPageClip");
        for(auto *r:{tools,strip}){
            auto *effect=new QGraphicsOpacityEffect(r);effect->setOpacity(0);r->setGraphicsEffect(effect);
            r->setFixedHeight(0);r->hide();
        }
        card=new QFrame(strip);
        auto button=[&](QWidget *p,QString id,QString text,Pages::Glyph glyph,auto click){
            auto *b=new Pages::Button(p,c,id,text,glyph);
            connect(b,&QPushButton::clicked,this,click);return b;
        };
        more=button(head,"more","更多",Pages::More,[this]{menu(more);});
        filter=button(head,"filter","全部页面",Pages::Chevron,[this]{menu(filter);});
        all=button(head,"all","全选",Pages::None,[this]{allPages();});
        count=new QLabel(head);count->setObjectName("PenDotPages.count");count->setAlignment(Qt::AlignCenter);
        done=button(head,"done","完成",Pages::None,[this]{mode(false);});
        actions<<button(tools,"copy","复制",Pages::Copy,[this]{copyPages(selected());})
               <<button(tools,"turn","旋转",Pages::Rotate,[this]{turnSelected();})
               <<button(tools,"export","导出",Pages::Export,[this]{exportPages(selected());})
               <<button(tools,"other","更多",Pages::More,[this]{menu(actions.last());});
        paste=button(card,"paste","粘贴",Pages::Paste,[this]{insert(current+1);});
        closeClip=button(card,"close","关闭",Pages::Close,[]{clip.showing=false;syncClip();});
        empty=new QLabel("点缩略图右上角的书签就能收藏",this);
        empty->setObjectName("PenDotPages.empty");empty->setAlignment(Qt::AlignCenter);empty->setWordWrap(true);
        head->installEventFilter(this);
        theme();refresh();head->show();
    }

    QHash<int,QRect> visible;
    QTimer measure;
    QRect paper(int row)const{
        if(row<0 || row>=total() || list->isRowHidden(row))return {};
        const auto i=index(row);
        const auto cell=list->visualRect(i);
        const auto size=list->sizeHintForIndex(i)-QSize(16,48);
        return {{cell.left()+(cell.width()-size.width())/2,cell.top()+8},size};
    }
    static QRect markBox(QRect r){return r.isEmpty()?QRect():QRect(r.right()-35,r.top(),36,36);}
    static QRect menuBox(QRect r){return r.isEmpty()?QRect():QRect(r.right()-31,r.bottom()-2,36,36);}
    void position(){
        setGeometry(parentWidget()->rect());empty->setGeometry(rect().adjusted(20,0,-20,0));
        // Probe both columns at less than the minimum cell height, independent of document length.
        QHash<int,QRect> cells;
        for(int x:{width()/4,3*width()/4})for(int y=0;y<height()+32;y+=32){
            const int i=list->indexAt({x,qMin(y,height()-1)}).row();
            if(i>=0 && !cells.contains(i))cells.insert(i,paper(i));
        }
        if(visible!=cells){visible=cells;update();if(!favourites)reader.start();}
    }
    void paintEvent(QPaintEvent *)override{
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.setRenderHint(QPainter::SmoothPixmapTransform);
        const auto dpr=devicePixelRatioF();
        for(auto it=visible.cbegin();it!=visible.cend();++it){
            const auto r=it.value();const int i=it.key();
            p.setOpacity(1);p.setPen(Qt::NoPen);
            if(multi){
                const auto opacity=fading.value(i,selection->isSelected(index(i))?1:0);
                if(!opacity)continue;
                p.setOpacity(opacity);
                auto blue=c.accent;blue.setAlphaF(c.dark()?.12:.08);p.setBrush(blue);
                if(current!=i)p.setPen(QPen(c.accent,2));
                p.drawRoundedRect(QRectF(r).adjusted(1,1,-1,-1),4,4);
                continue;
            }
            const QRect b(r.right()-27,r.top()+4,24,24);
            const bool hot=markBox(r).contains(hover),on=markedAt(i);
            p.setBrush(QColor(255,255,255,hot?255:on?230:209));p.setPen(QColor(0,0,0,hot?61:on?41:31));
            p.drawRoundedRect(QRectF(b).adjusted(.5,.5,-.5,-.5),5,5);
            const qreal alpha=changing==i?fill:on?1:0;
            auto draw=[&](Pages::Glyph g,QColor ink,qreal opacity,qreal scale){
                p.save();p.setOpacity(opacity);p.translate(b.x()+12,b.y()+12);p.scale(scale,scale);
                p.drawPixmap(QPointF(-7.5,-7.5),Pages::icon(g,ink,15,dpr));p.restore();
            };
            if(alpha<1)draw(Pages::Bookmark,hot?0x1b1b1b:0x5a6068,(1-alpha)*(hot?1:.78),1);
            if(alpha>0)draw(Pages::Marked,0x1b1b1b,alpha,on?.9+.1*alpha:1);
            const auto box=menuBox(r);
            const bool over=box.contains(hover);
            if(over){p.setPen(Qt::NoPen);p.setBrush(c.hover);p.drawRoundedRect(box.adjusted(5,5,-5,-5),6,6);}
            p.drawPixmap(box.x()+11,box.y()+11,Pages::icon(Pages::Chevron,over?c.text:c.quiet,14,dpr));
        }
    }
    bool pointer(QMouseEvent *e){
        const auto t=e->type();const auto pos=e->position().toPoint();
        const bool touch=e->source()!=Qt::MouseEventNotSynthesized;
        if(t==QEvent::MouseMove){
            if(!multi && hover!=pos){hover=pos;update();}
            if(hit==Free)return false;
            if((pos-start).manhattanLength()>(touch?15:QApplication::startDragDistance()) && !moved){
                moved=true;
                if(hit==Select && !touch && wasSelected && (e->buttons()&Qt::LeftButton))
                    QMetaObject::invokeMethod(panel,"startSelectionDrag",Qt::DirectConnection);
            }
            return hit!=Select || !touch;
        }
        if(e->button()!=Qt::LeftButton)return false;
        const auto i=list->indexAt(pos);
        if(t!=QEvent::MouseButtonRelease){
            hit=Free;
            if(!i.isValid() || !valid())return false;
            start=pos;pressed=i.row();moved=false;wasSelected=selection->isSelected(i);
            if(multi)hit=Select;
            else if(markRect(pressed).contains(pos))hit=Mark;
            else if(moreRect(pressed).contains(pos))hit=Menu;
            return hit!=Free && (hit!=Select || !touch);
        }
        const auto action=hit;hit=Free;
        if(action==Free)return false;
        if(!moved && pressed==i.row() && valid()){
            if(action==Mark && markRect(pressed).contains(pos)){
                if(!marks.contains(ids[pressed]))remember(pressed,Native::hasBookmark(Native::document(view),pressed));
                bookmark({pressed},!markedAt(pressed));
            }else if(action==Menu && moreRect(pressed).contains(pos))menu(nullptr,pressed);
            else if(action==Select && multi){
                // A pen release on the native badge already toggles it. Leave scrolling and long presses to the host.
                if(touch)QTimer::singleShot(0,this,[this,idx=QPersistentModelIndex(i),before=wasSelected]{
                    if(multi && idx.isValid() && selection->isSelected(idx)==before)
                        selection->select(idx,QItemSelectionModel::Toggle);
                });
                else selection->select(i,QItemSelectionModel::Toggle);
            }
        }
        return action!=Select || !touch;
    }
    bool eventFilter(QObject *o,QEvent *e)override{
        const auto t=e->type();
        if(o==parentWidget()){
            if(t==QEvent::Resize || t==QEvent::Show || t==QEvent::Paint)measure.start();
            if(t==QEvent::Leave){hover={-1,-1};update();}
            if(t==QEvent::MouseButtonPress || t==QEvent::MouseButtonDblClick || t==QEvent::MouseButtonRelease || t==QEvent::MouseMove)
                return pointer(static_cast<QMouseEvent*>(e));
        }else if(o==head && t==QEvent::Resize){
            auto *resize=static_cast<QResizeEvent*>(e);
            if(resize->size().width()!=resize->oldSize().width())refresh();
        }else if(o==list){
            if(t==QEvent::StyleChange)theme();
            if(t==QEvent::Show){
                if(total() && !valid())QTimer::singleShot(0,this,&PageMarks::reset);
                measure.start();reader.start();
            }
        }
        if(multi && (t==QEvent::ShortcutOverride || t==QEvent::KeyPress) &&
                 static_cast<QKeyEvent*>(e)->key()==Qt::Key_Escape && window()==QApplication::activeWindow() &&
                 !QApplication::activeModalWidget() && !QApplication::activePopupWidget() && !editable()){
            if(auto *search=part(window(),"PdfSearchBar");search && search->isVisible())return false;
            if(t==QEvent::KeyPress)mode(false);
            e->accept();return true;
        }
        return false;
    }
private slots:
    void selecting(bool on){
        nativeHeader->hide();multi=on;hit=Free;fading.clear();
        if(!multi && favourites)list->setDragDropMode(QListView::NoDragDrop);
        refresh();
    }
    void dragging(){moved=true;}
    void saved(Document *doc){
        if(clip.source && Native::document(clip.source)==doc)clip.book=Notebook::recent();
    }
private:
    explicit PageMarks(QListView *v,QWidget *toggle,QVBoxLayout *layout):
        QWidget(v->viewport()),list(v),model(v->model()),selection(v->selectionModel()),panel(v->parentWidget()),bar(toggle){
        setObjectName("PenDotPageMarks");setAttribute(Qt::WA_TransparentForMouseEvents);
        controls(layout);
        measure.setSingleShot(true);reader.setSingleShot(true);
        connect(&measure,&QTimer::timeout,this,&PageMarks::position);
        connect(&reader,&QTimer::timeout,this,&PageMarks::scan);
        connect(list->verticalScrollBar(),&QScrollBar::valueChanged,this,[this]{measure.start();});
        connect(panel,SIGNAL(selectModeChanged(bool)),this,SLOT(selecting(bool)));
        connect(panel,SIGNAL(pageDropped(int,int)),this,SLOT(reset()));
        connect(list,SIGNAL(selectionDragRequested()),this,SLOT(dragging()));
        for(auto *o:window()->children())if(o->inherits("DocumentManager"))
            connect(o,SIGNAL(documentSaved(Document*)),this,SLOT(saved(Document*)));
        connect(model,&QAbstractItemModel::modelReset,this,&PageMarks::reset,Qt::QueuedConnection);
        connect(model,&QAbstractItemModel::dataChanged,this,[this](QModelIndex a,QModelIndex,const QList<int> &roles){
            if(roles.contains(Qt::UserRole+3) && a.data(Qt::UserRole+3).toBool()){current=a.row();refresh();}
        });
        connect(selection,&QItemSelectionModel::selectionChanged,this,[this](const QItemSelection &added,const QItemSelection &removed){
            if(!multi)return;
            refresh();
            animate(this,"selection",0,1,100,[this,added,removed](qreal t){
                fading.clear();
                for(auto i:visible.keys()){
                    if(added.contains(index(i)))fading[i]=t;
                    if(removed.contains(index(i)))fading[i]=1-t;
                }
                update();
            },[this]{fading.clear();update();},QEasingCurve::OutQuad);
        });
        for(auto *w:{window(),static_cast<QWidget*>(list),parentWidget()})w->installEventFilter(this);
        QTimer::singleShot(0,this,&PageMarks::reset);measure.start();show();
    }
public:
    Q_INVOKABLE QRect markRect(int row){return multi?QRect():markBox(paper(row));}
    Q_INVOKABLE QRect moreRect(int row){return multi?QRect():menuBox(paper(row));}
    static void install(QWidget *win){
        if(!Native::ready())return;
        auto *v=pageList(win);
        auto *toggle=part(win,"PagePanelActionBar");
        auto *layout=v?qobject_cast<QVBoxLayout*>(v->parentWidget()->layout()):nullptr;
        if(layout && toggle && layout->count()>=2 && v->model() && v->selectionModel())new PageMarks(v,toggle,layout);
    }
};
} // namespace Pages
#include "pagepanel.moc"
