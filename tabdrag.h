#pragma once
#include "windowlayout.h"

static QWidget *tabPaper(QTabBar *bar,int i){
    auto *w=bar->window();
    auto *split=paperSplitter(w);
    const int side=tabBars(w).indexOf(bar);
    if(!split || side<0 || i<0)return nullptr;
    // A former right pane may still be waiting for deferred deletion.
    auto *stack=qobject_cast<QStackedWidget*>(split->widget(side?split->count()-1:0));
    return stack?stack->widget(i):nullptr;
}

enum class Drop {None,Left,Right,Join,Whole};
struct DropSpot {
    Drop where=Drop::None;
    int cut=0,cell=-1;   // global divider, layout button (-1 outside the strip)
    QPointer<QWidget> target{};
    bool operator==(const DropSpot&)const=default;
    QRect half(QRect work,bool other=false)const{
        if((where==Drop::Left)!=other)work.setRight(cut-1);
        else work.setLeft(cut);
        return work;
    }
    static void tileExisting(const WorkArea &area,QWidget *win,const QRect &slot){
        // Resizing can change currentPageChanged before zoomToWidth runs.
        // Snapshot both visible panes, leaving background tabs untouched.
        QList<QPair<QPointer<QWidget>,int>> pages;
        for(auto *bar:tabBars(win))if(auto *v=tabPaper(bar,bar->currentIndex()))
            pages.append({v,Selection::of(v)->pageIndex()});
        area.place(win,slot);
        for(const auto &[v,page]:std::as_const(pages))if(v)QTimer::singleShot(0,v,[v,page]{
            if(!v || !v->isVisible())return;
            QMetaObject::invokeMethod(v,"zoomToWidth",Qt::DirectConnection);
            if(page>=0 && Selection::of(v)->pageIndex()!=page)
                QMetaObject::invokeMethod(v,"scrollToPage",Qt::DirectConnection,Q_ARG(int,page));
        });
    }
    void apply(QWidget *note,QPointer<QScreen> screen)const{
        QPointer<QWidget> source=note->window();
        if(!screen || !source->isVisible() || !source->inherits("MainWindow") ||
           QApplication::activePopupWidget() || QApplication::activeModalWidget())return;
        int count=0;
        for(auto *bar:tabBars(source))count+=bar->count();
        if(count<1)return;
        const WorkArea area(screen);
        const bool join=where==Drop::Whole || where==Drop::Join;
        bool maximize=false;
        QList<QPointer<QWidget>> aside;
        if(join){
            if(!target || target==source || !noteWindows().contains(target)){
                toast(source,QStringLiteral("目标窗口已关闭，笔记仍在原窗口"));
                return;
            }
            maximize=where==Drop::Whole || (count==1 && area.tiled(area.bounds(source),area.bounds(target)));
        }else{
            for(auto *w:noteWindows()){
                if(!w->isVisible() || w->isMinimized() || (w==source && count==1))continue;
                if((cell>=0 && w==source) || area.bounds(w).intersects(half(area.work)))aside<<w;
            }
        }
        // A save dialog can run a nested event loop, and the source may be
        // destroyed during a join. Only lay out windows after a verified move.
        const bool moveOnly=!join && count==1;
        QPointer<QWidget> front=moveOnly?source.data():transferNote(note,target,where==Drop::Whole);
        if(!front)return;
        if(!join){
            for(auto &w:aside)if(w && w!=front && w->isVisible())tileExisting(area,w,half(area.work,true));
            if(moveOnly)tileExisting(area,front,half(area.work));
            else area.place(front,half(area.work));   // transferNote restores this new viewport's page
        }else if(maximize){
            if(front->isFullScreen() || front->isMinimized())front->showNormal();
            if(screen && front->screen()!=screen)area.place(front,area.work.adjusted(48,48,-48,-48));
            front->showMaximized();
        }
        front->raise();front->activateWindow();
        if(moveOnly)note->setFocus(Qt::OtherFocusReason);
    }
};

// A non-activating, input-transparent tool window. Keep window rectangles in
// Qt global coordinates; painting and invalidation use local coordinates.
class DropLayer final:public QWidget {
    struct Cell{QRect r;DropSpot spot;};
    struct Peer{QPointer<QWidget> win;QRect bounds;};
    QString name,other;
    QRect own,header,panel;
    int leftCut=0,rightCut=0;
    QList<Cell> cells;
    QList<Peer> peers;
    Look look;
    QPoint at;
    static QString label(QWidget *w,QWidget *exclude=nullptr){
        QWidget *active=activePaper(w);
        QString fallback;
        for(auto *bar:tabBars(w)){
            int skip=-1;
            if(auto *v=tabPaper(bar,0)){
                auto *stack=qobject_cast<QStackedWidget*>(v->parentWidget());
                if(exclude)skip=stack->indexOf(exclude);
                if(active && active!=exclude && stack->currentWidget()==active)return tabTitle(bar,bar->currentIndex());
            }
            const int next=skip>=0?qMin(skip+1,bar->count()-1):bar->currentIndex();
            const int i=next==skip?next-1:next;
            if(i>=0 && fallback.isEmpty())fallback=tabTitle(bar,i);
        }
        return fallback;
    }
    void layoutOn(QScreen *s){
        monitor=s;
        const WorkArea area(s);
        setScreen(s);setGeometry(area.work);
        auto *win=parentWidget();
        own=area.bounds(win);
        leftCut=area.divider(own,true);rightCut=area.divider(own,false);
        peers.clear();cells.clear();
        for(auto *w:noteWindows())if(w!=win){
            const QRect bounds=w->isVisible() && !w->isMinimized()?area.bounds(w):QRect{};
            peers<<Peer{w,bounds};
        }
        // Prefer a second notebook on this monitor for the whole-window button.
        std::stable_sort(peers.begin(),peers.end(),[&](const Peer &a,const Peer &b){
            auto score=[&](const Peer &p){return p.bounds.intersects(area.work)?2:p.bounds.isValid()?1:0;};
            return score(a)>score(b);
        });
        QList<double> layouts{1/2.,2/3.,1/3.};
        if(!peers.isEmpty())layouts<<1;
        const int n=layouts.size(),gap=16,pad=14,w=qMin(128,(width()-24-2*pad-gap*(n-1))/n),h=74;
        panel=QRect(0,0,w*n+gap*(n-1)+2*pad,h+2*pad);
        panel.moveTopLeft({rect().center().x()-panel.width()/2,10});
        for(int i=0;i<n;++i){
            const QRect t(panel.left()+pad+i*(w+gap),panel.top()+pad,w,h);
            const int id=cells.size(),x=qRound(w*layouts[i]),cut=area.work.left()+qRound(width()*layouts[i]);
            if(layouts[i]==1){cells<<Cell{t,{Drop::Whole,0,id,peers.first().win}};continue;}
            cells<<Cell{t.adjusted(0,0,x-w-3,0),{Drop::Left,cut,id}}
                 <<Cell{t.adjusted(x+3,0,0,0),{Drop::Right,cut,id+1}};
        }
        hot={};update();
    }
    QRect chip()const{
        const int w=qMin(260,fontMetrics().horizontalAdvance(name)+34);
        QRect r(at+QPoint(14,16),QSize(w,34));
        if(r.right()>width()-6)r.moveRight(at.x()-10);
        if(r.bottom()>height()-6)r.moveBottom(at.y()-10);
        return r;
    }
    DropSpot zone(QPoint p)const{
        if(panel.adjusted(-6,-6,6,12).contains(at)){   // nearest cell wins between buttons
            const Cell *best=nullptr;int least=INT_MAX;
            for(const auto &c:cells){
                const int d=at.x()<c.r.left()?c.r.left()-at.x():at.x()>c.r.right()?at.x()-c.r.right():0;
                if(d<least){least=d;best=&c;}
            }
            return best->spot;
        }
        auto *hit=WorkArea::windowAt(monitor,p);
        if(hit==parentWidget()){
            if(header.contains(p))return {};
            const bool edge=at.x()<width()/4 || at.x()>=width()*3/4;
            if(!edge || own.width()<=width()*3/4)return {};
        }else if(hit){
            for(const auto &peer:peers)if(peer.win==hit)return {Drop::Join,0,-1,hit};
        }
        const bool left=at.x()<width()/2;
        return {left?Drop::Left:Drop::Right,left?leftCut:rightCut};
    }
    QString beside(const QRect &dest)const{
        if(!other.isEmpty() && (hot.cell>=0 || dest.intersects(own)))return other;
        for(const auto &p:peers)if(p.win && dest.intersects(p.bounds))return label(p.win);
        return {};
    }
public:
    QPointer<QScreen> monitor;
    DropSpot hot;
    explicit DropLayer(QWidget *win):
        QWidget(win,Qt::Tool|Qt::FramelessWindowHint|Qt::WindowStaysOnTopHint|Qt::NoDropShadowWindowHint|
                    Qt::WindowDoesNotAcceptFocus|Qt::WindowTransparentForInput),
        look(Look::of(win)){
        setObjectName("PenDotDrop");
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_ShowWithoutActivating);
        QFont f("Microsoft YaHei UI");f.setPixelSize(14);setFont(f);
        for(auto *w:noteWindows())if(auto *bar=w->findChild<DrawBar*>("PenDotShapeBar",Qt::FindDirectChildrenOnly))bar->yieldTo(this);
    }
    DropLayer(QWidget *win,QWidget *note,QPoint p):DropLayer(win){
        name=label(win);other=label(win,note);
        header=WorkArea::header(win);
        follow(p);
        show();
    }
    void previewJoin(QWidget *target,QScreen *screen){
        if(isVisible() && hot.target==target && monitor==screen)return;
        hot={Drop::Join,0,-1,target};
        monitor=screen;
        const WorkArea area(screen);
        setScreen(screen);
        setGeometry(area.bounds(target).intersected(area.work));
        show();update();
    }
    void follow(QPoint p){
        auto *s=QGuiApplication::screenAt(p);
        if(!s)s=monitor?monitor.data():parentWidget()->screen();
        if(s!=monitor)layoutOn(s);
        const QRect old=hot.where==Drop::None?chip():QRect{};
        at=p-geometry().topLeft();
        const DropSpot now=zone(p);
        if(!(now==hot)){hot=now;update();}
        else if(hot.where==Drop::None)update(QRegion(old.adjusted(-2,-2,2,2))+chip().adjusted(-2,-2,2,2));
    }
protected:
    void paintEvent(QPaintEvent*)override{
        const QColor blue(26,115,232),bg=look.dark()?QColor(0x2b2c2f):QColor(Qt::white);
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        QFont big=font();big.setPixelSize(20);big.setWeight(QFont::DemiBold);
        const QFontMetrics fm(big);
        auto preview=[&](const QRect &bounds,const QString &title,bool target,const QString &prefix={}){
            const QRect visible=bounds.intersected(geometry()).translated(-geometry().topLeft());
            if(visible.isEmpty())return;
            const QRect r=visible.adjusted(5,5,-5,-5);
            p.setPen(target?QPen(blue,3):QPen(QColor(0x9aa0a6),2,Qt::SolidLine));
            p.setBrush(target?QColor(26,115,232,50):QColor(90,90,96,46));
            if(!r.isEmpty())p.drawRoundedRect(r,10,10);
            const int available=qMax(0,r.width()-34-fm.horizontalAdvance(prefix));
            const QString text=prefix+fm.elidedText(title,Qt::ElideMiddle,available);
            if(text.isEmpty())return;
            QRect label(0,0,fm.horizontalAdvance(text)+34,fm.height()+14);
            label.moveCenter(visible.center());
            // A window spanning monitors may expose less than the prefix here.
            label.moveLeft(qBound(0,label.left(),qMax(0,width()-label.width())));
            label.moveTop(qBound(0,label.top(),qMax(0,height()-label.height())));
            p.setPen(QPen(target?look.accent:look.line,1));p.setBrush(bg);
            p.drawRoundedRect(QRectF(label).adjusted(.5,.5,-.5,-.5),8,8);
            p.setFont(big);p.setPen(target?look.accent:look.quiet);
            p.drawText(label,Qt::AlignCenter,text);
        };
        if(hot.where==Drop::Whole){
            preview(geometry(),QStringLiteral("合成一个窗口"),true);
        }else if(hot.where==Drop::Join){
            if(monitor && hot.target)
                preview(WorkArea(monitor).bounds(hot.target),label(hot.target),true,QStringLiteral("合到 "));
        }else if(hot.where==Drop::Left || hot.where==Drop::Right){
            const QRect dest=hot.half(geometry());
            preview(dest,name,true);
            const QString next=beside(dest);
            if(!next.isEmpty())preview(hot.half(geometry(),true),next,false);
        }
        if(panel.isEmpty())return;   // moving a window only shows the join preview
        p.setPen(QPen(look.line,1));p.setBrush(bg);
        p.drawRoundedRect(QRectF(panel).adjusted(.5,.5,-.5,-.5),18,18);
        for(const auto &c:cells){
            const bool on=c.spot==hot;
            p.setPen(Qt::NoPen);p.setBrush(on?blue:look.dark()?QColor(0x45474d):look.bar);
            p.drawRoundedRect(c.r,4,4);
        }
        if(hot.where!=Drop::None)return;
        const QRect c=chip();
        p.setPen(Qt::NoPen);p.setBrush(QColor(41,41,43));p.drawRoundedRect(c,8,8);
        p.setFont(font());p.setPen(Qt::white);
        p.drawText(c.adjusted(12,0,-12,0),Qt::AlignCenter,fontMetrics().elidedText(name,Qt::ElideRight,c.width()-24));
    }
};

#include "windowmove.h"

class TabDrag final:public QObject {
    static constexpr int SLACK=14;
    QWidget *handle;
    QTabBar *bar;
    QPushButton *title;
    QPointer<QWidget> note;
    QPointer<DropLayer> layer;
    QPoint from,anchor,nextPosition;
    QTimer hold;
    QElapsedTimer penUp;
    bool down=false,pen=false,moved=false,moveQueued=false;
    static inline QPointer<TabDrag> held;
    static inline QElapsedTimer finished;

    bool press(QPoint p,bool stylus){
        auto *w=handle->window();
        const auto local=handle->mapFromGlobal(p);
        if(handle->childAt(local) || QApplication::activePopupWidget() || QApplication::activeModalWidget())return false;
        if(held)held->stop();
        from=p;pen=stylus;moved=false;
        if(bar){
            const int i=bar->tabAt(local);
            note=tabPaper(bar,i);
            if(!note)return false;
            // Own the press (including its promoted mouse copy), so the
            // native 500 ms menu can't interrupt a long hold at 400 ms.
            bar->setCurrentIndex(i);
            paneReady(note);
            hold.start();
        }else if(title){
            note=activePaper(w);
            if(!note)return false;
            title->setDown(true);
        }else anchor=p-w->pos();
        held=this;down=true;
        return true;
    }
    void lift(QPoint p){
        hold.stop();
        if(QApplication::activePopupWidget() || QApplication::activeModalWidget() || !note){stop();return;}
        if(title)title->setDown(false);
        layer=new DropLayer(handle->window(),note,p);
    }
    void dragWindow(QPoint p){
        auto *w=handle->window();
        if(!moved){
            moved=true;
            windowMove().begin(w,from);
            if(w->isFullScreen() || w->isMaximized()){
                const double fraction=double(anchor.x())/qMax(1,w->width());
                w->showNormal();
                const QSize available=w->screen()->availableSize();
                if(w->width()>=available.width() || w->height()>=available.height())
                    w->resize(w->size().boundedTo(available*.8));
                anchor={qRound(fraction*w->width()),handle->height()/2};
            }
            // Windows gets the real caption-drag loop, including Snap. Some
            // pen drivers only deliver tablet events without a mouse button.
            INPUT_MESSAGE_SOURCE input{};
            const bool native=(GetAsyncKeyState(VK_LBUTTON)&0x8000) ||
                              (GetCurrentInputMessageSource(&input) && input.deviceType==IMDT_PEN);
            if(native && w->windowHandle()){
                w->move(p-anchor);
                if(windowMove().startSystemMove(w)){stop(false);return;}
            }
        }
        windowMove().follow(w);
        // Coalesce tablet samples delivered together before moving their receiver.
        nextPosition=p-anchor;
        if(moveQueued)return;
        moveQueued=true;
        QTimer::singleShot(0,this,[this]{
            moveQueued=false;
            if(down && moved)handle->window()->move(nextPosition);
        });
    }
    void move(QPoint p){
        if(!down || (!moved && (p-from).manhattanLength()<SLACK))return;
        if(!bar && !title){dragWindow(p);return;}
        moved=true;
        if(!layer)lift(p);
        else layer->follow(p);
    }
    void release(QPoint p){
        move(p);
        if(!down)return;
        if(!bar && !title){
            if(moved){
                auto *w=handle->window();
                w->move(nextPosition);
                windowMove().finish(w);
            }
            stop(false);
            return;
        }
        const bool lifted=layer;
        const auto spot=lifted?layer->hot:DropSpot{};
        QPointer<QScreen> screen=lifted?layer->monitor.data():nullptr;
        QPointer<QWidget> win=handle->window(),n=note;
        stop();
        if(!lifted){
            if(title && !moved && title->rect().contains(title->mapFromGlobal(p)))title->click();
            return;
        }
        finished.start();
        if(!moved && bar){
            // A stationary long press still opens SpeedyNote's split menu.
            QTimer::singleShot(0,bar,[b=bar,at=from]{
                QContextMenuEvent e(QContextMenuEvent::Mouse,b->mapFromGlobal(at),at);
                QApplication::sendEvent(b,&e);
            });
        }else if(spot.where!=Drop::None){
            // Let any promoted release reach the old window before closing it.
            QTimer::singleShot(40,qApp,[win,n,screen,spot]{
                if(win && n && n->window()==win && screen)spot.apply(n,screen);
            });
        }
    }
    void stop(bool cancelMove=true){
        if(cancelMove && down && moved && !bar && !title)windowMove().finish(handle->window(),true);
        if(pen && down)penUp.start();
        down=false;hold.stop();
        if(title)title->setDown(false);
        if(layer){layer->hide();layer->deleteLater();layer=nullptr;}
        if(held==this)held=nullptr;
    }
    explicit TabDrag(QWidget *w):QObject(w),handle(w),bar(qobject_cast<QTabBar*>(w)),title(qobject_cast<QPushButton*>(w)){
        setObjectName("PenDotTabDrag");
        hold.setSingleShot(true);hold.setInterval(400);
        connect(&hold,&QTimer::timeout,this,[this]{if(down && !layer)lift(from);});
        w->installEventFilter(this);
    }
public:
    static void install(QWidget *w){
        if(!w || !w->inherits("MainWindow"))return;
        auto attach=[](QWidget *part){
            if(!part->findChild<QObject*>("PenDotTabDrag",Qt::FindDirectChildrenOnly))new TabDrag(part);
        };
        for(auto *b:w->findChildren<QTabBar*>())if(b->inherits("TabBar"))attach(b);
        if(auto *nav=part(w,"NavigationBar")){
            attach(nav);
            for(auto *b:nav->findChildren<QPushButton*>(Qt::FindDirectChildrenOnly))
                if(b->isFlat() && !b->text().isEmpty())attach(b);
        }
    }
    static bool filter(QEvent *e){
        if(held && (e->type()==QEvent::ShortcutOverride || e->type()==QEvent::KeyPress) &&
           static_cast<QKeyEvent*>(e)->key()==Qt::Key_Escape){
            if(e->type()==QEvent::KeyPress){held->stop();finished.start();}
            e->accept();return true;
        }
        return e->type()==QEvent::ContextMenu && e->spontaneous() &&
               ((held && held->layer) || (finished.isValid() && finished.elapsed()<400));
    }
    bool eventFilter(QObject*,QEvent *e)override{
        switch(e->type()){
        case QEvent::TabletPress:case QEvent::TabletMove:case QEvent::TabletRelease:{
            auto *t=static_cast<QTabletEvent*>(e);const auto p=t->globalPosition().toPoint();
            if(e->type()==QEvent::TabletPress){
                if(t->button()!=Qt::LeftButton || !press(p,true))return false;
            }else if(!pen || !down)return false;
            else if(e->type()==QEvent::TabletMove)move(p);
            else release(p);
            break;}
        case QEvent::MouseButtonPress:case QEvent::MouseMove:case QEvent::MouseButtonRelease:{
            auto *m=static_cast<QMouseEvent*>(e);const auto p=m->globalPosition().toPoint();
            if(pen && (down || (penUp.isValid() && penUp.elapsed()<600 && m->source()!=Qt::MouseEventNotSynthesized)))break;
            if(e->type()==QEvent::MouseButtonPress){
                if(m->button()!=Qt::LeftButton || !press(p,false))return false;
            }else if(!down)return false;
            else if(e->type()==QEvent::MouseButtonRelease){if(m->button()==Qt::LeftButton)release(p);}
            else if(m->buttons()&Qt::LeftButton)move(p);
            else stop();
            break;}
        case QEvent::Hide:case QEvent::WindowDeactivate:if(down)stop();return false;
        default:return false;
        }
        e->accept();return true;
    }
};
