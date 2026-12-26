#pragma once
#include <functional>

// Dashed ink. SpeedyNote only stores solid strokes, so the pen is lifted and lowered
// along the way. Each dash is a stroke of its own; undo and redo take the whole line.
class Dashes final:public QObject {
    Q_OBJECT
    struct Step{int line,page;bool ink;};   // an entry of the native undo history, line 0: not dashed
    QWidget *v;
    QList<Step> done,undone;
    int lines=0,current=0;
    int news=-1,newsLine=0,newsPage=-1;     // the last history signal: 1 redo is possible, 0 it is not
    bool newsInk=false,doubtful=false,real=false,turned=false,canUndo=false,repeating=false,asked=false;
    static inline bool synthetic=false;
    bool active=false,down=false,drawing=false,straight=false;
    qreal zoom=0,left=0,dash=0,gap=0;
    QPointF start,last;

    void forget(){done.clear();undone.clear();}
    void settle(){   // nobody pressed undo or redo: it was a new entry
        const int n=std::exchange(news,-1);
        if(n<0||(doubtful&&!real))return;
        if(n){forget();return;}
        done<<Step{newsLine,newsPage,newsInk};undone.clear();
        if(done.size()>100)done.removeFirst();   // SpeedyNote keeps 100
    }
    void ask(){
        if(asked)return;
        asked=true;QTimer::singleShot(0,this,[this]{asked=false;settle();turned=false;if(!canUndo)done.clear();});
    }
    void send(QEvent *like,QEvent::Type tabletType,const QPointF &at){
        QScopedValueRollback<bool> lock(synthetic,true);
        const bool move=tabletType==QEvent::TabletMove,up=tabletType==QEvent::TabletRelease;
        const auto button=move?Qt::NoButton:Qt::LeftButton;
        const Qt::MouseButtons held=up?Qt::NoButton:Qt::LeftButton;
        auto *p=static_cast<QSinglePointEvent*>(like);
        if(like->type()==QEvent::TabletPress||like->type()==QEvent::TabletMove||like->type()==QEvent::TabletRelease){
            auto *t=static_cast<QTabletEvent*>(like);
            QTabletEvent ev(tabletType,t->pointingDevice(),at,v->mapToGlobal(at),t->pressure(),t->xTilt(),t->yTilt(),
                            t->tangentialPressure(),t->rotation(),t->z(),t->modifiers(),button,held);
            QApplication::sendEvent(v,&ev);
        }else{
            QMouseEvent ev(move?QEvent::MouseMove:up?QEvent::MouseButtonRelease:QEvent::MouseButtonPress,at,v->mapToGlobal(at),button,held,p->modifiers());
            QApplication::sendEvent(v,&ev);
        }
    }
    bool onPaper(const QPointF &at){   // a press beside the page would drag the view
        QScopedValueRollback<bool> lock(synthetic,true);
        QMouseEvent ev(QEvent::MouseMove,at,v->mapToGlobal(at),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(v,&ev);
        return v->cursor().shape()!=Qt::OpenHandCursor;
    }
    void lower(QEvent *e,const QPointF &at){
        if(!down && onPaper(at)){send(e,QEvent::TabletPress,at);down=true;}
    }
    void lift(QEvent *e,const QPointF &at){
        if(!down)return;
        QScopedValueRollback<int> mark(current,lines);
        send(e,QEvent::TabletRelease,at);down=false;
    }
    qreal thickness(){
        if(auto *bar=part(v->window(),tool==ToolType::Marker?"MarkerSubToolbar":"PenSubToolbar"))
            for(auto *b:bar->findChildren<QWidget*>())
                if(b->inherits("ThicknessPresetButton") && b->property("selected").toBool())return b->property("thickness").toReal();
        return 2;
    }
    bool begin(const QPointF &at){
        auto *b=v->window()->findChild<QCheckBox*>("PenDotDash");
        if(!b || !b->isChecked() || (tool!=ToolType::Pen && tool!=ToolType::Marker) || !onPaper(at))return false;
        if(zoom<=0 && pixel)if(const qreal u=pixel();u>0)zoom=1/u;
        if(zoom<=0)zoom=1;
        const qreal w=thickness();
        dash=(8+1.5*w)*zoom;gap=(6+2*w)*zoom;   // round ends take one width off the gap
        straight=false;
        for(auto *s:v->window()->findChildren<QAbstractButton*>())
            if(s->inherits("ToggleButton") && s->toolTip().endsWith("(/)"))straight=s->isChecked();
        ++lines;start=last=at;left=dash;drawing=down=true;
        return true;
    }
    void walk(QEvent *e,const QPointF &to){
        const QLineF way(last,to);const qreal length=way.length();qreal at=0;
        while(length-at>=left){
            at+=left;
            const QPointF p=way.pointAt(at/length);
            if(drawing){
                if(down)send(e,QEvent::TabletMove,p);
                lift(e,p);
            }else lower(e,p);
            drawing=!drawing;left=drawing?dash:gap;
        }
        left-=length-at;last=to;
        if(down)send(e,QEvent::TabletMove,to);
    }
    void ruled(QEvent *e,const QPointF &to){   // whole dashes, one at either end
        lift(e,start);   // a line without length is dropped, so the solid preview goes away
        const QLineF way(start,to);const qreal length=way.length();
        if(length<2)return;
        const int n=qMax(1,qRound((length+gap)/(dash+gap)));
        const qreal unit=1/(n*dash+(n-1)*gap);
        for(int i=0;i<n;++i){
            const qreal a=i*(dash+gap)*unit;
            lower(e,way.pointAt(a));
            lift(e,way.pointAt(qMin(1.,a+dash*unit)));
        }
    }
private slots:
    void onZoom(qreal z){zoom=z;}
    void onPage(int){turned=true;ask();}   // a page turn repeats both history signals
    void onUndo(bool can){canUndo=can;ask();}
    void onRedo(bool can){
        settle();
        if(!can && !canUndo){forget();return;}
        news=can;newsLine=current;newsPage=-1;newsInk=real=false;doubtful=std::exchange(turned,false);ask();
    }
    void onModified(){real=true;}
    void onPageModified(int page){if(news>=0 && newsPage<0)newsPage=page;}
    void onStrokes(){newsInk=real=true;}
public:
    ToolType tool=ToolType::Pen;
    std::function<qreal()> pixel;   // document units per pixel
    explicit Dashes(QWidget *paper):QObject(paper),v(paper){
        connect(v,SIGNAL(zoomChanged(qreal)),this,SLOT(onZoom(qreal)));
        connect(v,SIGNAL(currentPageChanged(int)),this,SLOT(onPage(int)));
        connect(v,SIGNAL(undoAvailableChanged(bool)),this,SLOT(onUndo(bool)));
        connect(v,SIGNAL(redoAvailableChanged(bool)),this,SLOT(onRedo(bool)));
        connect(v,SIGNAL(documentModified()),this,SLOT(onModified()));
        connect(v,SIGNAL(pageModified(int)),this,SLOT(onPageModified(int)));
        connect(v,SIGNAL(strokesChanged()),this,SLOT(onStrokes()));
        v->installEventFilter(this);
    }
    static bool own(){return synthetic;}
    void after(bool undo){   // SpeedyNote has just undone or redone one entry
        if(news<0)return;
        if(undo && !news){settle();return;}
        auto &from=undo?done:undone,&to=undo?undone:done;
        const Step seen{0,newsPage,newsInk};news=-1;
        // Inserting a page drops the entries of the pages behind it without a word.
        while(!from.isEmpty() && (from.last().page!=seen.page||from.last().ink!=seen.ink))from.removeLast();
        const Step step=from.isEmpty()?seen:from.takeLast();
        to<<step;
        if(!step.line||repeating)return;
        QScopedValueRollback<bool> lock(repeating,true);
        while(!from.isEmpty() && from.last().line==step.line){
            const auto n=from.size();
            if(!runAction(v->window(),undo?"edit.undo":"edit.redo")||from.size()!=n-1)break;
        }
    }
    bool eventFilter(QObject *,QEvent *e) override {
        if(synthetic)return false;
        const auto type=e->type();
        if(type==QEvent::Hide){active=down=false;return false;}
        const bool tablet=type==QEvent::TabletPress||type==QEvent::TabletMove||type==QEvent::TabletRelease;
        const bool press=type==QEvent::TabletPress||type==QEvent::MouseButtonPress||type==QEvent::MouseButtonDblClick;
        const bool release=type==QEvent::TabletRelease||type==QEvent::MouseButtonRelease;
        if(!tablet && !press && !release && type!=QEvent::MouseMove)return false;
        auto *s=static_cast<QSinglePointEvent*>(e);
        if(!tablet && static_cast<QMouseEvent*>(e)->source()!=Qt::MouseEventNotSynthesized)return false;
        const QPointF at=s->position();
        const bool eraser=tablet && static_cast<QTabletEvent*>(e)->pointerType()==QPointingDevice::PointerType::Eraser;
        if(press){
            if(s->button()==Qt::LeftButton)active=!eraser && !v->childAt(at.toPoint()) && begin(at);
            return false;
        }
        if(!active)return false;
        if(eraser){active=false;return false;}   // some drivers tell late
        if(release && s->button()!=Qt::LeftButton)return false;
        if(!release && !(s->buttons()&Qt::LeftButton)){active=down=false;return false;}
        if(straight && !release)return false;
        if(straight)ruled(e,at);
        else{walk(e,at);if(release)lift(e,at);}
        if(release)active=false;
        e->accept();return true;
    }
};

class UndoLines final:public QObject {   // one per window
    Q_OBJECT
    void tell(bool undo){for(auto *d:parent()->findChildren<Dashes*>())d->after(undo);}
private slots:
    void undid(){tell(true);}
    void redid(){tell(false);}
public:
    UndoLines(QWidget *win,QWidget *bar):QObject(win){
        connect(action(win,"edit.undo"),SIGNAL(triggered()),this,SLOT(undid()));
        connect(action(win,"edit.redo"),SIGNAL(triggered()),this,SLOT(redid()));
        connect(bar,SIGNAL(undoClicked()),this,SLOT(undid()));
        connect(bar,SIGNAL(redoClicked()),this,SLOT(redid()));
    }
};

#include "dashes.moc"
