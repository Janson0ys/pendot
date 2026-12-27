#pragma once
#include "instance.h"
#include <QFileDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QThread>

// The host owns these objects. Their addresses are only used to match the
// DocumentManager's direct notifications, never to access SpeedyNote data.
class Document;
Q_DECLARE_OPAQUE_POINTER(Document*)

static QList<QPointer<QWidget>> openWindows;
static QList<QWidget*> noteWindows(){
    QList<QWidget*> out;
    for(const auto &w:openWindows)if(w)out<<w.data();
    return out;
}

static QList<QWidget*> papersIn(QWidget *w){
    QList<QWidget*> out;
    if(auto *split=paperSplitter(w)){
        for(int i=0;i<split->count();++i)
            if(auto *s=qobject_cast<QStackedWidget*>(split->widget(i)))
                for(int j=0;j<s->count();++j)out<<s->widget(j);
    }
    return out;
}
// Resolve the bar and its index together. Look them up again after any
// operation that can add, close or move tabs.
struct PaperTab {
    QStackedWidget *stack;
    QTabBar *bar=nullptr;
    int index=-1;
    explicit PaperTab(QWidget *v):stack(v?qobject_cast<QStackedWidget*>(v->parentWidget()):nullptr){
        if(!stack)return;
        index=stack->indexOf(v);
        if(index<0)return;
        if(auto *split=qobject_cast<QSplitter*>(stack->parentWidget()))
            bar=tabBars(v->window()).value(split->indexOf(stack)==0?0:1);
    }
    bool modified()const{return bar->tabText(index).startsWith("* ");}
};
static void frontWindow(QWidget *w){
    if(w->isMinimized())w->setWindowState(w->windowState() & ~Qt::WindowMinimized);
    if(w->isHidden())w->show();
    w->raise();w->activateWindow();
}
static bool selectPaper(QWidget *v){
    const PaperTab tab(v);
    if(!tab.bar)return false;
    tab.bar->setCurrentIndex(tab.index);
    if(tab.stack->currentWidget()!=v || !paneReady(v))return false;
    v->setFocus(Qt::OtherFocusReason);
    return true;
}

struct Notebook {
    QString path,id;
    int page=-1;
    bool validBundle=false;
    bool same(const Notebook &b)const{
        return (!path.isEmpty() && path.compare(b.path,Qt::CaseInsensitive)==0) ||
               (!id.isEmpty() && id==b.id);
    }
    bool matchesBundle(const Notebook &b)const{
        return validBundle && b.validBundle && path.compare(b.path,Qt::CaseInsensitive)==0 && id==b.id;
    }
    static Notebook read(const QString &path){
        Notebook b;
        if(path.isEmpty())return b;
        const QFileInfo info(path);
        b.path=info.canonicalFilePath();
        if(b.path.isEmpty())b.path=info.absoluteFilePath();
        if(!info.isDir())return b;   // e.g. a PDF that has not been saved as a notebook yet
        QFile f(b.path+"/document.json");
        if(!f.open(QIODevice::ReadOnly))return b;
        const auto manifest=QJsonDocument::fromJson(f.readAll()).object();
        b.id=manifest.value("notebook_id").toString();
        const auto mode=manifest.value("mode").toString();
        b.validBundle=!b.id.isEmpty() && !mode.isEmpty();
        if(mode!="edgeless")b.page=manifest.value("last_accessed_page").toInt(-1);
        return b;
    }
    static Notebook recent(){
        QSettings settings(penDotOrganization(),"App");
        settings.setFallbacksEnabled(false);
        const auto path=settings.value("RecentDocuments").toStringList().value(0);
        return settings.status()==QSettings::NoError?read(path):Notebook{};
    }
};

static QWidget *findPaper(const Notebook &book,QWidget *except=nullptr);
static void resolveDuplicate(QWidget *original,QWidget *copy,QPointer<QWidget> prior);

// A transfer is a synchronous Launcher call. Do not mistake a file opened
// by an external request inside a nested dialog loop for its result.
struct LoadReceipt {
    static inline LoadReceipt *active=nullptr;
    const int level=QThread::currentThread()->loopLevel();
    Document *doc=nullptr;
    QPointer<QWidget> view;
};

class NotebookIndex final:public QObject {
    Q_OBJECT
    struct Entry {
        QPointer<QWidget> view;
        Notebook book;
        int saves=0;
    };
    QHash<Document*,Entry> entries;
    Document *pending=nullptr;
    QPointer<QWidget> prior;
    static inline QPointer<QWidget> saving;
    static inline QString saveAs;
    QWidget *win;
    // TabManager adds the new viewport immediately after loading/creating a
    // document. Observe the stack, including any newly created right pane.
    void expect(Document *doc,const Notebook &book){
        entries.insert(doc,Entry{nullptr,book});
        pending=doc;
        prior=activePaper(win);
        for(auto *stack:win->findChildren<QStackedWidget*>())
            if(qobject_cast<QSplitter*>(stack->parentWidget()))
                connect(stack,&QStackedWidget::widgetAdded,this,&NotebookIndex::added,Qt::UniqueConnection);
    }
    void added(int index){
        if(!pending)return;
        auto *stack=qobject_cast<QStackedWidget*>(sender());
        auto *v=stack?stack->widget(index):nullptr;
        if(!v || !v->inherits("DocumentViewport"))return;
        if(auto *r=LoadReceipt::active;r && r->doc==pending)r->view=v;
        auto &entry=entries[pending];pending=nullptr;
        entry.view=v;
        if(auto *original=findPaper(entry.book,win))resolveDuplicate(original,v,prior);
    }
private slots:
    void created(Document *doc){expect(doc,{});}
    void loaded(Document *doc){
        if(auto *r=LoadReceipt::active;r && r->level==QThread::currentThread()->loopLevel())r->doc=doc;
        expect(doc,Notebook::recent());
    }
    void saved(Document *doc){
        auto it=entries.find(doc);
        if(it==entries.end())return;
        const auto book=Notebook::recent();
        if(!book.validBundle)return;
        if(it->view==saving){
            if(it->book.validBundle && !it->book.matchesBundle(book))return;
            if(!saveAs.isEmpty() && saveAs.compare(book.path,Qt::CaseInsensitive)!=0)return;
        }
        it->book=book;
        ++it->saves;
    }
    void closed(Document *doc){
        if(pending==doc)pending=nullptr;
        entries.remove(doc);
    }
public:
    explicit NotebookIndex(QWidget *w):QObject(w),win(w){
        for(auto *o:w->children())if(o->inherits("DocumentManager")){
            connect(o,SIGNAL(documentCreated(Document*)),this,SLOT(created(Document*)));
            connect(o,SIGNAL(documentLoaded(Document*)),this,SLOT(loaded(Document*)));
            connect(o,SIGNAL(documentSaved(Document*)),this,SLOT(saved(Document*)));
            connect(o,SIGNAL(documentClosed(Document*)),this,SLOT(closed(Document*)));
            break;
        }
    }
    static NotebookIndex *of(QWidget *w){
        return w->findChild<NotebookIndex*>(Qt::FindDirectChildrenOnly);
    }
    static void checkSaveDialog(QWidget *w){
        if(!saving || !w->inherits("QFileDialog"))return;
        auto *dlg=static_cast<QFileDialog*>(w);
        if(dlg->acceptMode()!=QFileDialog::AcceptSave || dlg->parentWidget()!=saving->window())return;
        connect(dlg,&QFileDialog::accepted,dlg,[dlg]{
            if(!saving)return;
            QString path=dlg->selectedFiles().value(0);
            if(path.isEmpty())return;
            if(!path.endsWith(".snb",Qt::CaseInsensitive))path+=".snb";
            const auto book=Notebook::read(path);
            saveAs=book.path;
            // The host appends the extension after getSaveFileName returns.
            // Don't let that turn a new name into another open notebook.
            if(auto *other=findPaper(book);other && other!=saving)dlg->setResult(QDialog::Rejected);
        });
    }
    QWidget *find(const Notebook &book)const{
        for(const auto &e:entries)if(e.view && e.book.same(book))return e.view;
        return nullptr;
    }
    bool confirms(QWidget *v,const Notebook &book)const{
        for(const auto &e:entries)if(e.view==v)return book.matchesBundle(e.book);
        return false;
    }
    QString folder(QWidget *v)const{
        for(const auto &e:entries)if(e.view==v && e.book.validBundle &&
            e.book.matchesBundle(Notebook::read(e.book.path)))return e.book.path;
        return {};
    }
    bool save(QWidget *v,Notebook &book){
        if(saving || !selectPaper(v))return false;
        for(auto it=entries.cbegin();it!=entries.cend();++it)if(it->view==v){
            auto *doc=it.key();
            const int before=it->saves;
            if(it->book.validBundle && !it->book.matchesBundle(Notebook::read(it->book.path)))return false;
            // This is the file.save slot. The shared QAction would dispatch to
            // the last active window, which can change during a Save As dialog.
            QPointer<NotebookIndex> alive=this;
            QScopedValueRollback<QPointer<QWidget>> scope(saving,v);
            saveAs.clear();
            if(!QMetaObject::invokeMethod(win,"saveDocument",Qt::DirectConnection) || !alive)return false;
            const auto result=entries.value(doc);
            if(!result.view || result.view!=v || result.saves!=before+1 || !result.book.validBundle)return false;
            book=result.book;
            return !findPaper(book,win);
        }
        return false;
    }
};

static QWidget *findPaper(const Notebook &book,QWidget *except){
    for(auto *w:noteWindows())if(w!=except)
        if(auto *idx=NotebookIndex::of(w))if(auto *v=idx->find(book))return v;
    return nullptr;
}

static void activatePaper(QWidget *v){
    frontWindow(v->window());
    selectPaper(v);
}

// Some open paths bypass Launcher. Wait for TabManager::createTab to finish
// before discarding just the fresh, unedited duplicate. removeTabAt avoids the
// host's position-only autosave overwriting the notebook being edited.
static void resolveDuplicate(QWidget *original,QWidget *copy,QPointer<QWidget> prior){
    copy->setEnabled(false);
    QTimer::singleShot(0,qApp,[duplicate=QPointer<QWidget>(copy),original=QPointer<QWidget>(original),prior]{
        auto *copy=duplicate.data();
        if(!copy)return;
        copy->setEnabled(true);
        if(!original)return;
        auto *w=copy->window();
        const PaperTab tab(copy);
        if(!tab.bar || papersIn(w).size()<2 || tab.modified())return;
        auto *active=activePaper(w);
        const bool wasActive=active==copy;
        if(active && active->parentWidget()==tab.stack)
            QMetaObject::invokeMethod(w,"removeTabAt",Qt::DirectConnection,Q_ARG(int,tab.index));
        if(duplicate)QMetaObject::invokeMethod(tab.bar,"tabCloseRequested",Qt::DirectConnection,Q_ARG(int,tab.index));
        if(!duplicate && wasActive && prior)selectPaper(prior);
        if(original)activatePaper(original);
    });
}

#include "notebooks.moc"
