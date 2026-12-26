#pragma once
#include "routing.h"

static bool closePaper(QWidget *v){
    const PaperTab tab(v);
    if(!tab.bar || papersIn(v->window()).size()<2)return false;
    QPointer<QWidget> check=v;
    return QMetaObject::invokeMethod(tab.bar,"tabCloseRequested",Qt::DirectConnection,Q_ARG(int,tab.index)) && !check;
}

static bool closeNotebookWindow(QWidget *w){
    QPointer<QWidget> check=w;
    if(!w->testAttribute(Qt::WA_DeleteOnClose) || !w->close())return false;
    // close() schedules destruction. Finish releasing this DocumentManager
    // (and only this one) before opening any of its bundles elsewhere.
    if(check)QCoreApplication::sendPostedEvents(check,QEvent::DeferredDelete);
    return !check;
}

static QWidget *openPaper(const Notebook &book,QWidget *target,bool &safeToRetry){
    if(findPaper(book) || !book.matchesBundle(Notebook::read(book.path)))return nullptr;
    const auto before=noteWindows();
    LoadReceipt load;
    QScopedValueRollback<LoadReceipt*> guard(LoadReceipt::active,&load);
    if(!WindowRouter::open(target,book.path))return nullptr;
    if(auto *v=load.view.data()){
        auto *w=v->window();
        auto *idx=NotebookIndex::of(w);
        const PaperTab tab(v);
        if(tab.bar && idx && idx->confirms(v,book) && (target?w==target:!before.contains(w)))return v;
        // A viewport appeared but either its location or its identity failed
        // verification. Don't open a second copy on top of an uncertain first.
        safeToRetry=false;
        if(tab.bar && !tab.modified()){
            if(papersIn(w).size()>1)safeToRetry=closePaper(v);
            else if(!before.contains(w))safeToRetry=closeNotebookWindow(w);
        }
    }else{
        // A successful load without a corresponding viewport is ambiguous.
        if(load.doc)safeToRetry=false;
        if(!target)for(auto *w:noteWindows())
            if(!before.contains(w) && papersIn(w).isEmpty())safeToRetry=closeNotebookWindow(w);
    }
    return nullptr;
}

static void fitPaper(QWidget *v,int page){
    // The host finishes laying out the new viewport and restoring its camera
    // after createTab returns. Fit at the final window width, then go to the
    // zero-based page written by syncDocumentPosition. Keep canvas cameras.
    if(page<0)return;
    QTimer::singleShot(0,v,[v,page]{
        QMetaObject::invokeMethod(v,"zoomToWidth",Qt::DirectConnection);
        QMetaObject::invokeMethod(v,"scrollToPage",Qt::DirectConnection,Q_ARG(int,page));
    });
}

// restoreGeometry may clamp a tiled frame to the work area. Keep the exact
// client rectangle as well, including the offset of the invisible resize border.
struct WindowPlacement {
    QByteArray state;
    QRect client;
    explicit WindowPlacement(QWidget *w):state(w->saveGeometry()){
        if(!w->isMaximized() && !w->isFullScreen() && !w->isMinimized())client=w->geometry();
    }
    void restore(QWidget *w)const{
        w->restoreGeometry(state);
        if(client.isValid())w->setGeometry(client);
    }
};

class NoteTransfer {
    struct Item {
        QPointer<QWidget> view;
        Notebook book;
        bool safeToRetry=true;
    };
    QList<Item> items;
    QPointer<QWidget> source,target,original,prior;
    const bool joining,all;
    int dragged=0,selected=0;
    bool prepare(){
        if(items.isEmpty() || !WindowRouter::shelf() || !pinSingleInstance())return false;
        // Save the entire batch before closing even one tab. A cancelled Save
        // As in the middle must leave every original viewport in place.
        for(auto &item:items){
            if(!source || !item.view || item.view->window()!=source)return false;
            auto *index=NotebookIndex::of(source);
            if(!index || !index->save(item.view,item.book))return false;
        }
        if(!source || (joining && !target))return false;
        if(all && papersIn(source).size()!=items.size())return false;
        for(const auto &item:std::as_const(items)){
            const PaperTab tab(item.view);
            if(!tab.bar || item.view->window()!=source || tab.modified() ||
               findPaper(item.book)!=item.view || findPaper(item.book,source) ||
               !item.book.matchesBundle(Notebook::read(item.book.path)))return false;
        }
        return true;
    }
    void recover(const WindowPlacement &geometry){
        // A failure late in a whole-window merge also rolls back earlier tabs.
        // Never reopen a bundle until the other copy is known to be gone.
        bool restored=true;
        for(auto &item:items){
            if(!item.safeToRetry){restored=false;continue;}
            auto *v=findPaper(item.book);
            if(v && v->window()!=source){
                // An unrelated open can have arrived during a modal dialog.
                // Only undo tabs this transaction positively identified.
                const PaperTab tab(v);
                if(v!=item.view || v->window()!=target || !tab.bar || tab.modified() ||
                   !item.book.matchesBundle(Notebook::read(item.book.path)) || !closePaper(v)){
                    restored=false;continue;
                }
                v=nullptr;
            }
            if(!v)v=openPaper(item.book,source,item.safeToRetry);
            if(!v){restored=false;continue;}
            if(!source){source=v->window();geometry.restore(source);}
            item.view=v;
            fitPaper(v,item.book.page);
        }
        if(prior)selectPaper(prior);
        if(!original)original=items[selected].view;
        if(original)activatePaper(original);
        auto *w=source?source.data():target.data();
        toast(w,restored?QStringLiteral("未能移动，笔记已放回原窗口"):
                         QStringLiteral("未能全部恢复，请从书架重新打开已保存的笔记"),3200);
    }
public:
    NoteTransfer(QWidget *v,QWidget *to,bool whole):source(v->window()),target(to),
        original(activePaper(source)),prior(activePaper(to)),joining(to),
        all(whole || papersIn(source).size()==1){
        const auto views=whole?papersIn(source):QList<QWidget*>{v};
        for(auto *paper:views){
            if(paper==v)dragged=items.size();
            if(paper==original)selected=items.size();
            items.append(Item{paper,{}});
        }
    }
    QWidget *run(const WindowPlacement *before){
        const auto geometry=before?*before:WindowPlacement(source);
        const bool saved=prepare();
        const bool closed=saved && (all?closeNotebookWindow(source):closePaper(items[dragged].view));
        if(!closed){
            if(before && source)geometry.restore(source);
            if(original)activatePaper(original);
            toast(source,saved?QStringLiteral("未能关闭笔记，已取消移动"):
                               QStringLiteral("保存未完成，笔记留在原窗口"),1900);
            return nullptr;
        }
        for(auto &item:items){
            auto *v=(joining && !target)?nullptr:openPaper(item.book,target,item.safeToRetry);
            if(!v){recover(geometry);return nullptr;}
            target=v->window();item.view=v;
        }
        auto *v=items[dragged].view.data();
        if(!v){recover(geometry);return nullptr;}
        activatePaper(v);
        fitPaper(v,items[dragged].book.page);
        return target;
    }
};

static QWidget *transferNote(QWidget *note,QWidget *target,bool whole,const WindowPlacement *before=nullptr){
    static bool busy=false;
    if(busy || !PaperTab(note).bar || note->window()==target || (whole && !target)){
        if(before && note)before->restore(note->window());
        if(whole)toast(before && note?note->window():target,QStringLiteral("未能合并，笔记留在原窗口"));
        return nullptr;
    }
    QScopedValueRollback<bool> guard(busy,true);
    return NoteTransfer(note,target,whole).run(before);
}

static void mergeWindowsHere(QWidget *w){
    QPointer<QWidget> target=w,current=activePaper(w);
    if(!current || QApplication::activeModalWidget() || QApplication::activePopupWidget())return;
    // A save dialog can change the window list. Commit one source at a time,
    // leaving the receiver's existing viewports (including undo history) intact.
    const auto sources=openWindows;
    if(sources.size()<2)return;
    const bool full=target->isFullScreen();
    for(const auto &source:sources){
        if(!source || source==target)continue;
        if(!target || !current)return;
        // Switching panes uses actions dispatched to the active MainWindow.
        if(tabBars(source).size()>1)frontWindow(source);
        auto *note=activePaper(source);
        if(!note){
            toast(target,QStringLiteral("无法读取笔记，已停止合并"));
            return;
        }
        const bool merged=transferNote(note,target,true);
        // The host prioritizes maximized when both window state bits are set.
        if(target && full && !target->isFullScreen())target->showFullScreen();
        if(!merged || !current)return;
        selectPaper(current);
    }
    if(!target || !current)return;
    if(!full)target->showMaximized();
    activatePaper(current);
}
