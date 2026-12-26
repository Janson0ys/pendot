#pragma once
#include <QPainterPath>

// Drag a tab to see two notes side by side. SpeedyNote can split by itself, but only
// from a right-click menu and only to the right.
enum class Drop { None, Left, Right, Whole };

class RecentNotes {   // most recently shown first, so a split keeps the note you were just reading
    static inline QList<QPointer<QWidget>> list;
public:
    static void shown(QWidget *v){
        list.removeIf([v](const QPointer<QWidget> &p){return !p||p==v;});
        list.prepend(v);
    }
    static QWidget *in(QStackedWidget *stack,QWidget *except){
        for(const auto &p:list)if(p && p!=except && p->parentWidget()==stack)return p;
        for(int i=0;stack && i<stack->count();++i)if(stack->widget(i)!=except)return stack->widget(i);
        return nullptr;
    }
};

class NotePanes {
    QWidget *win;
    QSplitter *split;
    bool move(QWidget *v){
        auto *b=bar(v);const int was=side(v);
        return b && QMetaObject::invokeMethod(b,"splitRequested",Qt::DirectConnection,Q_ARG(int,stack(v)->indexOf(v))) && side(v)!=was;
    }
    void show(QWidget *v){if(auto *b=bar(v))b->setCurrentIndex(stack(v)->indexOf(v));}
public:
    explicit NotePanes(QWidget *w):win(w),split(paperSplitter(w)){}
    bool valid()const{return split;}
    bool two()const{return tabBars(win).size()==2;}
    QStackedWidget *pane(int n)const{   // a closed right pane may still wait for deletion in front of the new one
        return qobject_cast<QStackedWidget*>(split->widget(n?split->count()-1:0));
    }
    int side(QWidget *v)const{return v->parentWidget()==split->widget(0)?0:1;}
    QStackedWidget *stack(QWidget *v)const{return qobject_cast<QStackedWidget*>(v->parentWidget());}
    QTabBar *bar(QWidget *v)const{return tabBars(win).value(side(v));}
    QString name(QWidget *v)const{
        auto *b=v?bar(v):nullptr;return b?tabTitle(b,stack(v)->indexOf(v)):QString();
    }
    QWidget *partner(QWidget *v)const{   // what the other half shows once v has moved across
        auto *s=stack(v);
        if(s->count()>1)return RecentNotes::in(s,v);
        return two()?pane(1-side(v))->currentWidget():nullptr;
    }
    QRect area()const{return QRect(split->mapTo(win,QPoint()),split->size());}
    double ratio()const{
        const auto n=split->sizes();return two()&&n.size()==2&&n[0]+n[1]>0?double(n[0])/(n[0]+n[1]):.5;
    }
    void arrange(QWidget *v,Drop where,double want=0){   // want: share of the left note, 0 keeps the present one
        if(!split || !v || v->window()!=win)return;
        const bool before=two();
        if(where==Drop::Whole){
            if(before)QMetaObject::invokeMethod(tabBars(win)[0],"mergeAllRequested",Qt::DirectConnection);
            show(v);v->setFocus(Qt::OtherFocusReason);
            toast(win,QStringLiteral("已合成全屏"));return;
        }
        const int to=where==Drop::Left?0:1;
        auto *other=partner(v);
        if(!other)return;
        if(want<=0 && before)want=ratio();
        bool ok=true;
        if(before && side(v)==to)show(v);   // stays on its side, only the widths change
        else if(stack(v)->count()>1){
            // To the right v itself moves. The left pane is the one that always exists, so for "left" the other one moves.
            if(before || to==1){show(other);ok=move(v);}
            else {show(v);ok=move(other);}
        }else if(to==1 || stack(other)->count()>1){   // the only note there: trade places
            ok=move(other) && move(v);
        }else{   // one note on each side: SpeedyNote closes the right pane in between
            ok=move(v);
            if(ok || !two()){show(v);ok=move(other);}
        }
        runAction(win,to?"view.focus_right_pane":"view.focus_left_pane");
        v->setFocus(Qt::OtherFocusReason);
        if(want>0)QTimer::singleShot(0,win,[w=win,want]{   // after SpeedyNote's own refit, which still sees two equal halves
            setPaneRatio(w,want);
            NotePanes now(w);
            if(now.two())for(int i=0;i<2;++i)if(auto *s=now.pane(i))if(auto *n=s->currentWidget())QMetaObject::invokeMethod(n,"zoomToWidth");
        });
        toast(win,!ok?QStringLiteral("没有分开，请再拖一次"):to?QStringLiteral("已放到右边"):QStringLiteral("已放到左边"));
    }
};

// Painted over the window while a tab is held. It never takes input itself.
// The bar at the top works like the Windows snap bar: every cell is a place for the note.
class DropLayer final:public QWidget {
public:
    struct Spot{
        Drop where=Drop::None;double ratio=0;int cell=-1;
        bool operator==(const Spot&)const=default;
    };
    Spot hot;
private:
    struct Cell{QRect r;Spot spot;};
    QString name,other;
    QRect paper,panel;
    QList<Cell> cells;
    int strip,own;
    bool alone;   // the only note on its side
    Look look;
    double ratio;
    QPoint at;
    QRect chip()const{
        const int w=qMin(260,fontMetrics().horizontalAdvance(name)+34);
        QRect r(at+QPoint(14,16),QSize(w,34));
        if(r.right()>width()-6)r.moveRight(at.x()-10);
        if(r.bottom()>height()-6)r.moveBottom(at.y()-10);
        return r;
    }
    QRect half(Drop d,double share)const{
        const int x=qRound(paper.width()*(share>0?share:ratio));
        if(d==Drop::Left)return QRect(paper.topLeft(),QSize(x,paper.height()));
        if(d==Drop::Right)return paper.adjusted(x,0,0,0);
        return paper;
    }
    Spot zone(QPoint p)const{
        if(panel.adjusted(-6,-6,6,12).contains(p)){   // no dead gaps inside the bar: the nearest cell takes it
            const Cell *best=nullptr;int least=INT_MAX;
            for(const auto &c:cells){
                const int d=p.x()<c.r.left()?c.r.left()-p.x():p.x()>c.r.right()?p.x()-c.r.right():0;
                if(d<least){least=d;best=&c;}
            }
            return best->spot;
        }
        if(own<0){
            if(p.y()<strip)return {p.x()<width()/2?Drop::Left:Drop::Right};   // pulled up over the title bar
            if(p.y()>paper.top()){
                if(p.x()<paper.left()+paper.width()/4)return {Drop::Left};
                if(p.x()>paper.right()-paper.width()/4)return {Drop::Right};
            }
            return {};
        }
        // Back onto the other note: it joins that side, and an emptied side closes, so two notes become full screen.
        const int line=paper.left()+qRound(paper.width()*ratio),slack=qMin(48,paper.width()/10);
        if(own==0 ? p.x()<line+slack : p.x()>line-slack)return {};
        return {alone?Drop::Whole:own==0?Drop::Right:Drop::Left};
    }
public:
    DropLayer(QWidget *win,const NotePanes &panes,QWidget *note,int stripTop):QWidget(win),
        name(panes.name(note)),other(panes.name(panes.partner(note))),paper(panes.area()),strip(stripTop),
        own(panes.two()?panes.side(note):-1),alone(panes.stack(note)->count()==1),
        look(Look::of(win)),ratio(panes.ratio()){
        setObjectName("PenDotDrop");
        setAttribute(Qt::WA_TransparentForMouseEvents);
        QFont f("Microsoft YaHei UI");f.setPixelSize(14);setFont(f);
        setGeometry(win->rect());
        QList<double> layouts{1/2.,2/3.,1/3.};
        if(own>=0)layouts<<1;   // full screen
        const int n=layouts.size(),gap=16,pad=14,w=qMin(128,(paper.width()-24-2*pad-gap*(n-1))/n),h=74;
        panel=QRect(0,0,w*n+gap*(n-1)+2*pad,h+2*pad);
        panel.moveTopLeft({paper.center().x()-panel.width()/2,paper.top()+10});
        for(int i=0;i<n;++i){
            const QRect t(panel.left()+pad+i*(w+gap),panel.top()+pad,w,h);
            const int id=cells.size(),x=qRound(w*layouts[i]);
            if(layouts[i]==1){cells<<Cell{t,{Drop::Whole,0,id}};continue;}
            cells<<Cell{t.adjusted(0,0,x-w-3,0),{Drop::Left,layouts[i],id}}
                 <<Cell{t.adjusted(x+3,0,0,0),{Drop::Right,layouts[i],id+1}};
        }
        if(auto *bar=win->findChild<DrawBar*>("PenDotShapeBar",Qt::FindDirectChildrenOnly))bar->yieldTo(this);
        show();raise();
    }
    void follow(QPoint p){
        const QRect old=chip();at=p;
        const Spot now=zone(p);
        if(!(now==hot)){hot=now;update();}
        else update(QRegion(old.adjusted(-2,-2,2,2))+chip().adjusted(-2,-2,2,2));
    }
protected:
    void paintEvent(QPaintEvent*)override{
        const QColor blue(26,115,232),bg=look.dark()?QColor(0x2b2c2f):QColor(Qt::white);
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        QFont big=font();big.setPixelSize(20);big.setWeight(QFont::DemiBold);
        const QFontMetrics fm(big);
        auto write=[&](const QRect &r,const QString &s,bool target){
            const QString text=fm.elidedText(s,Qt::ElideMiddle,qMax(0,r.width()-34));
            if(text.isEmpty())return;
            QRect label(0,0,fm.horizontalAdvance(text)+34,fm.height()+14);
            label.moveCenter(r.center());
            p.setPen(QPen(target?look.accent:look.line,1));p.setBrush(bg);
            p.drawRoundedRect(QRectF(label).adjusted(.5,.5,-.5,-.5),8,8);
            p.setFont(big);p.setPen(target?look.accent:look.quiet);
            p.drawText(label,Qt::AlignCenter,text);
        };
        if(hot.where!=Drop::None){
            const double share=hot.ratio;
            const QRect r=half(hot.where,share).adjusted(5,5,-5,-5);
            p.setPen(QPen(blue,3));p.setBrush(QColor(26,115,232,50));p.drawRoundedRect(r,10,10);
            write(r,name,true);
            if(hot.where!=Drop::Whole){
                const QRect o=half(hot.where==Drop::Left?Drop::Right:Drop::Left,share).adjusted(5,5,-5,-5);
                p.setPen(Qt::NoPen);p.setBrush(QColor(90,90,96,46));p.drawRoundedRect(o,10,10);
                write(o,other,false);
            }
        }
        p.setPen(QPen(look.line,1));p.setBrush(bg);
        p.drawRoundedRect(QRectF(panel).adjusted(.5,.5,-.5,-.5),18,18);
        for(const auto &c:cells){
            const bool on=c.spot==hot;
            p.setPen(Qt::NoPen);
            p.setBrush(on?blue:look.dark()?QColor(0x45474d):look.bar);
            p.drawRoundedRect(c.r,4,4);
        }
        if(hot.where!=Drop::None)return;   // the name already stands in the half it will take
        const QRect c=chip();
        p.setPen(Qt::NoPen);p.setBrush(QColor(41,41,43));p.drawRoundedRect(c,8,8);
        p.setFont(font());p.setPen(Qt::white);
        p.drawText(c.adjusted(12,0,-12,0),Qt::AlignCenter,fontMetrics().elidedText(name,Qt::ElideRight,c.width()-24));
    }
};

class TabDrag final:public QObject {
    static constexpr int SLACK=14;
    QTabBar *bar;
    QPointer<QWidget> note;
    QPointer<DropLayer> layer;
    QPoint from;
    QTimer hold;
    QElapsedTimer penUp;
    bool down=false,pen=false,moved=false;
    static inline QPointer<TabDrag> held;
    static inline QElapsedTimer finished;
    void press(QPoint p){
        stop();
        const int i=bar->tabAt(p),side=tabBars(bar->window()).indexOf(bar);
        NotePanes panes(bar->window());
        if(i<0 || side<0 || !panes.valid() || bar->childAt(p))return;   // childAt: the close button passes pen events on
        note=panes.pane(side)->widget(i);
        from=p;down=note;moved=false;
        if(down)hold.start();
    }
    void lift(){
        hold.stop();
        auto *win=bar->window();NotePanes panes(win);
        if(QApplication::activePopupWidget()||QApplication::activeModalWidget()||!note||!panes.valid()){stop();return;}
        if(!panes.partner(note)){
            if(moved)toast(win,QStringLiteral("再打开一本笔记，就能拖标签左右分屏"),1800);
            stop();return;
        }
        // The tab bar's own long-press menu would open under the pen.
        for(auto *t:bar->findChildren<QTimer*>(Qt::FindDirectChildrenOnly))if(t->isSingleShot() && t->interval()==500)t->stop();
        held=this;
        layer=new DropLayer(win,panes,note,bar->mapTo(win,QPoint()).y());
        layer->follow(bar->mapTo(win,from));
    }
    void move(QPoint p){
        if(!down)return;
        if(!moved && (p-from).manhattanLength()>=SLACK)moved=true;
        if(!layer && moved)lift();
        if(layer && moved)layer->follow(bar->mapTo(bar->window(),p));
    }
    void release(QPoint p){
        if(!down)return;
        move(p);
        const bool lifted=layer;const auto spot=layer?layer->hot:DropLayer::Spot{};
        auto n=note;QPointer<QWidget> win=bar->window();
        stop();
        if(!lifted)return;
        finished.start();
        if(!moved){   // held and let go in place: the menu the long press normally opens
            QTimer::singleShot(0,bar,[b=bar,at=from]{QContextMenuEvent e(QContextMenuEvent::Mouse,at,b->mapToGlobal(at));QApplication::sendEvent(b,&e);});
        }else if(spot.where!=Drop::None){
            // Let the mouse-up that Windows sends after the pen's own reach the tab bar first.
            QTimer::singleShot(40,win,[win,n,spot]{if(win && n)NotePanes(win).arrange(n,spot.where,spot.ratio);});
        }
    }
    void stop(){
        down=false;hold.stop();
        if(layer){layer->hide();layer->deleteLater();layer=nullptr;}
        if(held==this)held=nullptr;
    }
public:
    explicit TabDrag(QTabBar *b):QObject(b),bar(b){
        setObjectName("PenDotTabDrag");
        hold.setSingleShot(true);hold.setInterval(400);
        connect(&hold,&QTimer::timeout,this,[this]{
            if(down && !layer && NotePanes(bar->window()).valid() && note && NotePanes(bar->window()).partner(note))lift();
        });
        b->installEventFilter(this);
    }
    static bool filter(QEvent *e){   // application wide: Esc puts the tab back, and no stray menu after a drop
        if(held && (e->type()==QEvent::ShortcutOverride||e->type()==QEvent::KeyPress) && static_cast<QKeyEvent*>(e)->key()==Qt::Key_Escape){
            if(e->type()==QEvent::KeyPress)held->stop();
            e->accept();return true;
        }
        return e->type()==QEvent::ContextMenu && e->spontaneous() && finished.isValid() && finished.elapsed()<400;
    }
    bool eventFilter(QObject*,QEvent *e)override{
        switch(e->type()){
        case QEvent::TabletPress:case QEvent::TabletMove:case QEvent::TabletRelease:{
            auto *t=static_cast<QTabletEvent*>(e);const QPoint p=t->position().toPoint();
            if(e->type()==QEvent::TabletPress){if(t->button()==Qt::LeftButton){pen=true;press(p);}}
            else if(pen && e->type()==QEvent::TabletMove)move(p);
            else if(pen){release(p);penUp.start();}
            break;}
        case QEvent::MouseButtonPress:case QEvent::MouseMove:case QEvent::MouseButtonRelease:{
            // Windows repeats every pen event as a mouse event, sometimes late.
            if(pen && (down || (penUp.isValid() && penUp.elapsed()<600)))break;
            pen=false;
            auto *m=static_cast<QMouseEvent*>(e);const QPoint p=m->position().toPoint();
            if(e->type()==QEvent::MouseButtonPress){if(m->button()==Qt::LeftButton)press(p);else stop();}
            else if(e->type()==QEvent::MouseButtonRelease)release(p);
            else if(m->buttons()&Qt::LeftButton)move(p);
            else stop();
            break;}
        case QEvent::Hide:case QEvent::WindowDeactivate:stop();break;
        default:break;
        }
        return false;
    }
};
