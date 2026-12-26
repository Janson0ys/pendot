#pragma once
#include <QAbstractNativeEventFilter>
#include <optional>
#include <utility>

class WindowMove;
static WindowMove &windowMove();

// A grey-bar drag can hand off to the native caption loop after restoring
// and moving the window. Both paths must use the placement from before that.
class WindowMove final:public QAbstractNativeEventFilter {
    struct Drag {
        QPointer<QWidget> source;
        WindowPlacement before;
        QList<QPointer<QWidget>> tiled;
        QPointer<DropLayer> layer;
        QPoint grabbed;
        QRect entered;
        HWND native=nullptr;
        bool handoff=false,moved=false,previewQueued=false,cancelled=false;
        Drag(QWidget *w,QPoint p):source(w),before(w),grabbed(p){
            const WorkArea area(w->screen());
            const auto own=area.bounds(w);
            for(auto *other:noteWindows())
                if(other!=w && other->isVisible() && !other->isMinimized() &&
                   area.tiled(own,area.bounds(other)))tiled<<other;
        }
        // A half-screen window can sit on top of the other one's bar, so a
        // shaky click on its caption must not count as carrying it there.
        QWidget *under()const{
            const QPoint p=QCursor::pos();
            return (p-grabbed).manhattanLength()<24?nullptr:WorkArea::mergeTarget(source,p);
        }
        void dismiss(){
            if(layer){layer->hide();layer->deleteLater();layer=nullptr;}
        }
    };
    std::optional<Drag> drag;
    HHOOK hook=nullptr;
    WPARAM generation=0;
    const UINT expireHandoff=RegisterWindowMessageW(L"PenDot.WindowMove.ExpireHandoff");

    void unhook(){
        if(hook){UnhookWindowsHookEx(hook);hook=nullptr;}
    }
    void discard(){
        unhook();
        // Hiding the preview sends another Hide event through Watcher.
        if(auto old=std::exchange(drag,std::nullopt))old->dismiss();
    }
    // Qt 6.12 forwards ENTER and EXIT but can skip WM_MOVING. Neither a
    // position change (left/top resize) nor a size change (unsnap) tells us
    // which operation Windows is performing. Observe only the real move.
    static LRESULT CALLBACK observe(int code,WPARAM wp,LPARAM lp){
        if(code>=0){
            const auto &m=*reinterpret_cast<const CWPSTRUCT*>(lp);
            if(m.message==WM_MOVING)windowMove().moving(m.hwnd);
        }
        return CallNextHookEx(nullptr,code,wp,lp);
    }
    void moving(HWND hwnd){
        if(!drag || drag->native!=hwnd || !drag->source || drag->cancelled || drag->previewQueued)return;
        drag->moved=drag->previewQueued=true;
        // Keep painting and window creation out of the hook. Coalesce samples
        // in the modal loop, and never deliver one to a subsequent drag.
        QTimer::singleShot(0,drag->source,[this,id=generation]{
            if(!drag || generation!=id || drag->cancelled)return;
            drag->previewQueued=false;
            follow(drag->source);
        });
    }
public:
    ~WindowMove()override{unhook();}
    void shutdown(){
        qApp->removeNativeEventFilter(this);
        discard();
    }
    void windowGone(QObject *obj){
        // A pending marker is lost if its HWND is destroyed or replaced.
        if(drag && (drag->native || drag->handoff) && (!drag->source || drag->source==obj))discard();
    }
    void begin(QWidget *w,QPoint grabbed){
        discard();
        ++generation;
        if(noteWindows().size()>1)drag.emplace(w,grabbed);
    }
    bool startSystemMove(QWidget *w){
        const auto id=generation;
        if(drag && drag->source==w)drag->handoff=true;
        const bool started=w->windowHandle()->startSystemMove();
        if(drag && generation==id && drag->handoff){
            // Qt posts the native move request. Put a marker behind it on the
            // same queue: if ENTER never consumed this handoff, forget it.
            if(!started)drag->handoff=false;
            else if(!expireHandoff || !PostMessageW(reinterpret_cast<HWND>(w->internalWinId()),expireHandoff,id,0))
                discard();
        }
        return started;
    }
    void follow(QWidget *w){
        if(!drag || drag->source!=w || drag->cancelled)return;
        drag->moved=true;
        auto *target=drag->under();
        if(!target){drag->dismiss();return;}
        if(!drag->layer)drag->layer=new DropLayer(w);
        drag->layer->previewJoin(target,QGuiApplication::screenAt(QCursor::pos()));
    }
    void finish(QWidget *w,bool cancel=false){
        if(!drag || drag->source!=w)return;
        unhook();
        auto d=std::move(*drag);
        drag.reset();
        const QPointer<QWidget> preview=d.layer?d.layer->hot.target:nullptr;
        d.dismiss();
        if(!d.moved)return;   // resizing also generates ENTER/EXITSIZEMOVE
        if(cancel || d.cancelled){
            QTimer::singleShot(0,w,[w,before=d.before]{before.restore(w);});
            return;
        }
        // Recheck at release, before another message can move the cursor or
        // change the Z order. Never close a window inside its own native loop.
        // A quick release can beat the last queued preview.
        const QPointer<QWidget> target=d.under();
        const bool join=target && (d.previewQueued || target==preview);
        if(!join && !d.native)return;
        QTimer::singleShot(40,qApp,[source=d.source,target,before=d.before,maximize=d.tiled.contains(target),
                                    join,entered=d.native?d.entered:QRect{}]{
            if(!source)return;
            // Windows consumes Esc itself and puts the frame back. Only now is
            // that certain: without live dragging it moves after EXITSIZEMOVE.
            if(source->geometry()==entered){before.restore(source);return;}
            if(!join)return;
            auto *note=activePaper(source);
            if(!note || !target || !target->isVisible() || target->isMinimized() ||
               !source->isVisible() || QApplication::activePopupWidget() || QApplication::activeModalWidget()){
                before.restore(source);
                toast(source,QStringLiteral("未能合并，笔记留在原窗口"));
                return;
            }
            if(transferNote(note,target,true,&before) && maximize)target->showMaximized();
        });
    }
    bool nativeEventFilter(const QByteArray &,void *message,qintptr *)override{
        const auto &m=*static_cast<MSG*>(message);
        if(expireHandoff && m.message==expireHandoff){
            if(drag && drag->handoff && m.wParam==generation)discard();
        }else if(m.message==WM_ENTERSIZEMOVE){
            auto *w=QWidget::find(reinterpret_cast<WId>(m.hwnd));
            if(!w || !w->inherits("MainWindow"))return false;
            if(!drag || drag->source!=w || !drag->handoff)begin(w,QCursor::pos());
            if(drag){
                drag->handoff=false;
                drag->native=m.hwnd;
                drag->entered=w->geometry();
                hook=SetWindowsHookExW(WH_CALLWNDPROC,observe,nullptr,GetCurrentThreadId());
            }
        }else if(drag && drag->native && drag->native==m.hwnd){
            auto *w=drag->source.data();
            if(!w || m.message==WM_DESTROY || m.message==WM_NCDESTROY)discard();
            else if(m.message==WM_MOVING)moving(m.hwnd);
            else if(m.message==WM_CANCELMODE || (m.message==WM_KEYDOWN && m.wParam==VK_ESCAPE)){
                unhook();
                drag->cancelled=true;
                drag->dismiss();
            }else if(m.message==WM_EXITSIZEMOVE)finish(w,GetAsyncKeyState(VK_ESCAPE)&0x8000);
        }
        return false;
    }
};

static WindowMove &windowMove(){
    static WindowMove filter;
    return filter;
}
