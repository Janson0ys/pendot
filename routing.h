#pragma once
#include "notebooks.h"
#include <private/qmetaobject_p.h>

// Launcher calls findExistingMainWindow() at the very start of its direct
// signal handler. Narrow that one lookup without hiding or reparenting any
// windows. Release the flags on the first event (including construction of a
// new window or dialog), with signal return as the no-event fallback.
class WindowRouter {
    struct Mask {QPointer<QWidget> window;Qt::WindowFlags flags;};
    static inline QList<Mask> masked;
    static inline QPointer<QWidget> launcher,lastActive,owner,destination,back;
    static inline QList<QPointer<QWidget>> hidden;
    static inline Qt::WindowStates ownerState;
    static inline QRect ownerRect;
    static inline bool internal=false,exiting=false;
    static inline QBasicAtomicPointer<QSignalSpyCallbackSet> previous=nullptr;
    static void restoreFlags(){
        for(const auto &m:std::as_const(masked))if(m.window)m.window->overrideWindowFlags(m.flags);
        masked.clear();
    }
    static void route(QWidget *to){
        restoreFlags();
        for(auto *w:QApplication::topLevelWidgets())if(w!=to && w->inherits("MainWindow")){
            const auto flags=w->windowFlags();
            masked.append({w,flags});
            w->overrideWindowFlags(flags & ~Qt::WindowType_Mask);
        }
    }
    static void redirect(QWidget *v){
        if(launcher && launcher->isVisible())destination=v->window();
        QTimer::singleShot(0,v,[v]{activatePaper(v);});
    }
    static void begin(QObject *caller,int index,void **args){
        if(auto *p=previous.loadAcquire();p && p->signal_begin_callback)p->signal_begin_callback(caller,index,args);
        if(!QThread::isMainThread())return;
        if(caller==launcher || caller==back){
            if(internal)return;
            const auto name=QMetaObjectPrivate::signal(caller->metaObject(),index).name();
            QWidget *to=nullptr;
            if(caller==back){
                if(name=="clicked")to=owner;
            }else if(name=="notebookSelected" && args && args[1]){
                const auto book=Notebook::read(*static_cast<const QString*>(args[1]));
                auto *v=findPaper(book);
                to=v?v->window():owner.data();
            }else if(name=="returnToMainWindowRequested" || name=="createNewPaged" ||
                     name=="createNewEdgeless" || name=="openPdfRequested" || name=="openNotebookRequested"){
                to=owner;
            }
            if(to){
                destination=to;
                route(to);
            }
            return;
        }
        // The Windows single-instance protocol is one UTF-8 path per socket.
        // Consume only a known duplicate before the host can queue a second load.
        static const int read=QMetaObjectPrivate::signalIndex(QMetaMethod::fromSignal(&QIODevice::readyRead));
        static const int accepted=QMetaObjectPrivate::signalIndex(QMetaMethod::fromSignal(&QDialog::accepted));
        if(index==read && caller->inherits("QLocalSocket") && caller->parent() && caller->parent()->inherits("MainWindow")){
            auto *socket=static_cast<QIODevice*>(caller);
            const auto data=socket->peek(socket->bytesAvailable());
            if(auto *v=findPaper(Notebook::read(QString::fromUtf8(data)))){
                socket->read(data.size());
                redirect(v);
            }
        }else if(index==accepted && caller->inherits("QFileDialog")){
            auto *dlg=static_cast<QFileDialog*>(caller);
            if(dlg->acceptMode()!=QFileDialog::AcceptOpen || dlg->fileMode()!=QFileDialog::Directory ||
               !dlg->testOption(QFileDialog::DontResolveSymlinks) || !dlg->parentWidget() ||
               !dlg->parentWidget()->window()->inherits("MainWindow"))return;
            if(auto *v=findPaper(Notebook::read(dlg->selectedFiles().value(0)))){
                dlg->setResult(QDialog::Rejected);
                redirect(v);
            }
        }
    }
    static void end(QObject *caller,int index){
        if(QThread::isMainThread() && !masked.isEmpty() && (caller==launcher || caller==back))restoreFlags();
        if(auto *p=previous.loadAcquire();p && p->signal_end_callback)p->signal_end_callback(caller,index);
    }
    static void updateHook(){
        const auto windows=noteWindows();
        if(!exiting)Theme::mergeButtons(windows);
        auto *current=qt_signal_spy_callback_set.loadAcquire();
        // Signals may still be finishing on a worker when the window count
        // changes. Keep the callback table alive and immutable across installs.
        static QSignalSpyCallbackSet spy{
            begin,[](QObject *o,int i,void **args){
                if(auto *p=previous.loadAcquire();p && p->slot_begin_callback)p->slot_begin_callback(o,i,args);
            },end,[](QObject *o,int i){
                if(auto *p=previous.loadAcquire();p && p->slot_end_callback)p->slot_end_callback(o,i);
            }
        };
        if(!exiting && windows.size()>1){
            if(current==&spy)return;
            previous.storeRelease(current);
            qt_register_signal_spy_callbacks(&spy);
        }else if(current==&spy)qt_register_signal_spy_callbacks(previous.loadAcquire());
    }
    static void shelfShown(QWidget *w){
        launcher=w;
        if(noteWindows().size()<2)return;
        owner=lastActive;destination=owner;
        if(auto *nav=w->findChild<QWidget*>("LauncherNavSidebar"))
            if(nav->layout() && nav->layout()->count())back=nav->layout()->itemAt(0)->widget();
        if(owner){
            ownerState=owner->windowState() & ~Qt::WindowActive;
            ownerRect=owner->geometry();
        }
    }
    static void shelfHidden(){
        if(!owner && hidden.isEmpty())return;
        // Showing a previously hidden window can itself change the active
        // window. Restore all of them before handing focus to the chosen one.
        const auto to=destination?destination:owner;
        for(const auto &w:std::as_const(hidden))if(w && w->isHidden())w->show();
        hidden.clear();
        if(owner && owner->isVisible()){
            owner->setWindowState(ownerState);
            if(!ownerState && ownerRect.isValid())owner->setGeometry(ownerRect);
        }
        owner=nullptr;destination=nullptr;back=nullptr;
        if(to)frontWindow(to);
    }
    static bool filterDrop(QWidget *w,QDropEvent *drop){
        if(!drop->mimeData() || !drop->mimeData()->hasUrls())return false;
        QList<QUrl> keep;
        QPointer<QWidget> existing;
        for(const auto &url:drop->mimeData()->urls()){
            auto *v=url.isLocalFile()?findPaper(Notebook::read(url.toLocalFile()),w):nullptr;
            if(v)existing=v;else keep<<url;
        }
        if(!existing)return false;
        if(!keep.isEmpty()){
            QMimeData data;data.setUrls(keep);
            QDropEvent filtered(drop->position(),drop->possibleActions(),&data,drop->buttons(),drop->modifiers());
            QCoreApplication::sendEvent(w,&filtered);
        }
        drop->acceptProposedAction();
        if(existing)redirect(existing);
        return true;
    }
public:
    static void shutdown(){
        exiting=true;
        restoreFlags();
        updateHook();
    }
    static QWidget *shelf(){
        if(!launcher)for(auto *w:QApplication::topLevelWidgets())if(w->inherits("Launcher")){launcher=w;break;}
        return launcher;
    }
    static bool open(QWidget *where,const QString &path){
        auto *l=shelf();
        if(!l || internal)return false;
        QScopedValueRollback<bool> guard(internal,true),creating(creatingNoteWindow,!where);
        route(where);
        const bool ok=QMetaObject::invokeMethod(l,"notebookSelected",Qt::DirectConnection,Q_ARG(QString,path));
        restoreFlags();
        return ok;
    }
    static bool watch(QObject *obj,QEvent *e){
        if(!masked.isEmpty())restoreFlags();
        const auto type=e->type();
        if((type!=QEvent::Show && type!=QEvent::Hide && type!=QEvent::WindowActivate &&
            type!=QEvent::Drop && type!=QEvent::Close) || !obj->isWidgetType())return false;
        auto *w=static_cast<QWidget*>(obj);
        if(type==QEvent::Show)NotebookIndex::checkSaveDialog(w);
        if(w->inherits("Launcher")){
            if(type==QEvent::Show)shelfShown(w);
            if(type==QEvent::Hide)shelfHidden();
            // The stock close handler deletes the app's sole Launcher and
            // closes an arbitrary MainWindow. Keep the shelf for the survivors.
            if(type==QEvent::Close && w->isVisible() && noteWindows().size()>1 && !exiting &&
               !qApp->isSavingSession() && !QCoreApplication::closingDown()){
                e->ignore();
                QMetaObject::invokeMethod(w,"returnToMainWindowRequested",Qt::DirectConnection);
                return true;
            }
        }else if(w->inherits("MainWindow")){
            if(type==QEvent::Drop && noteWindows().size()>1)return filterDrop(w,static_cast<QDropEvent*>(e));
            if(type==QEvent::Show && !openWindows.contains(w)){
                openWindows<<w;
                new NotebookIndex(w);
                QObject::connect(w,&QObject::destroyed,qApp,[w]{
                    openWindows.removeIf([w](const auto &p){return !p || p==w;});
                    updateHook();
                });
                updateHook();
            }
            if(type==QEvent::WindowActivate)lastActive=w;
            if(type==QEvent::Hide && launcher && launcher->isVisible() && noteWindows().size()>1){
                if(hidden.isEmpty() && owner!=w){
                    owner=w;destination=w;ownerState=w->windowState();ownerRect=w->geometry();
                }
                if(!hidden.contains(w))hidden<<w;
            }
        }
        return false;
    }
};
