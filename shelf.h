#pragma once
#include "transfer.h"
#include "shelficons.h"
#include "shelfdialogs.h"
#include "shelfview.h"
#include <QCollator>
#include <QDesktopServices>
#include <QMainWindow>
#include <QProcess>
#include <QThreadPool>
#include <QScrollBar>
#include <QTreeWidget>
#include <atomic>
#include <optional>

namespace Shelf {
namespace Files=LibraryFiles;

class Button final:public QAbstractButton {
    void nextCheckState()override{}
    void paintEvent(QPaintEvent *)override{
        const auto c=Colors::current();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool over=isEnabled()&&(underMouse()||isDown());
        const bool active=isChecked(),focus=hasFocus()&&window()->testAttribute(Qt::WA_KeyboardFocusChange);
        QColor bg=active?c.card:over?c.hover:type==Normal?c.card:QColor(Qt::transparent);
        QColor fg=type==Danger?c.warn:type==Quiet?c.sub:c.text;
        if(type==Primary){bg=over?c.primary.lighter(120):c.primary;fg=c.primaryText;}
        if(!isEnabled())p.setOpacity(.45);
        p.setPen(QPen(focus||target?c.accent:type==Normal||type==Danger?c.line:QColor(Qt::transparent),1));
        p.setBrush(bg);p.drawRoundedRect(QRectF(rect()).adjusted(.5,.5,-.5,-.5),type==Segment?4:6,type==Segment?4:6);
        QFont f("Microsoft YaHei UI");f.setPixelSize(pixels);
        f.setWeight(active||type==Crumb?QFont::DemiBold:QFont::Normal);p.setFont(f);
        const bool label=!compact&&!text().isEmpty();
        int x=0;
        if(!symbol.isEmpty()){
            const int size=type==Nav||type==Segment?18:16;
            x=label?12:(width()-size)/2;
            auto color=type==Nav?(active?c.accent:c.sub):type==Segment&&!active?c.sub:fg;
            p.drawPixmap(x,(height()-size)/2,glyph(symbol,color,size,devicePixelRatioF()));
            x+=size+(type==Nav?12:8);
        }
        if(!label)return;
        int right=type==Crumb?0:8;
        if(symbol=="sort"){
            right=30;
            p.drawPixmap(width()-25,(height()-14)/2,glyph("down",fg,14,devicePixelRatioF()));
        }
        const auto r=rect().adjusted(x,0,-right,0);
        p.setPen(fg);
        p.drawText(r,Qt::AlignVCenter|(symbol.isEmpty()?Qt::AlignHCenter:Qt::AlignLeft),
                   p.fontMetrics().elidedText(text(),symbol=="root"?Qt::ElideMiddle:Qt::ElideRight,r.width()));
    }
public:
    enum Type {Normal,Primary,Quiet,Nav,Crumb,Segment,Danger};
    Type type;
    QString symbol;
    bool compact=false,target=false;
    int pixels=13;
    Button(QWidget *parent,QString id,QString label,QString image,Type t)
        :QAbstractButton(parent),type(t),symbol(image){
        setObjectName("PenDotShelf."+id);
        setText(label);setAccessibleName(label);
        setCheckable(t==Nav||t==Segment);
        if(t==Nav)pixels=14;
        if(t==Crumb)pixels=16;
        setCursor(Qt::PointingHandCursor);setFocusPolicy(Qt::StrongFocus);setAttribute(Qt::WA_Hover);
    }
    void place(int x,int y,int w,bool small=false){
        compact=small;
        setToolTip(compact?accessibleName():QString());
        setGeometry(x,y,w,36);
        show();
    }
};

struct Place {
    QString section="all",folder;
    bool operator==(const Place &)const=default;
};
struct Scan {
    Shelved books;
    QList<Note> outside;
    QList<Trashed> trash;
    QHash<QString,QDateTime> recent;
    QHash<QString,QString> folderIds;
    std::optional<Library> library;
    bool missing=false;
};

class Panel final:public QWidget {
    Q_OBJECT
    QWidget *launcher;
    QPointer<QAbstractItemModel> timeline;
    QPointer<QPushButton> nativeBack;
    QTreeWidget *tree;
    QHash<QString,QTreeWidgetItem*> nodes;
    QHash<QString,Button*> buttons;
    QList<Button*> crumbs;
    Canvas *canvas;
    QLineEdit *search;
    QLabel *emptyText,*message;
    QWidget *bar;
    QPushButton *undoButton;
    QFrame *dropMark;
    QTimer toastTimer,scanTimer,expandTimer,treeEdge;
    QPoint dragPoint;
    QList<Item> dragItems;
    QPointer<QMenu> popup;
    std::function<void()> undo;
    QThreadPool worker;
    std::atomic<quint64> generation=0;
    QString root,notice,summary,hoverFolder,packageDest;
    bool configured=false,busy=false,multi=false,list=false,descending=true,ready=false,pendingClose=false;
    int sortIndex=0,historyIndex=0;
    const QStringList sorts={"修改时间","打开时间","名字","页数"};
    const QStringList sections={"all","recent","starred","pdf","outside","trash"};
    const QStringList titles={"书架","最近打开","收藏","PDF","书库外","回收站"};
    QList<Place> history={Place{}};
    Scan data;
    QHash<QString,int> colours,counts,chosenColours;
    QCollator collator{QLocale(QLocale::Chinese,QLocale::China)};
    Place here()const{return history.at(historyIndex);}
    QString folder()const{return here().folder;}
    QString absolute(const QString &dir)const{return dir.isEmpty()?root:Files::join(root,dir);}
    QString relative(const QString &path)const{return Files::same(path,root)?QString():QDir(root).relativeFilePath(path);}
    static QString above(const QString &dir){return dir.contains('/')?dir.section('/',0,-2):QString();}
    static QString canonical(const QString &path){
        const auto real=QFileInfo(path).canonicalFilePath();
        return real.isEmpty()?path:real;
    }
    bool searching()const{return !search->text().trimmed().isEmpty();}
    bool home()const{return here()==Place{}&&!searching();}
    bool trash()const{return here().section=="trash"&&!searching();}
    int side()const{return width()<960?64:232;}
    Button *button(const QString &key)const{return buttons.value(key);}
    Button *add(QString name,QString text,QString image,Button::Type type,auto fn){
        auto *b=new Button(this,name,text,image,type);
        buttons.insert(name,b);connect(b,&QAbstractButton::clicked,this,fn);return b;
    }
    bool hasNotes()const{
        for(auto *w:noteWindows())if(!papersIn(w).isEmpty())return true;
        return false;
    }
    void go(Place place){
        if(here()!=place){
            history.resize(historyIndex+1);
            history<<place;++historyIndex;
        }
        visit();
    }
    void step(int delta){
        if(historyIndex+delta<0||historyIndex+delta>=history.size())return;
        historyIndex+=delta;visit();
    }
    void visit(){
        const QSignalBlocker block(search);
        search->clear();canvas->setFocus();setMulti(false);refresh(true);
    }
    void setMulti(bool on){
        if(multi!=on){multi=on;canvas->setMulti(on);}
        arrange();
    }
    void back(){
        if(!busy&&hasNotes())QMetaObject::invokeMethod(launcher,"returnToMainWindowRequested",Qt::DirectConnection);
    }
    void toast(QString text,std::function<void()> rollback={},bool persistent=false){
        undo=std::move(rollback);toastTimer.stop();
        message->setText(text);message->setAccessibleName(text);
        undoButton->setVisible(bool(undo));
        positionToast();bar->show();bar->raise();
        if(!persistent)toastTimer.start(undo?6000:2500);
    }
    void positionToast(){
        const int space=undo?66:0;
        int w=qMin(width()-24,message->fontMetrics().horizontalAdvance(message->text())+space+36);
        int h=qMax(44,message->heightForWidth(qMax(1,w-space-32))+20);
        bar->setGeometry((width()-w)/2,height()-h-20,w,h);
        message->setGeometry(16,5,w-space-32,h-10);undoButton->setGeometry(w-72,(h-36)/2,64,36);
    }
    void clearToast(){toastTimer.stop();bar->hide();undo={};}
    void chooseRoot(){
        const auto dir=QFileDialog::getExistingDirectory(this,"换一个文件夹",root);
        if(dir.isEmpty())return;
        if(!qEnvironmentVariableIsSet("SN_PENDOT_LIBRARY"))
            remember("root",dir);
        loadRoot();
    }
    void loadRoot(){
        const auto env=qEnvironmentVariable("SN_PENDOT_LIBRARY");
        const auto saved=QSettings(preferencesPath(),QSettings::IniFormat).value("shelf/root").toString();
        configured=env.isEmpty()&&!saved.isEmpty();
        const QString base=QDir("D:/").exists()?"D:/":QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
        root=Files::absolute(!env.isEmpty()?env:configured?saved:Files::join(base,"SpeedyNotes"));
        button("root")->setText(QDir::toNativeSeparators(root));
        button("root")->setAccessibleName("书库路径 "+QDir::toNativeSeparators(root));
        history={Place{}};historyIndex=0;ready=false;notice.clear();clearToast();
        data={};tree->clear();nodes.clear();visit();reload();
    }
    static void remember(QString key,QVariant value){
        QSettings(preferencesPath(),QSettings::IniFormat).setValue("shelf/"+key,value);
    }
    void useNative(bool on){
        if(busy)return;
        remember("native",on);
        if(nativeBack)nativeBack->setVisible(on);
        if(on){hide();if(nativeBack)nativeBack->setFocus();}
        else{setGeometry(parentWidget()->rect());show();raise();canvas->setFocus();}
    }
    void setTheme(){
        const auto c=Colors::current();
        const auto font="font:13px 'Microsoft YaHei UI';";
        search->setStyleSheet(QString("QLineEdit{%1 background:%2;border:1px solid %3;border-radius:6px;"
            "color:%4;padding:0 10px;selection-background-color:%5;selection-color:%2;}"
            "QLineEdit:focus{border-color:%5;}").arg(font,c.card.name(),c.line.name(),c.text.name(),c.accent.name()));
        auto palette=search->palette();palette.setColor(QPalette::PlaceholderText,c.sub);search->setPalette(palette);
        search->actions().first()->setIcon(icon("search",c.sub,16,devicePixelRatioF()));
        tree->setStyleSheet(QString("QTreeView{%1 background:%2;color:%3;border:none;outline:none;}"
            "QTreeView::item{height:36px;border:1px solid transparent;border-radius:6px;}"
            "QTreeView{show-decoration-selected:0;}QTreeView::item:hover{background:%4;}QTreeView::item:selected{background:transparent;color:%3;}"
            "QTreeView::item:focus{border-color:%5;}QTreeView::branch{background:transparent;}"
            "QScrollBar:vertical{width:7px;background:transparent;}QScrollBar::handle:vertical{background:%6;border-radius:3px;min-height:24px;}"
            "QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical{height:0;}").arg(font,c.side.name(),c.text.name(),c.hover.name(),c.accent.name(),c.line.name()));
        if(!nodes.isEmpty())updateTree();   // folder colours differ in the dark
        dropMark->setStyleSheet("background:transparent;border:1px solid "+c.accent.name()+";border-radius:6px;");
        emptyText->setStyleSheet("background:transparent;font:14px 'Microsoft YaHei UI';color:"+c.sub.name()+";border:none;");
        canvas->setColors(c);
        for(auto *b:std::as_const(buttons))b->update();
        for(auto *b:std::as_const(crumbs))b->update();
        update();
    }
    void updateTree(){
        QSet<QString> expanded;
        for(auto it=nodes.cbegin();it!=nodes.cend();++it)if(it.value()->isExpanded())expanded.insert(it.key());
        const int scroll=tree->verticalScrollBar()->value();
        nodes=fillTree(tree,data.books.folders);
        for(const auto &p:expanded)if(auto *n=nodes.value(p))n->setExpanded(true);
        tree->verticalScrollBar()->setValue(scroll);
    }
    Item bookItem(const Note &note,bool outside=false)const{
        Item i;
        i.kind="note";i.note=note;i.path=note.path;i.name=note.name;i.outside=outside;
        i.colour=note.spine>=0?note.spine:colours.value(note.folder.section('/',0,0),autoInk(note.id));
        if(findPaper(Notebook{note.path,note.id}))i.open=findPaper(Notebook{canonical(note.path),{}})!=nullptr;
        return i;
    }
    Item directory(const Folder &f)const{
        Item i;i.kind="folder";i.path=absolute(f.path);i.name=f.name;i.colour=f.colour;
        i.note.folder=above(f.path);i.identity=data.folderIds.value(f.path);i.count=counts.value(f.path);return i;
    }
    void populate(){
        counts.clear();colours.clear();chosenColours.clear();
        for(const auto &n:std::as_const(data.books.notes)){
            for(auto dir=n.folder;!dir.isEmpty();dir=above(dir))++counts[dir];
        }
        for(const auto &f:std::as_const(data.books.folders))
            if(!f.path.contains('/'))colours[f.path]=f.colour>=0?f.colour:autoInk(f.path);
        for(auto &f:data.books.folders){
            chosenColours.insert(f.path,f.colour);
            if(f.colour<0)f.colour=colours.value(f.path.section('/',0,0),autoInk(f.path));
        }
        updateTree();
        if(!data.missing&&data.books.error.isEmpty()){
            for(auto &p:history)while(!p.folder.isEmpty()&&!nodes.contains(p.folder))p.folder=above(p.folder);
        }
        refresh();
        QString warning=data.books.error;
        if(warning.isEmpty()&&data.library)warning=data.library->notice();
        if(!warning.isEmpty()&&warning!=notice&&!bar->isVisible()){notice=warning;toast(warning);}
    }
    void refresh(bool reset=false){
        const auto place=here();
        const QString query=search->text().trimmed(),section=query.isEmpty()?place.section:"search";
        QList<Item> recent,dirs,notes;
        if(trash()){
            for(const auto &t:std::as_const(data.trash)){
                Item i;i.kind="trash";i.trash=t;i.name=t.name;i.path=t.id+"/"+QString::number(t.item);
                i.colour=autoInk(t.from);i.count=t.notes;i.note.folder=t.from;i.note.modified=t.when;notes<<i;
            }
        }else if(!data.missing){
            for(const auto &f:std::as_const(data.books.folders)){
                if((section=="all"&&above(f.path)==place.folder)||
                   (section=="search"&&f.name.contains(query,Qt::CaseInsensitive)))dirs<<directory(f);
            }
            auto addNote=[&](const Note &n,bool outside){
                const bool opened=n.opened.isValid()&&!n.broken;
                if(home()&&opened){auto i=bookItem(n,outside);i.kind="recent";recent<<i;}
                if((section=="all"&&!outside&&n.folder==place.folder)||(section=="starred"&&n.starred)||
                   (section=="pdf"&&!n.pdf.isEmpty())||(section=="outside"&&outside)||(section=="recent"&&opened)||
                   (section=="search"&&n.name.contains(query,Qt::CaseInsensitive)))notes<<bookItem(n,outside);
            };
            for(const auto &n:std::as_const(data.books.notes))addNote(n,false);
            for(const auto &n:std::as_const(data.outside))addNote(n,true);
            const auto byName=[this](const Item &a,const Item &b){
                int cmp=collator.compare(a.name,b.name);
                return cmp?cmp<0:a.path<b.path;
            };
            std::sort(dirs.begin(),dirs.end(),byName);
            std::sort(recent.begin(),recent.end(),[&](const Item &a,const Item &b){
                return a.note.opened==b.note.opened?byName(a,b):a.note.opened>b.note.opened;
            });
            if(recent.size()>4)recent.resize(4);
            const int index=section=="recent"?1:sortIndex;
            const bool reverse=section=="recent"||descending;
            std::sort(notes.begin(),notes.end(),[&](const Item &a,const Item &b){
                const auto &x=a.note,&y=b.note;
                if(index==2)return reverse?byName(b,a):byName(a,b);
                if(index==3&&x.pages!=y.pages)return reverse?x.pages>y.pages:x.pages<y.pages;
                const auto t=index==1?x.opened:x.modified,u=index==1?y.opened:y.modified;
                if(t!=u)return reverse?t>u:t<u;
                return byName(a,b);
            });
        }
        summary=trash()?QString("%1 项").arg(notes.size()):QString("%1 本笔记").arg(notes.size());
        if(section=="all"||!dirs.isEmpty())summary=QString("%1 个文件夹 · ").arg(dirs.size())+summary;
        if(!ready||data.missing)summary.clear();
        canvas->byOpened=section=="recent"||sortIndex==1;
        canvas->showItems(recent+dirs+notes,list,section!="all",reset);
        auto *node=nodes.value(place.folder);
        if(node&&reset){node->setExpanded(true);tree->scrollToItem(node);}
        tree->setCurrentItem(node);
        for(int i=0;i<sections.size();++i)button("nav."+sections[i])->setChecked(section==sections[i]&&place.folder.isEmpty());
        button("nav.outside")->setText(QString("书库外   %1").arg(data.outside.size()));
        button("grid")->setChecked(!list);button("list")->setChecked(list);
        button("prev")->setEnabled(historyIndex>0);button("next")->setEnabled(historyIndex+1<history.size());
        button("sort")->setText("按"+sorts[section=="recent"?1:sortIndex]);
        button("sort")->setEnabled(section!="recent");
        const QStringList path=place.folder.split('/',Qt::SkipEmptyParts);
        QStringList labels={section=="search"?QString("搜索结果"):titles.value(sections.indexOf(section))};
        if(section=="all")labels+=path;
        while(crumbs.size()>labels.size()){auto *b=crumbs.takeLast();b->hide();b->deleteLater();}
        for(int i=0;i<labels.size();++i){
            if(i==crumbs.size()){
                auto *b=new Button(this,"crumb."+QString::number(i),labels[i],{},Button::Crumb);
                crumbs<<b;
                connect(b,&QAbstractButton::clicked,this,[this,i]{
                    if(searching()){search->clear();return;}
                    if(here().section=="all")go({"all",i?folder().section('/',0,i-1):QString()});
                });
            }
            crumbs[i]->setText(labels[i]);crumbs[i]->setAccessibleName(labels[i]);
        }
        QString empty,action;
        if(ready&&dirs.isEmpty()&&notes.isEmpty()){
            if(data.missing){empty="找不到书库 "+QDir::toNativeSeparators(root);action="换一个文件夹…";}
            else if(home()&&!data.outside.isEmpty()){empty=QString("另有 %1 本放在别的文件夹里").arg(data.outside.size());action="去看看";}
            else if(section=="all"){empty=home()?"书架还是空的":"文件夹还是空的";action="新建笔记…";}
            else if(section=="search"){empty="没有找到笔记或文件夹";action="清空搜索";}
            else if(section=="pdf"){empty="还没有 PDF 笔记";action="导入 PDF…";}
            else if(section=="recent")empty="还没有最近打开的笔记";
            else if(section=="starred")empty="还没有收藏的笔记";
            else if(trash())empty="回收站是空的";
            else empty="没有书库外的笔记";
        }
        emptyText->setText(empty);emptyText->setAccessibleName(empty);
        button("empty")->setText(action);button("empty")->setAccessibleName(action);
        arrange();
    }
    void beginScan(){
        if(!isVisible()||busy||!timeline)return;
        const auto version=++generation;
        const auto roles=timeline->roleNames();
        const int path=roles.key("bundlePath",-1),opened=roles.key("lastAccessed",-1);
        Scan scan;scan.library=data.library;
        for(int row=0;row<timeline->rowCount();++row){
            const auto idx=timeline->index(row,0);
            const auto file=QDir::fromNativeSeparators(idx.data(path).toString());
            if(!QDir::isAbsolutePath(file)||!Files::bundle(file))continue;
            auto &stamp=scan.recent[QDir::cleanPath(file)];
            stamp=qMax(stamp,idx.data(opened).toDateTime());
        }
        worker.clear();
        worker.start([this,version,base=root,strict=configured,scan=std::move(scan)]()mutable{
            auto cancelled=[this,version]{return generation!=version;};
            if(cancelled())return;
            scan.missing=strict&&!QFileInfo(base).isDir();
            if(!scan.missing){
                if(!scan.library)scan.library.emplace(base,strict);
                scan.books=Library::scan(base,cancelled);
                if(cancelled())return;
                for(const auto &f:std::as_const(scan.books.folders)){
                    if(cancelled())return;
                    scan.folderIds.insert(f.path,Files::folderId(Files::join(base,f.path)));
                }
                scan.trash=scan.library->trash(cancelled);
                QSet<QString> seen;
                const auto realRoot=canonical(base);
                for(auto it=scan.recent.cbegin();it!=scan.recent.cend();++it){
                    if(cancelled())return;
                    const auto &p=it.key();
                    if(Files::within(p,base)||!Files::plain(p,true))continue;
                    const auto real=canonical(p);
                    if(Files::within(real,realRoot)||seen.contains(real.toCaseFolded()))continue;
                    seen.insert(real.toCaseFolded());
                    auto n=Files::inspect(p,Files::parent(p));
                    n.opened=it.value();scan.outside<<n;
                }
                QHash<QString,QDateTime> dates;
                for(auto it=scan.recent.cbegin();it!=scan.recent.cend();++it)dates[it.key().toCaseFolded()]=it.value();
                if(!Files::same(realRoot,base))for(const auto &n:std::as_const(scan.books.notes)){
                    const auto key=n.path.toCaseFolded();
                    dates[key]=qMax(dates.value(key),dates.value((realRoot+n.path.mid(base.size())).toCaseFolded()));
                }
                scan.recent=std::move(dates);
            }
            QMetaObject::invokeMethod(this,[this,version,scan=std::move(scan)]()mutable{
                if(version!=generation||!isVisible()||busy)return;
                if(!scan.missing){
                    scan.books=scan.library->merge(std::move(scan.books));
                    for(auto &n:scan.books.notes)n.opened=qMax(n.opened,scan.recent.value(n.path.toCaseFolded()));
                }
                data=std::move(scan);ready=true;populate();
            },Qt::QueuedConnection);
        });
    }
    Q_SLOT void reload(){
        if(!isVisible()||busy)return;
        ++generation;scanTimer.start(12);
    }
    bool writable()const{
        return ready&&!busy&&data.library&&!data.missing&&(!configured||QFileInfo(root).isDir());
    }
    bool check(){
        if(writable())return true;
        if(!busy){reload();if(ready)toast("找不到书库 "+QDir::toNativeSeparators(root));}
        return false;
    }
    void setBusy(bool on){
        busy=canvas->busy=on;
        if(on){++generation;scanTimer.stop();worker.clear();}
        else if(pendingClose)QTimer::singleShot(0,this,[this]{pendingClose=false;launcher->close();});
        arrange();
    }
    void run(QString label,auto task,auto finish){
        if(!check())return;
        setBusy(true);toast(label,{},true);
        worker.start([this,lib=*data.library,task,finish]{
            auto out=task(lib);
            QMetaObject::invokeMethod(this,[this,out,finish]{
                clearToast();setBusy(false);
                finish(out);
                reload();
            },Qt::QueuedConnection);
        });
    }
    void finish(const Outcome &out,const QString &success={},std::function<void()> rollback={}){
        if(!out.ok)toast(out.error);
        else if(!success.isEmpty())toast(success,std::move(rollback));
        reload();
    }
    void open(QString path){
        if(!isVisible()||pendingClose||!check())return;
        const auto book=Notebook::read(path);
        if(!findPaper(Notebook{book.path,{}})){
            if(!book.validBundle){toast("打不开");return;}
            QHash<QString,QString> opened;
            // The index can identify a twin by id even when its path isn't on the timeline.
            if(findPaper(Notebook{{},book.id}))opened.insert({},book.id);
            const auto out=data.library->prepareOpen(path,opened,&data.books.notes);
            if(!out.ok){finish(out);return;}
        }
        if(Files::within(path,root))data.library->opened(path,QDateTime::currentDateTimeUtc());
        QMetaObject::invokeMethod(launcher,"notebookSelected",Qt::DirectConnection,Q_ARG(QString,path));
        reload();
    }
    void activate(Item i){
        if(i.kind=="folder")go({"all",relative(i.path)});
        else if(i.kind=="trash")context(i,canvas->mapToGlobal(canvas->itemRect("trash:"+i.name).center()));
        else if(!i.note.broken)open(i.path);
    }
    static QStringList paths(const QList<Item> &items){
        QStringList out;
        for(const auto &i:items)if(!out.contains(i.path,Qt::CaseInsensitive))out<<i.path;
        return out;
    }
    static QList<Item> topLevel(const QList<Item> &items){
        QList<Item> out;
        for(const auto &i:items){
            bool nested=false;
            for(const auto &j:items)if(j.kind=="folder"&&j.path!=i.path&&Files::within(i.path,j.path)){nested=true;break;}
            if(!nested)out<<i;
        }
        return out;
    }
    // Check the whole batch before closing any tab. A nested save dialog can
    // change the active pane, the notebook mapping, or even the window list.
    QString save(const QList<Item> &items,QString verb,QString *closed=nullptr,bool onlyModified=false){
        struct Pending {QPointer<QWidget> view;Notebook book;QString name;};
        QList<Pending> pending;
        setBusy(true);
        auto release=qScopeGuard([this]{setBusy(false);reload();});
        QHash<QString,QString> affected;
        QStringList folders;
        for(const auto &i:items){
            if(i.kind=="folder"){
                if(!i.identity.isEmpty()&&Files::folderId(i.path)!=i.identity)return "「"+i.name+"」已经更改，没有"+verb;
                folders<<i.path;continue;
            }
            if((!i.note.id.isEmpty()&&Notebook::read(i.path).id!=i.note.id)||(i.note.broken&&!Files::inspect(i.path,{}).broken))
                return "「"+i.name+"」已经更改，没有"+verb;
            affected.insert(canonical(i.path),i.name);
        }
        // Include hidden and newly added bundles, which are not necessarily
        // in the last visible listing. Reject unreadable subtrees and links.
        if(!folders.isEmpty()){
            QEventLoop loop;
            bool complete=false;
            worker.start([&]{
                QStringList files,dirs;
                complete=std::all_of(folders.cbegin(),folders.cend(),[&](const QString &p){return Files::tree(p,files,dirs);});
                for(const auto &path:std::as_const(dirs))if(Files::bundle(path))
                    affected.insert(canonical(path),Files::title(path));
                QMetaObject::invokeMethod(&loop,&QEventLoop::quit,Qt::QueuedConnection);
            });
            loop.exec();worker.waitForDone();
            if(!complete||pendingClose)return "未能核对文件夹，没有"+verb;
        }
        auto failure=[&](const QString &name){return "「"+name+"」没能保存，没有"+verb;};
        for(auto it=affected.cbegin();it!=affected.cend();++it){
            auto *v=findPaper(Notebook{it.key(),{}});
            if(!v)continue;
            const PaperTab tab(v);
            if(!tab.bar)return failure(it.value());
            if(onlyModified&&!tab.modified())continue;
            auto book=Notebook::read(it.key());
            auto *index=NotebookIndex::of(v->window());
            if(!index||!index->confirms(v,book))return failure(it.value());
            pending<<Pending{v,book,it.value()};
        }
        for(auto &p:pending){
            Notebook saved;
            auto *idx=p.view?NotebookIndex::of(p.view->window()):nullptr;
            if(!idx||!idx->save(p.view,saved)||!p.book.matchesBundle(saved)||
               !saved.matchesBundle(Notebook::read(saved.path)))return failure(p.name);
        }
        for(const auto &p:std::as_const(pending)){
            const PaperTab tab(p.view);
            if(!tab.bar||tab.modified()||findPaper(Notebook{p.book.path,{}})!=p.view)return failure(p.name);
        }
        if(!closed)return {};
        QStringList names;
        for(const auto &p:std::as_const(pending)){
            const PaperTab tab(p.view);
            if(!tab.bar||tab.modified())return failure(p.name);
            auto *win=p.view->window();
            const bool ok=papersIn(win).size()>1?closePaper(p.view):pinSingleInstance()&&closeNotebookWindow(win);
            if(!ok||p.view||findPaper(Notebook{p.book.path,{}}))return "「"+p.name+"」没能关闭，没有"+verb;
            names<<"「"+p.name+"」";
        }
        for(auto it=affected.cbegin();it!=affected.cend();++it)
            if(findPaper(Notebook{it.key(),{}}))return "「"+it.value()+"」没能关闭，没有"+verb;
        if(!names.isEmpty())*closed="，"+names.join("、")+"已保存并关闭";
        return {};
    }
    void newFolder(){
        if(!check())return;
        const auto dir=folder();
        auto out=nameDialog(this,{},true,[this,dir](QString name,int colour){
            if(!writable())return Files::error("找不到书库");
            return data.library->createFolder(dir,name,colour);
        });
        if(out.ok)finish(out,"已新建文件夹");
    }
    void newNote(){
        if(!check())return;
        const auto dir=folder();
        auto out=newNoteDialog(this,[this,dir](QString name,Paper paper,QSizeF size,int spine,PaperLook look){
            if(!writable())return Files::error("找不到书库");
            return data.library->createNote(dir,name,paper,size,spine,look);
        });
        if(out.ok){reload();open(out.paths.first());}
    }
    void rename(Item i){
        if(!check()||i.note.broken||i.outside||i.kind=="trash")return;
        QString closed;
        const auto out=nameDialog(this,i.name,false,[&](QString name,int){
            if(!writable())return Files::error("找不到书库");
            if(!Files::valid(name,i.kind=="folder"))return Files::error("名称无效，请避开特殊字符和保留名。");
            const auto dest=Files::join(Files::parent(i.path),name+(i.kind=="folder"?"":".snb"));
            if(dest==i.path&&i.name==name)return Files::done({dest});
            if(!Files::same(dest,i.path)&&!Files::missing(dest))return Files::error(Files::conflict(dest));
            if(!Files::lengthError(dest).isEmpty())return Files::error(Files::lengthError(dest));
            const auto reason=save({i},"改名",&closed);
            if(!reason.isEmpty()){toast(reason);return Files::error(reason);}
            return data.library->rename(i.path,name);
        });
        if(out.ok){relocate({i},out.paths);finish(out,"已重命名"+closed);}
    }
    void duplicate(Item i){
        if(!check())return;
        const auto reason=save({i},"复制");
        if(!reason.isEmpty()){toast(reason);return;}
        run("正在复制…",[i](const Library &lib){return lib.duplicate(i.path);},
            [this](const Outcome &out){finish(out,"已创建副本");});
    }
    void importPdfs(QStringList files,QList<QUrl> others={}){
        if(files.isEmpty()||!check())return;
        run("正在导入…",[files,dir=folder()](const Library &lib){
            Outcome result;
            QStringList errors;
            for(const auto &file:files){
                const auto out=lib.importPdf(dir,file);
                if(out.ok)result.paths+=out.paths;
                else errors<<Files::leaf(file)+" "+out.error;
            }
            result.error=errors.join("  ");result.ok=errors.isEmpty();return result;
        },[this,files,others](const Outcome &out){
            if(out.ok&&files.size()==1&&others.isEmpty())open(out.paths.first());
            else toast(QString("已导入 %1 本").arg(out.paths.size())+(out.ok?QString():"，"+out.error));
            if(!others.isEmpty()&&!pendingClose&&isVisible()){
                // After a mixed drop, pass just the native formats on to Launcher.
                QMimeData mime;mime.setUrls(others);
                QDragEnterEvent enter(QPointF(),Qt::CopyAction,&mime,Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(launcher,&enter);
                if(!enter.isAccepted())return;
                QDropEvent drop({},Qt::CopyAction,&mime,Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(launcher,&drop);
            }
        });
    }
    bool externalDrop(QDropEvent *e){
        if(busy){e->ignore();return true;}
        QStringList files;
        QList<QUrl> others;
        for(const auto &u:e->mimeData()->urls())if(u.isLocalFile()){
            if(u.toLocalFile().endsWith(".pdf",Qt::CaseInsensitive))files<<u.toLocalFile();
            else others<<u;
        }
        if(files.isEmpty())return false;
        if(!writable()){e->ignore();return true;}
        e->setDropAction(Qt::CopyAction);e->accept();
        if(e->type()==QEvent::Drop)importPdfs(files,others);
        return true;
    }
    void pickPdfs(){
        if(check())importPdfs(QFileDialog::getOpenFileNames(this,"导入 PDF",{},"PDF (*.pdf)"));
    }
    void package(){
        if(!check())return;
        if(auto *fab=part(launcher,"FloatingActionButton")){
            QScopedValueRollback<QString> guard(packageDest,absolute(folder()));
            QMetaObject::invokeMethod(fab,"importPackage",Qt::DirectConnection);
            reload();
        }
    }
    void exportNotes(QList<Item> items,bool pdf){
        items.removeIf([](const auto &i){return i.kind=="folder"||i.note.broken||i.kind=="trash";});
        if(items.isEmpty()||!check())return;
        const auto reason=save(items,"导出",nullptr,true);
        if(!reason.isEmpty()){toast(reason);return;}
        if(auto *view=part(launcher,"StarredView")){
            const auto files=paths(items);
            QMetaObject::invokeMethod(view,pdf?"exportToPdfRequested":"exportToSnbxRequested",Qt::DirectConnection,Q_ARG(QStringList,files));
        }
        reload();
    }
    void stars(QList<Item> items){
        if(!check())return;
        items.removeIf([](const auto &i){return i.outside||i.kind=="folder"||i.kind=="trash"||i.note.broken;});
        if(items.isEmpty())return;
        bool on=std::any_of(items.cbegin(),items.cend(),[](const Item &i){return !i.note.starred;});
        finish(data.library->star(paths(items),on));
    }
    void relocate(const QList<Item> &items,const QStringList &dest){
        QList<Files::Shift> shifts;
        for(int i=0;i<items.size();++i)shifts<<Files::Shift{items[i].path,dest.at(i)};
        canvas->follow(shifts);
        for(auto &p:history)if(!p.folder.isEmpty())p.folder=relative(Files::remap(absolute(p.folder),shifts));
    }
    bool allowed(const QList<Item> &items,const QString &dest)const{
        for(const auto &i:items)
            if(i.kind=="trash"||i.note.broken||Files::within(dest,i.path))return false;
        return true;
    }
    void moveDialogFor(QList<Item> items){
        if(!check()||items.isEmpty())return;
        const auto target=moveDialog(this,root,data.books.folders,folder(),
            [&](QString dir){return allowed(items,absolute(dir));},
            [&](QString up,QString name,int colour){
                if(!writable())return Files::error("找不到书库");
                auto result=data.library->createFolder(up,name,colour);
                reload();return result;
            });
        if(target)moveTo(items,*target);
    }
    QString undoMoves(QList<Item> items,QStringList old){
        if(!check())return "找不到书库，没能移回";
        QMap<QString,QList<Item>> groups;
        for(int i=0;i<old.size();++i)groups[Files::parent(old[i])]<<items[i];
        QStringList failed,success;
        for(auto it=groups.cbegin();it!=groups.cend();++it){
            const auto &group=it.value();
            QStringList names;
            bool valid=true;
            for(const auto &i:group){
                names<<"「"+i.name+"」";
                if(i.kind=="folder"?i.identity.isEmpty()||Files::folderId(i.path)!=i.identity:Notebook::read(i.path).id!=i.note.id)valid=false;
            }
            QString closed;
            const auto reason=valid?save(group,"移回",&closed):QString("项目已经更改");
            if(!reason.isEmpty()){failed<<names.join("、")+reason;continue;}
            const auto out=data.library->move(paths(group),it.key());
            if(!out.ok)failed<<names.join("、")+out.error;
            else{relocate(group,out.paths);if(!closed.isEmpty())success<<closed;}
        }
        reload();
        return (failed.isEmpty()?QString("已撤销移动"):"没能移回 "+failed.join("  "))+success.join("");
    }
    void undoAdoption(QList<Item> external,const QStringList &moved,const QList<Item> &local,const QStringList &old){
        if(!check())return;
        QStringList problems;
        if(!local.isEmpty()){
            const auto status=undoMoves(local,old);
            if(status!="已撤销移动")problems<<status;
        }
        QMap<QString,QList<Item>> groups;
        for(int i=0;i<external.size();++i){
            auto &item=external[i];
            const auto origin=Files::parent(item.path);
            item.path=item.note.path=moved.at(i);item.outside=false;
            groups[origin]<<item;
        }
        QMap<QString,QStringList> jobs;
        QStringList saved;
        for(auto it=groups.cbegin();it!=groups.cend();++it){
            QString closed;
            const auto reason=save(it.value(),"移回",&closed);
            if(!reason.isEmpty()){problems<<reason;continue;}
            if(!closed.isEmpty())saved<<closed;
            jobs.insert(it.key(),paths(it.value()));
        }
        run("正在移回…",[jobs,problems](const Library &lib){
            QStringList failed=problems;
            for(auto it=jobs.cbegin();it!=jobs.cend();++it){
                const auto out=lib.returnAdopted(it.value(),it.key());
                if(out.ok)continue;
                QStringList names;
                for(const auto &path:it.value())names<<"「"+Files::title(path)+"」";
                failed<<"没能移回 "+names.join("、")+out.error;
            }
            return failed.isEmpty()?Files::done():Files::error(failed.join("  "));
        },[this,saved](const Outcome &result){toast((result.ok?QString("已撤销移动"):result.error)+saved.join(""));});
    }
    void moveTo(QList<Item> items,QString dir){
        const auto dest=absolute(dir);
        if(!check()||!allowed(items,dest))return;
        items=topLevel(items);
        items.removeIf([&](const Item &i){return Files::same(Files::parent(i.path),dest);});
        if(items.isEmpty())return;
        QList<Item> external,local;
        QSet<QString> reserved;
        for(const auto &i:std::as_const(items)){
            const auto target=Files::join(dest,Files::leaf(i.path));
            if(!Files::missing(target)||reserved.contains(target.toCaseFolded())){toast(Files::conflict(target));return;}
            reserved.insert(target.toCaseFolded());
            (i.outside?external:local)<<i;
        }
        QString closed;
        const auto reason=save(items,"移动",&closed);
        if(!reason.isEmpty()){toast(reason);reload();return;}
        if(!check())return;
        const auto old=paths(local);
        if(!local.isEmpty()){
            const auto out=data.library->move(old,dir);
            if(!out.ok){toast(out.error+closed);reload();return;}
            relocate(local,out.paths);
            for(int i=0;i<local.size();++i){
                auto &entry=local[i];entry.path=out.paths.at(i);
                if(entry.kind=="folder")entry.identity=Files::folderId(entry.path);
                else entry.note.path=entry.path;
            }
        }
        auto undoLocal=[this,local,old]{toast(undoMoves(local,old));};
        if(external.isEmpty()){
            finish(Files::done(),"已移动"+closed,undoLocal);return;
        }
        run("正在移进书库…",[files=paths(external),dir](const Library &lib){return lib.adopt(files,dir);},
            [this,closed,local,old,external](const Outcome &out){
                if(!out.ok){toast(out.error+closed+(local.isEmpty()?QString():" "+undoMoves(local,old)));return;}
                relocate(external,out.paths);
                for(int i=0;i<external.size();++i)if(external[i].note.opened.isValid())
                    data.library->opened(out.paths[i],external[i].note.opened);
                toast("已移进书库"+closed,[this,external,moved=out.paths,local,old]{undoAdoption(external,moved,local,old);});
            });
    }
    void drag(QList<Item> items,QPoint global,bool drop){
        auto *view=tree->viewport();
        const auto point=view->mapFromGlobal(global);
        const bool overTree=tree->isVisible()&&view->rect().contains(point);
        const auto index=overTree?tree->indexAt(point):QModelIndex();
        if(overTree&&!drop&&!items.isEmpty()&&(point.y()<28||point.y()>view->height()-28)){
            dragPoint=global;dragItems=items;
            if(!treeEdge.isActive())treeEdge.start(120);
        }else{treeEdge.stop();dragItems.clear();}
        QString dest;
        Button *mark=nullptr;
        if(!items.isEmpty()&&writable()){
            const auto i=canvas->itemAt(global);
            if(i.kind=="folder")dest=i.path;
            else if(index.isValid())dest=absolute(index.data(Qt::UserRole).toString());
            else{
                auto over=[&](Button *b){return b->isVisible()&&b->rect().contains(b->mapFromGlobal(global));};
                if(over(button("nav.all"))){dest=root;mark=button("nav.all");}
                else if(!searching()&&here().section=="all")for(int n=0;n+1<crumbs.size();++n)
                    if(over(crumbs[n])){dest=n?absolute(folder().section('/',0,n-1)):root;mark=crumbs[n];break;}
            }
            if(!allowed(items,dest))dest.clear();
        }
        const bool show=!drop&&!dest.isEmpty();
        canvas->highlight(show?dest:QString());
        for(auto *b:crumbs+QList<Button*>{button("nav.all")}){
            if(b->target!=(show&&b==mark)){b->target=show&&b==mark;b->update();}
        }
        const auto next=show&&index.isValid()?index.data(Qt::UserRole).toString():QString();
        if(hoverFolder!=next){
            hoverFolder=next;expandTimer.stop();
            if(!next.isEmpty())expandTimer.start(600);
        }
        if(!next.isEmpty()){
            auto box=tree->visualRect(index);
            box.moveTopLeft(view->mapTo(this,box.topLeft()));dropMark->setGeometry(box);dropMark->show();dropMark->raise();
        }else dropMark->hide();
        if(drop&&!dest.isEmpty())moveTo(items,relative(dest));
    }
    void remove(QList<Item> items){
        if(!check())return;
        if(items.size()==1&&items.first().kind=="trash"){purge(items.first().trash);return;}
        items=topLevel(items);
        if(items.isEmpty())return;
        QStringList prompts;
        for(const auto &i:std::as_const(items)){
            if(i.outside||i.kind=="trash"){toast("书库外的笔记不能删除");return;}
            if(i.kind=="folder"&&!QDir(i.path).isEmpty(QDir::AllEntries|QDir::Hidden|QDir::System|QDir::NoDotAndDotDot))
                prompts<<(i.count?QString("「%1」和里面的 %2 本笔记会一起移进回收站").arg(i.name).arg(i.count):
                    "「"+i.name+"」和里面的内容会一起移进回收站");
        }
        if(!prompts.isEmpty()&&!ask(this,prompts.join("\n"),"移进回收站"))return;
        QString closed;
        const auto reason=save(items,"删除",&closed);
        if(!reason.isEmpty()){toast(reason);reload();return;}
        if(!check())return;
        const auto out=data.library->remove(paths(items));
        if(!out.ok){toast(out.error+closed);reload();return;}
        finish(out,"已移进回收站"+closed,[this,id=out.undo]{
            if(check())finish(data.library->restore(id),"已还原");
        });
    }
    void purge(std::optional<Trashed> one={}){
        if(!check())return;
        const auto prompt=one?"彻底删除「"+one->name+"」后就找不回来了":"清空回收站后，里面的笔记和文件夹就找不回来了";
        if(!ask(this,prompt,one?"彻底删除":"清空回收站")||!check())return;
        finish(one?data.library->purge(one->id,one->item):data.library->emptyTrash(),one?"已彻底删除":"已清空回收站");
    }
    QMenu *menu(){
        if(popup)popup->deleteLater();
        popup=new Menu(this);
        const auto c=Colors::current();
        popup->setAttribute(Qt::WA_TranslucentBackground);
        popup->setWindowFlag(Qt::NoDropShadowWindowHint);
        popup->setStyleSheet(QString("QMenu{background:%1;color:%2;border:1px solid %3;border-radius:8px;"
            "padding:4px;font:14px 'Microsoft YaHei UI';}QMenu::item{padding:9px 30px 9px 20px;border-radius:4px;}"
            "QMenu::item:selected{background:%4;}QMenu::item:disabled{color:%5;}"
            "QMenu::separator{height:1px;background:%3;margin:4px 8px;}")
            .arg(c.card.name(),c.text.name(),c.frame.name(),c.hover.name(),c.sub.name()));
        return popup;
    }
    static void danger(QMenu *m,QString text,auto fn){
        m->addAction(text,m,fn)->setProperty("warning",true);
    }
    void below(QMenu *m,QString name){
        auto *b=button(name);m->popup(b->mapToGlobal(QPoint(0,b->height()+4)));
    }
    void rootMenu(){
        auto *m=menu();
        m->addAction("在文件管理器中打开",this,[this]{QDesktopServices::openUrl(QUrl::fromLocalFile(root));})->setEnabled(QFileInfo(root).isDir());
        m->addAction("换一个文件夹…",this,[this]{chooseRoot();});
        m->addAction("换回原来的书架",this,[this]{useNative(true);});
        below(m,"root");
    }
    void sortMenu(){
        auto *m=menu();
        for(int i=0;i<sorts.size();++i){
            auto *a=m->addAction(sorts[i],this,[this,i]{
                descending=i==sortIndex?!descending:i!=2;
                sortIndex=i;remember("sort",i);remember("descending",descending);refresh();
            });
            if(i==sortIndex)a->setIcon(icon(descending?"down":"up",Colors::current().text,16,devicePixelRatioF()));
        }
        below(m,"sort");
    }
    void exportMenu(QMenu *m,const QList<Item> &items){
        m->addAction("PDF…",this,[this,items]{exportNotes(items,true);});
        m->addAction("SNBX 笔记包…",this,[this,items]{exportNotes(items,false);});
    }
    void context(Item i,QPoint global){
        if(!writable())return;
        auto *m=menu();
        if(i.kind.isEmpty()){
            m->addAction("新建笔记…",this,[this]{newNote();});
            m->addAction("新建文件夹…",this,[this]{newFolder();});
            m->addAction("导入 PDF…",this,[this]{pickPdfs();});
        }else if(i.kind=="trash"){
            m->addAction("还原",this,[this,i]{if(check())finish(data.library->restore(i.trash.id,i.trash.item),"已还原");});
            danger(m,"彻底删除…",[this,i]{purge(i.trash);});
        }else{
            const bool dir=i.kind=="folder";
            if(!i.note.broken){
                m->addAction("打开",this,[this,i]{activate(i);});
                if(!dir&&!i.outside)m->addAction(i.note.starred?"取消收藏":"收藏",this,[this,i]{stars({i});});
                if(!i.outside)m->addAction("重命名…",this,[this,i]{rename(i);});
                m->addAction(i.outside?"移进书库…":"移动到…",this,[this,i]{moveDialogFor({i});});
                if(!dir&&!i.outside)m->addAction("创建副本",this,[this,i]{duplicate(i);});
                if(!i.outside){
                    auto *sub=m->addMenu(dir?"颜色":"书脊颜色");
                    colourMenu(sub,dir?chosenColours.value(relative(i.path),-1):i.note.spine,[this,i,dir](int n){
                        if(check())finish(dir?data.library->setColour(i.path,n):data.library->setSpine(i.path,n));
                    });
                }
                if(!dir)exportMenu(m->addMenu("导出"),{i});
                m->addSeparator();
            }
            m->addAction("在文件管理器中显示",this,[i]{
                QProcess::startDetached("explorer.exe",{"/select,",QDir::toNativeSeparators(i.path)});
            });
            if(!i.outside){m->addSeparator();danger(m,"删除",[this,i]{remove({i});});}
        }
        m->popup(global);
    }
    void arrange(){
        const bool compact=side()==64;
        const int margin=width()<720?12:24;
        const int left=side()+margin,right=width()-margin,space=right-left;
        int y=56;
        auto nav=[&](QString name,bool visible){
            auto *b=button(name);
            if(!visible){b->hide();return;}
            b->place(12,y,side()-24,compact);y+=40;
        };
        nav("back",hasNotes());if(button("back")->isVisible())y+=4;
        for(int i=0;i<5;++i)nav("nav."+sections[i],i!=4||!data.outside.isEmpty());
        tree->setGeometry(12,y+56,side()-24,qMax(0,height()-y-154));tree->setVisible(!compact);
        y=height()-88;nav("nav.trash",true);nav("root",true);
        button("prev")->place(left,10,36,true);button("next")->place(left+40,10,36,true);
        int x=right;
        const bool small=space<840;
        auto top=[&](QString name,int w){
            const int size=small?36:w;
            x-=size;button(name)->place(x,10,size,small);x-=8;
        };
        top("newNote",110);top("import",78);top("newFolder",114);
        const int start=left+88;
        const int reserve=qMin(220,60+int(crumbs.size()-1)*64);
        const int sw=qBound(76,x-start-reserve-16,268);
        x-=sw;search->setGeometry(x,10,sw,36);
        button("clear")->place(x+sw-36,10,36,true);button("clear")->setVisible(!search->text().isEmpty());
        const int available=qMax(0,x-start-10);
        int cx=start;
        const int gap=crumbs.size()>3&&available<220?10:20;
        const int share=qMax(0,(available-gap*(int(crumbs.size())-1))/qMax(1,int(crumbs.size())));
        for(int i=0;i<crumbs.size();++i){
            auto *b=crumbs[i];
            const int bw=qMin(share,16*qMax(2,int(b->text().size()))+4);
            b->place(cx,10,bw);cx+=bw+gap;
        }
        canvas->setGeometry(side(),100,width()-side(),qMax(0,height()-100));
        const bool enabled=ready&&data.library&&!data.missing&&!busy;
        for(const auto &id:{"newNote","newFolder","import","select"})button(id)->setEnabled(enabled);
        button("root")->setEnabled(!busy);button("back")->setEnabled(!busy);
        const QStringList batch={"done","remove","export","star","move","all"};
        for(const auto &id:batch)button("batch."+id)->setVisible(multi);
        if(multi||trash())for(const auto &id:{"grid","list","select","sort"})button(id)->hide();
        if(multi||!trash())button("emptyTrash")->hide();
        if(multi){
            const auto chosen=canvas->selected();
            const bool star=std::any_of(chosen.begin(),chosen.end(),[](const Item &i){return !i.outside&&!i.note.broken&&i.kind!="folder";});
            const bool notes=std::any_of(chosen.begin(),chosen.end(),[](const Item &i){return !i.note.broken&&i.kind!="folder";});
            const bool outside=std::any_of(chosen.begin(),chosen.end(),[](const Item &i){return i.outside;});
            const bool broken=std::any_of(chosen.begin(),chosen.end(),[](const Item &i){return i.note.broken;});
            button("batch.star")->setEnabled(enabled&&star);
            button("batch.export")->setEnabled(enabled&&notes);
            button("batch.remove")->setEnabled(enabled&&!outside&&!chosen.isEmpty());
            button("batch.move")->setEnabled(enabled&&!broken&&!chosen.isEmpty());
            x=right;
            for(const auto &id:batch){
                auto *b=button("batch."+id);
                const bool iconOnly=space<630;
                const int w=iconOnly?36:id=="move"?98:76;
                x-=w;b->place(x,60,w,iconOnly);x-=8;
            }
        }else if(trash()){
            button("emptyTrash")->place(right-134,60,134);
            button("emptyTrash")->setEnabled(enabled&&!data.trash.isEmpty());
        }else{
            button("list")->place(right-34,60,32,true);button("grid")->place(right-66,60,32,true);
            button("select")->place(right-152,60,76);
            button("sort")->place(right-296,60,136);
        }
        const int middle=(width()+side())/2;
        const int topY=qMax(104+canvas->contentBottom(),(height()+100)/2-56);
        emptyText->setGeometry(left,topY,space,48);
        emptyText->setVisible(!emptyText->text().isEmpty());
        auto *action=button("empty");
        if(!action->text().isEmpty()){action->place(middle-76,topY+52,152);action->setEnabled(!busy);}
        else action->hide();
        if(bar->isVisible())positionToast();
        update();
    }
    void paintEvent(QPaintEvent *)override{
        const auto c=Colors::current();
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(rect(),c.bg);p.fillRect(0,0,side(),height(),c.side);
        p.setPen(c.line);p.drawLine(side()-1,0,side()-1,height());p.drawLine(side(),55,width(),55);
        p.drawLine(0,height()-97,side()-1,height()-97);
        p.drawPixmap(side()==64?18:16,14,glyph("brand",c.text,28,devicePixelRatioF()));
        QFont f("Microsoft YaHei UI");f.setPixelSize(16);f.setWeight(QFont::DemiBold);
        if(side()!=64){
            p.setPen(c.text);p.setFont(f);p.drawText(QRect(56,0,164,56),Qt::AlignVCenter,"圆点书架");
            p.setPen(c.line);p.drawLine(16,tree->y()-44,side()-16,tree->y()-44);
            f.setPixelSize(12);p.setFont(f);p.setPen(c.sub);
            p.drawText(QRect(20,tree->y()-32,160,28),Qt::AlignVCenter,"文件夹");
        }
        for(int i=1;i<crumbs.size();++i){
            const int x=(crumbs[i-1]->geometry().right()+crumbs[i]->x())/2;
            p.drawPixmap(x-7,21,glyph("next",c.sub,14,devicePixelRatioF()));
        }
        const int margin=width()<720?12:24;
        if(!multi&&!trash()){
            p.setPen(c.line);p.setBrush(c.side);
            p.drawRoundedRect(QRectF(width()-margin-68+.5,60.5,67,35),6,6);
        }
        const auto label=multi?QString("已选 %1 项").arg(canvas->selected().size()):summary;
        const int end=button(multi?"batch.all":trash()?"emptyTrash":"sort")->x()-8;
        f.setPixelSize(13);f.setWeight(QFont::Normal);p.setFont(f);p.setPen(c.sub);
        const auto r=QRect(side()+margin,56,qMax(0,end-side()-margin),44);
        p.drawText(r,Qt::AlignVCenter,p.fontMetrics().elidedText(label,Qt::ElideRight,r.width()));
    }
    static bool sideKey(const QKeyEvent *e){return e->key()==Qt::Key_F5&&e->modifiers()==(Qt::ControlModifier|Qt::ShiftModifier);}
    bool keys(QObject *receiver,QKeyEvent *e){
        const auto k=e->key();
        const auto mods=e->modifiers();
        const bool editing=search->hasFocus();
        if(busy&&mods==Qt::ControlModifier&&k==Qt::Key_L)return true;
        if(k==Qt::Key_Tab||k==Qt::Key_Backtab){
            const bool forward=k==Qt::Key_Tab&&!mods.testFlag(Qt::ShiftModifier);
            auto *first=QApplication::focusWidget();
            if(!first)first=canvas;
            auto *w=first;
            do{
                w=forward?w->nextInFocusChain():w->previousInFocusChain();
                if(isAncestorOf(w)&&w->isVisible()&&w->isEnabled()&&(w->focusPolicy()&Qt::TabFocus)){
                    w->setFocus(forward?Qt::TabFocusReason:Qt::BacktabFocusReason);break;
                }
            }while(w!=first);
            return true;
        }
        if((mods==Qt::ControlModifier&&k==Qt::Key_F)||(!editing&&mods==Qt::NoModifier&&k==Qt::Key_Slash)){
            search->setFocus();search->selectAll();return true;
        }
        if(sideKey(e)){   // the pen's lower button, a menu here as on the page
            if(!e->isAutoRepeat()&&!canvas->menuHere()&&tree->isVisible())
                emit tree->customContextMenuRequested(tree->viewport()->mapFromGlobal(QCursor::pos()));
            return true;
        }
        if(mods==Qt::ControlModifier&&k==Qt::Key_Z&&!editing&&undo){undoButton->click();return true;}
        if(k==Qt::Key_Escape){
            if(canvas->cancelDrag())return true;
            if(!search->text().isEmpty()){search->clear();canvas->setFocus();}
            else if(multi)setMulti(false);
            else back();
            return true;
        }
        if(mods==Qt::AltModifier&&(k==Qt::Key_Right||k==Qt::Key_Left)){
            step(k==Qt::Key_Right?1:-1);return true;
        }
        if(editing){
            if(k==Qt::Key_Enter||k==Qt::Key_Return){canvas->setFocus();return true;}
            return false;
        }
        if(mods==Qt::ControlModifier&&k==Qt::Key_A&&multi){canvas->selectAll();return true;}
        if(tree->hasFocus()){
            const auto path=tree->currentIndex().data(Qt::UserRole).toString();
            if(k==Qt::Key_Return||k==Qt::Key_Enter){go({"all",path});return true;}
            if(!busy&&mods==Qt::NoModifier&&(k==Qt::Key_F2||k==Qt::Key_Delete)){
                for(const auto &f:std::as_const(data.books.folders))if(f.path==path){
                    if(k==Qt::Key_F2)rename(directory(f));else remove({directory(f)});
                    break;
                }
                return true;
            }
            return false;
        }
        if((k==Qt::Key_F2||k==Qt::Key_Delete)&&!canvas->hasFocus())return false;
        if((k==Qt::Key_Enter||k==Qt::Key_Return)&&qobject_cast<QAbstractButton*>(receiver)){
            static_cast<QAbstractButton*>(receiver)->click();return true;
        }
        return canvas->key(e);
    }
    bool eventFilter(QObject *obj,QEvent *e)override{
        const auto t=e->type();
        if(obj==parentWidget()&&t==QEvent::Resize)setGeometry(parentWidget()->rect());
        if(obj==launcher){
            if(t==QEvent::WindowActivate)reload();
            if(t==QEvent::Close&&busy){pendingClose=true;e->ignore();return true;}
            if(t==QEvent::ApplicationPaletteChange||t==QEvent::PaletteChange)setTheme();
        }
        if(t==QEvent::Show&&!packageDest.isEmpty()&&obj->inherits("BatchImportDialog"))
            if(auto *dest=obj->findChild<QLineEdit*>())dest->setText(packageDest);
        if((t==QEvent::DragEnter||t==QEvent::DragMove||t==QEvent::Drop)&&obj->isWidgetType()&&
           static_cast<QWidget*>(obj)->window()==launcher)return externalDrop(static_cast<QDropEvent*>(e));
        if(t==QEvent::KeyPress&&popup&&obj==popup&&sideKey(static_cast<QKeyEvent*>(e))){popup->close();return true;}
        if(t==QEvent::KeyPress&&obj->isWidgetType()&&static_cast<QWidget*>(obj)->window()==launcher&&
           !QApplication::activePopupWidget()&&!QApplication::activeModalWidget()&&keys(obj,static_cast<QKeyEvent*>(e))){
            e->accept();return true;
        }
        return false;
    }
    void resizeEvent(QResizeEvent *)override{arrange();}
    void showEvent(QShowEvent *)override{
        qApp->installEventFilter(this);
        setGeometry(parentWidget()->rect());raise();canvas->setFocus();
        setTheme();arrange();reload();
    }
    void hideEvent(QHideEvent *)override{
        qApp->removeEventFilter(this);scanTimer.stop();++generation;
        if(!busy)worker.clear();
        canvas->cancelDrag();
    }
    bool event(QEvent *e)override{
        if(e->type()==QEvent::DevicePixelRatioChange)setTheme();
        return QWidget::event(e);
    }
    void setupButtons(){
        add("back","返回笔记","back",Button::Quiet,[this]{back();});
        for(int i=0;i<sections.size();++i){
            const auto key=sections[i];
            add("nav."+key,titles[i],key,Button::Nav,[this,key]{go({key,{}});});
        }
        add("root","","root",Button::Quiet,[this]{rootMenu();})->pixels=12;
        add("prev","后退","prev",Button::Quiet,[this]{step(-1);});
        add("next","前进","next",Button::Quiet,[this]{step(1);});
        add("clear","清空搜索","clear",Button::Quiet,[this]{search->clear();canvas->setFocus();});
        add("newFolder","新建文件夹","newFolder",Button::Normal,[this]{newFolder();});
        add("import","导入","import",Button::Normal,[this]{
            auto *m=menu();
            m->addAction("PDF…",this,[this]{pickPdfs();});
            m->addAction("SNBX 笔记包…",this,[this]{package();});
            below(m,"import");
        });
        add("newNote","新建笔记","newNote",Button::Primary,[this]{newNote();});
        add("sort","按修改时间","sort",Button::Normal,[this]{sortMenu();});
        add("select","多选","select",Button::Normal,[this]{setMulti(true);});
        for(const auto &key:{"grid","list"}){
            const bool rows=QString(key)=="list";
            add(key,rows?"列表":"网格",key,Button::Segment,[this,rows]{list=rows;remember("list",rows);refresh();});
        }
        add("batch.all","全选","select",Button::Normal,[this]{canvas->selectAll();});
        add("batch.move","移动到…","move",Button::Normal,[this]{moveDialogFor(canvas->selected());});
        add("batch.star","收藏","starred",Button::Normal,[this]{stars(canvas->selected());});
        add("batch.export","导出","export",Button::Normal,[this]{
            auto *m=menu();exportMenu(m,canvas->selected());below(m,"batch.export");
        });
        add("batch.remove","删除","trash",Button::Danger,[this]{remove(canvas->selected());});
        add("batch.done","完成","check",Button::Primary,[this]{setMulti(false);});
        add("emptyTrash","清空回收站…","trash",Button::Danger,[this]{purge();});
        add("empty","",{},Button::Normal,[this]{
            if(data.missing)chooseRoot();
            else if(searching())search->clear();
            else if(home()&&!data.outside.isEmpty())go({"outside",{}});
            else if(here().section=="pdf")pickPdfs();
            else newNote();
        });
    }
    void setupToast(){
        bar=new QWidget(this);bar->setObjectName("PenDotShelf.toast");
        bar->setAttribute(Qt::WA_StyledBackground);
        bar->setStyleSheet("QWidget{background:#29292b;border:none;color:white;border-radius:8px;font:14px 'Microsoft YaHei UI';}"
            "QPushButton{color:#8ab4f8;}QPushButton:hover{background:#35373b;}QPushButton:focus{border:1px solid white;}");
        message=new QLabel(bar);message->setTextFormat(Qt::PlainText);message->setWordWrap(true);
        undoButton=new QPushButton("撤销",bar);undoButton->setObjectName("PenDotShelf.undo");undoButton->setAccessibleName("撤销");
        connect(undoButton,&QAbstractButton::clicked,this,[this]{auto action=undo;clearToast();if(action)action();});
        toastTimer.setSingleShot(true);connect(&toastTimer,&QTimer::timeout,this,&Panel::clearToast);bar->hide();
    }
public:
    Panel(QWidget *parent,QWidget *host,QAbstractItemModel *model):QWidget(parent),launcher(host),timeline(model){
        setObjectName("PenDotShelf");setAccessibleName("圆点书架");
        setAttribute(Qt::WA_OpaquePaintEvent);
        worker.setMaxThreadCount(1);
        collator.setNumericMode(true);collator.setCaseSensitivity(Qt::CaseInsensitive);
        scanTimer.setSingleShot(true);connect(&scanTimer,&QTimer::timeout,this,&Panel::beginScan);
        expandTimer.setSingleShot(true);connect(&expandTimer,&QTimer::timeout,this,[this]{
            if(auto *item=nodes.value(hoverFolder))item->setExpanded(true);
        });
        connect(&treeEdge,&QTimer::timeout,this,[this]{
            auto *scroll=tree->verticalScrollBar();
            scroll->setValue(scroll->value()+(tree->viewport()->mapFromGlobal(dragPoint).y()<28?-1:1));
            drag(dragItems,dragPoint,false);
        });
        canvas=new Canvas(this);
        canvas->activate=[this](Item i){activate(i);};
        canvas->rename=[this](Item i){rename(i);};
        canvas->remove=[this](QList<Item> items){remove(items);};
        canvas->star=[this](Item i){stars({i});};
        canvas->menu=[this](Item i,QPoint p){context(i,p);};
        canvas->selectionChanged=[this]{setMulti(true);};
        canvas->drag=[this](QList<Item> items,QPoint p,bool end){drag(items,p,end);};
        tree=new FolderTree(this);tree->setHeaderHidden(true);tree->setIndentation(24);
        tree->setUniformRowHeights(true);tree->setIconSize({14,14});
        tree->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);tree->setEditTriggers(QAbstractItemView::NoEditTriggers);
        tree->setObjectName("PenDotShelf.tree");tree->setAccessibleName("文件夹");
        connect(tree,&QTreeWidget::itemClicked,this,[this](QTreeWidgetItem *item){go({"all",item->data(0,Qt::UserRole).toString()});});
        tree->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(tree,&QWidget::customContextMenuRequested,this,[this](QPoint p){
            const auto path=tree->indexAt(p).data(Qt::UserRole).toString();
            for(const auto &f:std::as_const(data.books.folders))if(f.path==path){context(directory(f),tree->viewport()->mapToGlobal(p));break;}
        });
        search=new QLineEdit(this);search->setObjectName("PenDotShelf.search");
        search->setPlaceholderText("搜索笔记和文件夹");search->setAccessibleName(search->placeholderText());
        search->addAction(QIcon(),QLineEdit::LeadingPosition);search->setTextMargins(0,0,28,0);
        connect(search,&QLineEdit::textChanged,this,[this]{setMulti(false);refresh(true);});
        emptyText=new QLabel(this);emptyText->setAlignment(Qt::AlignCenter);
        emptyText->setTextFormat(Qt::PlainText);emptyText->setWordWrap(true);
        setupButtons();setupToast();
        dropMark=new QFrame(this);dropMark->setAttribute(Qt::WA_TransparentForMouseEvents);dropMark->hide();
        connect(model,SIGNAL(dataReloaded()),this,SLOT(reload()));
        connect(QGuiApplication::styleHints(),&QStyleHints::colorSchemeChanged,this,[this]{if(isVisible())setTheme();});
        connect(model,&QObject::destroyed,this,&QWidget::hide);
        if(auto *sideBar=launcher->findChild<QWidget*>("LauncherNavSidebar");sideBar&&sideBar->layout()){
            nativeBack=new QPushButton("圆点书架",sideBar);
            nativeBack->setObjectName("PenDotShelfBack");nativeBack->setAccessibleName("圆点书架");
            nativeBack->setMinimumHeight(36);nativeBack->setStyleSheet("QPushButton{font:13px 'Microsoft YaHei UI';border:1px solid palette(mid);"
                "border-radius:6px;color:palette(window-text);background:palette(window);}QPushButton:hover{background:palette(midlight);}");
            sideBar->layout()->addWidget(nativeBack);
            connect(nativeBack,&QPushButton::clicked,this,[this]{useNative(false);});
        }
        const QSettings prefs(preferencesPath(),QSettings::IniFormat);
        list=prefs.value("shelf/list",false).toBool();descending=prefs.value("shelf/descending",true).toBool();
        sortIndex=qBound(0,prefs.value("shelf/sort",0).toInt(),int(sorts.size())-1);
        loadRoot();setGeometry(parent->rect());
        const bool native=nativeBack&&prefs.value("shelf/native",false).toBool();
        if(nativeBack)nativeBack->setVisible(native);
        setVisible(!native);
    }
    ~Panel()override{qApp->removeEventFilter(this);++generation;worker.waitForDone();}
};

inline void install(QWidget *launcher){
    auto *w=qobject_cast<QMainWindow*>(launcher);
    auto *central=w?w->centralWidget():nullptr;
    if(!central||central->findChild<Panel*>(Qt::FindDirectChildrenOnly))return;
    for(auto *model:launcher->findChildren<QAbstractItemModel*>())if(model->inherits("TimelineModel")){
        const auto names=model->roleNames();
        if(names.values().contains("bundlePath")&&names.values().contains("lastAccessed"))
            new Panel(central,w,model);
        return;
    }
}
} // namespace Shelf

#include "shelf.moc"
