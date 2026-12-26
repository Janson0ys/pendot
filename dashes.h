#pragma once

struct Brush {
    QColor color;
    qreal width,dash,gap;
    void fit(const Shapes::Result &shape){
        if(!dash)return;
        qreal length=0;
        for(int i=1;i<shape.outline.size();++i)length+=QLineF(shape.outline[i-1],shape.outline[i]).length();
        // Keep even the last partial dash and a solid arrowhead in the native history.
        const qreal scale=qMax(1.,length/((shape.head.isEmpty()?99.9:98.9)*(dash+gap)));
        dash*=scale;gap*=scale;
    }
};

struct InkSamples {
    QPolygonF points;
    QList<qreal> weights;
    qreal median()const{
        if(weights.isEmpty())return 1;
        auto sorted=weights;
        auto mid=sorted.begin()+sorted.size()/2;
        std::nth_element(sorted.begin(),mid,sorted.end());
        return sorted.size()%2?*mid:(*mid+*std::max_element(sorted.begin(),mid))*.5;
    }
};

struct HeldShape {
    int line=0,count=0;
    qreal pressure=1;
    Brush pen{};
    Shapes::Result path;
    QPoint offset;
    QPixmap paper;

    // Capture just the paper underneath this stroke, between undoing the hand
    // and writing the fit. The real fit stays in the document during a pull.
    void capture(QWidget *v,const Shapes::Result &shape){
        QRectF bounds=shape.outline.boundingRect();
        if(!shape.head.isEmpty())bounds|=shape.head.boundingRect();
        const qreal pad=pen.width+4;
        QRect patch=bounds.adjusted(-pad,-pad,pad,pad).toAlignedRect();
        // Steps of four end on whole device pixels at 125, 150 and 175 %.
        patch.setCoords(patch.left()&~3,patch.top()&~3,patch.right()|3,patch.bottom()|3);
        patch&=v->rect();
        offset=patch.topLeft();
        if(!patch.isEmpty())paper=v->grab(patch);
    }
    // Keep the seam of a closed dashed stroke on the same part of the shape.
    QPointF startFor(const Shapes::Result &shape)const{
        const auto before=path.outline.boundingRect(),after=shape.outline.boundingRect();
        const qreal scale=qMax(after.width(),after.height())/qMax(before.width(),before.height());
        return after.center()+(path.outline.first()-before.center())*scale;
    }
};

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
    QPointF start,last,pan;
    bool gotPan=false,viewMoved=false;
    enum Receipt { Idle,UndoEnabled,RedoCleared,Strokes,Modified,Complete,Invalid };
    int receipt=Idle,pieces=0;
    bool checking=false;
    qreal pressure=-1;

    void confirm(Receipt phase){
        if(receipt!=Idle)receipt=receipt==phase && phase!=Invalid?receipt+1:Invalid;
    }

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
            QTabletEvent ev(tabletType,t->pointingDevice(),at,v->mapToGlobal(at),pressure<0?t->pressure():pressure,t->xTilt(),t->yTilt(),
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
        if(!down && (pressure<0?onPaper(at):inside(at))){send(e,QEvent::TabletPress,at);down=true;}
    }
    void lift(QEvent *e,const QPointF &at){
        if(!down)return;
        if(checking){settle();receipt=UndoEnabled;}
        QScopedValueRollback<int> mark(current,lines);
        send(e,QEvent::TabletRelease,at);down=false;
        if(checking){
            // Only the synchronous push from this release counts. A page turn also emits both availability signals.
            if(receipt!=Complete || news!=0 || !newsInk || newsLine!=lines || !canUndo)pieces=-1;
            else if(pieces>=0)++pieces;
            receipt=Idle;settle();
        }
    }
    qreal thickness(QColor *color=nullptr){
        qreal width=2;
        if(auto *bar=part(v->window(),tool==ToolType::Marker?"MarkerSubToolbar":"PenSubToolbar"))
            for(auto *b:bar->findChildren<QWidget*>()){
                if(b->inherits("ThicknessPresetButton") && b->property("selected").toBool()){
                    width=b->property("thickness").toReal();if(!color)return width;
                }
                if(color && b->inherits("ColorPresetButton") && b->property("selected").toBool())*color=b->property("color").value<QColor>();
            }
        return width;
    }
    bool begin(const QPointF &at){
        auto *b=v->window()->findChild<QCheckBox*>("PenDotDash");
        if(!b || !b->isChecked() || (tool!=ToolType::Pen && tool!=ToolType::Marker) || !onPaper(at))return false;
        if(!syncView())return false;
        const qreal w=thickness();
        dash=(8+1.5*w)*zoom;gap=(6+2*w)*zoom;   // round ends take one width off the gap
        straight=false;
        for(auto *s:v->window()->findChildren<QAbstractButton*>())
            if(s->inherits("ToggleButton") && s->toolTip().endsWith("(/)"))straight=s->isChecked();
        ++lines;start=last=at;left=dash;drawing=down=true;viewMoved=false;
        return true;
    }
    void shapeMoves(QEvent *e,const QPolygonF &path){
        const auto points=Shapes::stroke(path);
        for(int i=1;i<points.size() && down && pieces>=0;++i)send(e,QEvent::TabletMove,points[i]);
    }
    // Only generated shapes buffer a dash. Measure its ends on the original
    // path before placing any extra samples, so neither end moves.
    void walk(QEvent *e,const QPointF &to,QPolygonF *segment=nullptr,bool requireAll=false){
        const QLineF way(last,to);const qreal length=way.length();qreal at=0;
        while(length-at>=left){
            at+=left;
            const QPointF p=way.pointAt(at/length);
            if(drawing){
                if(down){
                    if(segment){*segment<<p;shapeMoves(e,*segment);}
                    else send(e,QEvent::TabletMove,p);
                }
                lift(e,p);
                if(pressure>=0 && pieces<0)return;
            }else{
                lower(e,p);
                if(requireAll && !down){pieces=-1;return;}
                if(segment)*segment=QPolygonF{p};
            }
            drawing=!drawing;left=drawing?dash:gap;
        }
        left-=length-at;last=to;
        if(down){
            if(segment)*segment<<to;
            else send(e,QEvent::TabletMove,to);
        }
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
    bool step(bool undo,int line){
        auto &from=undo?done:undone,&to=undo?undone:done;
        if(from.isEmpty() || from.last().line!=line || !from.last().ink || !ready())return false;
        const auto n=from.size(),m=to.size();
        const int page=from.last().page;
        QScopedValueRollback<bool> lock(repeating,true);
        return runAction(v->window(),undo?"edit.undo":"edit.redo") && from.size()==n-1 && to.size()==m+1 &&
               to.last().line==line && to.last().ink && to.last().page==page;
    }
    void restore(int line){
        while(!undone.isEmpty() && undone.last().line==line && step(false,line)){}
    }
    bool removeGroup(int line,int count){
        settle();
        if(count<=0 || count>done.size() || !canUndo || !undone.isEmpty())return false;
        for(int i=0;i<count;++i)if(done[done.size()-1-i].line!=line || !done[done.size()-1-i].ink)return false;
        for(int i=0;i<count;++i)if(!step(true,line)){restore(line);return false;}
        return true;
    }
public:
    static void startNear(QPolygonF &loop,QPointF origin){
        auto end=loop.end()-1;
        auto nearest=std::min_element(loop.begin(),end,[origin](QPointF a,QPointF b){
            return (a-origin).manhattanLength()<(b-origin).manhattanLength();
        });
        std::rotate(loop.begin(),nearest,end);loop.last()=loop.first();
    }
private:
    bool prepare(Shapes::Result &shape,QPointF origin){
        auto &path=shape.outline;
        if(path.size()<2)return false;
        if(shape.closed){
            startNear(path,origin);
            path.removeLast();
            auto first=std::find_if(path.begin(),path.end(),[this](QPointF p){return inside(p);});
            if(first==path.end())return false;
            std::rotate(path.begin(),first,path.end());path<<path.first();
        }else if(!inside(path.first()))return false;
        auto &head=shape.head;
        if(!head.isEmpty() && !inside(head.first())){
            if(inside(head.last()))std::reverse(head.begin(),head.end());
            else if(inside(head[1]))head.prepend(head[1]);
            else return false;
        }
        return true;
    }
    void trace(QEvent *e,const QPolygonF &path,bool dashed,const QList<qreal> *weights=nullptr,bool requireAll=false){
        last=path.first();left=dash;drawing=true;
        if(weights)pressure=weights->value(0,1);
        lower(e,last);
        if(!down){pieces=-1;return;}
        if(weights){  // replay the original hand, including its pressure samples
            for(int i=1;i<path.size() && pieces>=0;++i){
                pressure=weights->value(i,1);
                if(dashed)walk(e,path[i]);
                else if(down)send(e,QEvent::TabletMove,path[i]);
            }
        }else if(dashed){
            QPolygonF segment{last};
            for(int i=1;i<path.size() && pieces>=0;++i)walk(e,path[i],&segment,requireAll);
            if(down)shapeMoves(e,segment);
        }else{
            shapeMoves(e,path);
        }
        lift(e,path.last());
    }
    bool writeShape(QEvent *e,const Shapes::Result &shape,Brush pen,bool requireAll=false){
        pen.fit(shape);
        ++lines;down=false;dash=pen.dash;gap=pen.gap;
        observe(true);
        trace(e,shape.outline,dash>0,nullptr,requireAll);
        if(pieces>0 && !shape.head.isEmpty())trace(e,shape.head,false);
        checking=false;
        return pieces>0;
    }
    bool needsReplay(int previous){
        if(!undone.isEmpty() && undone.last().line==previous){restore(previous);return false;}
        // Once the first new dash clears redo, only our own new group can be
        // backed out. The caller must then replay the previous ink.
        while(!done.isEmpty() && done.last().line==lines)if(!step(true,lines))return false;
        return ready();
    }
private slots:
    void onZoom(qreal z){
        if(qFuzzyCompare(zoom,z))return;
        if(checking && zoom>0)pieces=-1;
        if(active){
            // Keep the unfinished dash in document units across a zoom and its following pan.
            const qreal ratio=z/zoom;
            start*=ratio;last*=ratio;left*=ratio;dash*=ratio;gap*=ratio;viewMoved=true;
        }
        zoom=z;gotPan=false;   // Changing zoom can clamp the pan without a pan signal.
        emit zoomed();
    }
    void onPan(QPointF pt){
        const QPointF shift=(pan-pt)*zoom;
        pan=pt;gotPan=true;
        // scrollBy(0) also emits panChanged, even halfway through a stroke.
        if(shift.isNull())return;
        if(active){start+=shift;last+=shift;viewMoved=true;}
        emit panned(shift);
    }
    void onPage(int){
        // Synthetic dash presses may cross pages. A separate page change can also drop history.
        if(checking && pieces>0 && !synthetic)pieces=-1;
        confirm(Invalid);turned=true;ask();
    }
    void onUndo(bool can){confirm(can?UndoEnabled:Invalid);canUndo=can;ask();}
    void onRedo(bool can){
        confirm(can?Invalid:RedoCleared);
        settle();
        if(!can && !canUndo){forget();return;}
        news=can;newsLine=current;newsPage=-1;newsInk=real=false;doubtful=std::exchange(turned,false);ask();
    }
    void onModified(){
        if(checking && receipt==Idle)pieces=-1;
        confirm(Modified);real=true;
        if(!synthetic && !checking)emit edited();
    }
    void onPageModified(int page){if(news>=0 && newsPage<0)newsPage=page;}
    void onStrokes(){confirm(Strokes);newsInk=real=true;}
signals:
    void panned(QPointF shift);
    void zoomed();
    void edited();
public:
    ToolType tool=ToolType::Pen;
    explicit Dashes(QWidget *paper):QObject(paper),v(paper){
        connect(v,SIGNAL(zoomChanged(qreal)),this,SLOT(onZoom(qreal)));
        connect(v,SIGNAL(panChanged(QPointF)),this,SLOT(onPan(QPointF)));
        connect(v,SIGNAL(currentPageChanged(int)),this,SLOT(onPage(int)));
        connect(v,SIGNAL(undoAvailableChanged(bool)),this,SLOT(onUndo(bool)));
        connect(v,SIGNAL(redoAvailableChanged(bool)),this,SLOT(onRedo(bool)));
        connect(v,SIGNAL(documentModified()),this,SLOT(onModified()));
        connect(v,SIGNAL(pageModified(int)),this,SLOT(onPageModified(int)));
        connect(v,SIGNAL(strokesChanged()),this,SLOT(onStrokes()));
        v->installEventFilter(this);
    }
    static bool own(){return synthetic;}
    bool camera(QPointF &origin,qreal &unit){   // document point = origin + pixel * unit
        gotPan=false;QPointF c;
        if(!QMetaObject::invokeMethod(v,"scrollBy",Qt::DirectConnection,Q_ARG(QPointF,QPointF()),Q_ARG(bool,false))||!gotPan||
           !QMetaObject::invokeMethod(v,"currentCenterPosition",Qt::DirectConnection,Q_RETURN_ARG(QPointF,c)))return false;
        origin=pan;unit=(c.x()-pan.x())/(v->width()/2.);
        return qIsFinite(unit)&&unit>0;
    }
    bool syncView(){
        if(gotPan && zoom>0)return true;
        QPointF origin;qreal unit;
        if(!camera(origin,unit))return false;
        zoom=1/unit;
        return true;
    }
    bool ready()const{
        auto *win=v->window();
        return v->isVisible() && win->isActiveWindow() && activePaper(win)==v && !editable() &&
               !QApplication::activeModalWidget() && !QApplication::activePopupWidget();
    }
    bool inside(QPointF at,bool exact=true){
        if(v->childAt(at.toPoint()) || !onPaper(at))return false;
        if(!exact)return true;
        // The hand cursor starts six logical pixels outside the actual sheet.
        for(const QPointF d:{QPointF(6,0),QPointF(-6,0),QPointF(0,6),QPointF(0,-6)})
            if(!onPaper(at+d)){onPaper(at);return false;}
        return true;
    }
    Brush brush(bool dashed){
        QColor color(Qt::black);
        const qreal w=thickness(&color);
        if(tool==ToolType::Marker)color.setAlphaF(.5);   // the button shows it solid, the ink is not
        return {color,w*zoom,dashed?(8+1.5*w)*zoom:0,dashed?(6+2*w)*zoom:0};
    }
    void observe(bool on){checking=on;pieces=0;}
    bool holding(bool dashed)const{return checking && pieces>=0 && pieces<=100 && active==dashed && (!active || !straight);}
    bool put(QEvent *e,Shapes::Result shape,const InkSamples &raw,Brush pen,HeldShape *held=nullptr){
        if(held){
            if(!active){++lines;down=true;last=raw.points.last();}
            active=false;
            lift(e,last);   // a gap in a dashed line has already lifted the pen
            checking=false;
        }
        if(!shape || !ready() || (held && pieces<=0) || !prepare(shape,raw.points.first()))return false;
        const int hand=lines;
        QScopedValueRollback<qreal> uniform(pressure,raw.median());
        if(held){
            if(!removeGroup(hand,pieces))return false;
            held->pen=pen;held->pressure=pressure;
            held->capture(v,shape);
        }
        if(!writeShape(e,shape,pen)){
            if(held && needsReplay(hand)){
                ++lines;pieces=0;dash=pen.dash;gap=pen.gap;
                trace(e,raw.points,dash>0,&raw.weights);
            }
            return false;
        }
        if(held){held->line=lines;held->count=pieces;held->path=std::move(shape);}
        return true;
    }
    void resize(QEvent *e,Shapes::Result shape,const HeldShape &held){
        // Validate the new start and the entire original group before touching
        // history. Its size alone tells us nothing when the 100 slots are full.
        if(!shape || !ready() || !prepare(shape,held.startFor(shape)))return;
        QScopedValueRollback<qreal> uniform(pressure,held.pressure);
        if(!removeGroup(held.line,held.count))return;
        if(!writeShape(e,shape,held.pen,true) && needsReplay(held.line))writeShape(e,held.path,held.pen);
    }
    void after(bool undo){   // SpeedyNote has just undone or redone one entry
        if(news<0)return;
        if(doubtful && !real){news=-1;return;}
        if(checking)pieces=-1;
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
        if(!gotPan)syncView();
        if(straight)ruled(e,at);
        else{
            // A release alone after scrolling must not draw from the old tip to the cursor.
            if(!release || !viewMoved)walk(e,at);
            if(release)lift(e,last);
            viewMoved=false;
        }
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
