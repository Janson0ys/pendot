#pragma once
#include "toolicons.h"
#include <QButtonGroup>
#include <memory>
#include <optional>

class Draw;

class DrawBar final:public QWidget {
    Q_OBJECT
    struct Item{const char *id;QString label;Shapes::Kind kind;};
    const Item items[6]={
        {"line",QStringLiteral("直线"),Shapes::Kind::Line},{"arrow",QStringLiteral("箭头"),Shapes::Kind::Arrow},
        {"circle",QStringLiteral("圆"),Shapes::Kind::Circle},{"ellipse",QStringLiteral("椭圆"),Shapes::Kind::Ellipse},
        {"rect",QStringLiteral("矩形"),Shapes::Kind::Rectangle},{"triangle",QStringLiteral("三角形"),Shapes::Kind::Triangle}
    };
    QWidget *toolbar;
    QPointer<QWidget> drop;
    QButtonGroup choices;
    ToolType back=ToolType::Pen;
    bool compact=false,dark=false,queued=false,focusing=false;
    qreal ratio=0;
    static void describe(QAbstractButton *b,const QString &text){b->setToolTip(text);b->setAccessibleName(text);}
    static QToolButton *button(QWidget *parent,const QString &name){
        auto *b=new QToolButton(parent);
        b->setObjectName(name);b->setFocusPolicy(Qt::NoFocus);b->setCheckable(true);
        b->setCursor(Qt::PointingHandCursor);
        return b;
    }
    void holdIcon(){
        const bool on=hold->isChecked();
        const QString label=on?QStringLiteral("停住变形"):QStringLiteral("保持手绘");
        describe(hold,compact?(on?QStringLiteral("停住变形：开（点击关闭）"):QStringLiteral("停住变形：关（点击开启）")):
                              (on?QStringLiteral("画完停 1 秒自动变标准图形（点击关闭）"):QStringLiteral("已关闭停住变形（点击开启）")));
        if(compact)ToolIcons::set(hold,"hold",dark,on?QStringLiteral("开"):QStringLiteral("关"));
        else{hold->setIcon({});hold->setText(label);}
    }
    void theme(){
        const Look c=Look::of(this);
        if(ratio==devicePixelRatioF() && dark==c.dark())return;
        ratio=devicePixelRatioF();dark=c.dark();
        setStyleSheet(QStringLiteral(
            "#PenDotShapeBar{background:%1;border:1px solid %2;border-radius:8px;}"
            "QToolButton{font:13px 'Microsoft YaHei UI';padding:0px;background:transparent;color:%3;border:1px solid transparent;border-radius:4px;}"
            "QToolButton:hover{background:%4;}QToolButton:pressed{background:%5;}"
            "QToolButton:checked{background:%6;border-color:%7;}"
            "#PenDotHold:!checked:!hover{color:%8;}#PenDotHold:checked:hover{background:%9;}")
            .arg(dark?"#2b2c2f":"#ffffff",c.line.name(),c.text.name(),dark?"#3a3c40":"#e6e8eb",dark?"#222427":"#d9dce1",
                 dark?"#1f2d42":"#e8f0fe",c.accent.name(),dark?"#9aa0a6":"#6e727a",dark?"#273954":"#dce8fc"));
        ToolIcons::set(mode,"shape",dark,QStringLiteral("图形"));
        for(int i=0;i<6;++i)ToolIcons::set(choices.button(i),items[i].id,dark,items[i].label.left(2));
        holdIcon();
    }
    bool writing(){
        for(auto *b:toolbar->findChildren<QAbstractButton*>())if(b->inherits("ToolButton") && b->isChecked()){
            if(b->toolTip().endsWith("(B)")){back=ToolType::Pen;return true;}
            if(b->toolTip().endsWith("(M)")){back=ToolType::Marker;return true;}
        }
        return false;
    }
    void toggle(bool on){
        describe(mode,on?QStringLiteral("退出画图形"):QStringLiteral("画图形"));
        if(!on){hide();return;}
        if(!writing())runAction(window(),back==ToolType::Marker?"tool.marker":"tool.pen");
        if(ruler->isChecked())ruler->click();
        if(!writing() || ruler->isChecked()){mode->setChecked(false);return;}
        place();
    }
private slots:
    void place(){
        if(!mode->isChecked() || (drop && drop->isVisible()))return;
        auto *paper=activePaper(window());
        if(!paper || !mode->isVisible()){hide();return;}
        if(ruler->isChecked() || !writing()){mode->setChecked(false);return;}
        const int span=paper->width(),width=qMin(span,span<314?258:298);
        if(compact!=(span<314)){compact=span<314;holdIcon();}
        const int pad=qMin(8,(span-width)/2);
        const int left=paper->mapTo(window(),QPoint()).x();
        const int x=mode->mapTo(window(),QPoint(18,0)).x()-width/2;
        const int accent=tabBars(window()).size()==2?3:0;
        const int y=toolbar->mapTo(window(),QPoint(0,toolbar->height())).y()+accent+6;
        setGeometry(qBound(left+pad,x,left+span-width-pad),y,width,42);
        const int cell=qBound(1,(width-34)/7,32);
        for(int i=0;i<6;++i)choices.button(i)->setGeometry(7+i*(cell+2),5,cell,32);
        hold->setGeometry(27+6*cell,5,compact?cell:72,32);
        show();raise();
    }
    void queue(){
        if(queued)return;
        queued=true;
        QTimer::singleShot(0,this,[this]{queued=false;theme();place();});
    }
    void straight(bool on){
        if(on && !focusing && (sender()==ruler || sender()==activePaper(window())))mode->setChecked(false);
    }
public:
    QAbstractButton *mode,*ruler,*hold,*dashed;
    QPointer<Draw> held;
    void interrupt();
    DrawBar(QWidget *win,QWidget *bar,QAbstractButton *line,QCheckBox *dash):
        QWidget(win),toolbar(bar),ruler(line),dashed(dash){
        setObjectName("PenDotShapeBar");hide();
        setAttribute(Qt::WA_StyledBackground);setAttribute(Qt::WA_NoMousePropagation);
        setFocusPolicy(Qt::NoFocus);
        auto *slot=new QWidget(bar);
        slot->setFixedSize(40,36);   // add 2 px on each side to the host's 2 px spacing
        mode=button(slot,"PenDotShape");mode->move(2,0);mode->setFixedSize(36,36);
        describe(mode,QStringLiteral("画图形"));
        auto *row=static_cast<QHBoxLayout*>(bar->layout());
        row->insertWidget(row->indexOf(line)+1,slot);
        static_cast<Switches*>(bar->findChild<QObject*>("PenDotSwitches",Qt::FindDirectChildrenOnly))->add(slot,line);
        QSettings prefs(preferencesPath(),QSettings::IniFormat);
        const QString saved=prefs.value("draw/shape","ellipse").toString();
        for(int i=0;i<6;++i){
            auto *b=button(this,"PenDotShape."+QString::fromLatin1(items[i].id));
            describe(b,items[i].label);choices.addButton(b,i);
            if(saved==items[i].id)b->setChecked(true);
        }
        if(!choices.checkedButton())choices.button(3)->setChecked(true);
        hold=button(this,"PenDotHold");hold->setChecked(prefs.value("draw/hold",true).toBool());
        connect(&choices,&QButtonGroup::idClicked,this,[this](int i){
            QSettings(preferencesPath(),QSettings::IniFormat).setValue("draw/shape",QString::fromLatin1(items[i].id));
        });
        connect(hold,&QAbstractButton::toggled,this,[this](bool on){
            QSettings(preferencesPath(),QSettings::IniFormat).setValue("draw/hold",on);holdIcon();
        });
        connect(mode,&QAbstractButton::toggled,this,&DrawBar::toggle);
        connect(ruler,&QAbstractButton::toggled,this,&DrawBar::straight);
        for(auto *o:win->findChildren<QObject*>())if(o->inherits("SplitViewManager")){
            connect(o,SIGNAL(activeViewportChanged(DocumentViewport*)),this,SLOT(queue()));
            connect(o,SIGNAL(splitStateChanged(bool)),this,SLOT(queue()));break;
        }
        win->installEventFilter(this);bar->installEventFilter(this);slot->installEventFilter(this);
        writing();theme();
    }
    void attach(QWidget *v){
        connect(v,SIGNAL(straightLineModeChanged(bool)),this,SLOT(straight(bool)));
    }
    void yieldTo(QWidget *layer){
        drop=layer;
        layer->installEventFilter(this);  // Hide queues placement against the current pane.
        hide();
    }
    bool focusPaper(QWidget *v){
        // Activating the other pane can restore its previous tool and straight-line setting.
        QScopedValueRollback<bool> lock(focusing,true);
        const auto wanted=back;
        v->setFocus(Qt::OtherFocusReason);
        if(!paneReady(v))return false;
        if(!writing() || back!=wanted)runAction(window(),wanted==ToolType::Marker?"tool.marker":"tool.pen");
        if(ruler->isChecked())ruler->click();
        return writing() && mode->isChecked() && !ruler->isChecked();
    }
    void changed(QWidget *v,ToolType tool){
        if(focusing || activePaper(window())!=v)return;
        if(tool==ToolType::Pen || tool==ToolType::Marker)back=tool;
        else mode->setChecked(false);
    }
    Shapes::Kind kind()const{return items[choices.checkedId()].kind;}
    bool eventFilter(QObject *obj,QEvent *e)override{
        const auto t=e->type();
        if(held && obj==window() && (t==QEvent::WindowDeactivate || t==QEvent::Hide))interrupt();
        if(t==QEvent::PaletteChange || t==QEvent::StyleChange || t==QEvent::DevicePixelRatioChange ||
           ((t==QEvent::Move || t==QEvent::Resize || t==QEvent::Show || t==QEvent::Hide) && mode->isChecked()))queue();
        return false;
    }
    void layoutChanged(){if(mode->isChecked())queue();}
    bool handEnabled(){return !ruler->isChecked() && !mode->isChecked() && hold->isChecked() && writing();}
    static bool escape(QObject *obj,QEvent *e){
        if((e->type()!=QEvent::ShortcutOverride && e->type()!=QEvent::KeyPress) ||
           static_cast<QKeyEvent*>(e)->key()!=Qt::Key_Escape || !obj->isWidgetType() ||
           QApplication::activePopupWidget() || QApplication::activeModalWidget())return false;
        auto *win=static_cast<QWidget*>(obj)->window();
        auto *bar=win->findChild<DrawBar*>("PenDotShapeBar",Qt::FindDirectChildrenOnly);
        if(!bar || (!bar->held && !bar->mode->isChecked()))return false;
        if(e->type()==QEvent::KeyPress){
            if(bar->held)bar->interrupt();
            else bar->mode->setChecked(false);
        }
        e->accept();return true;
    }
};

// A child of just this viewport: the pane itself clips the preview.
class InkLayer final:public QWidget {
    Shapes::Result shape;
    Brush pen{};
    QPixmap paper;
    QPoint offset;
    QColor blue;
    qreal progress=-1;
    QPointF center;
    bool dark=false;
    void paintEvent(QPaintEvent*)override{
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        if(progress>=0){
            QColor track=blue;track.setAlphaF(dark?.22:.16);
            const QRectF ring(center-QPointF(12,12),QSizeF(24,24));
            p.setPen(QPen(track,2));p.drawEllipse(ring);
            p.setPen(QPen(blue,2,Qt::SolidLine,Qt::RoundCap));
            p.drawArc(ring,90*16,-qRound(progress*360*16));return;
        }
        if(!paper.isNull())p.drawPixmap(offset,paper);
        else if(pen.color.alpha()==255)p.setOpacity(.65);
        QPen stroke(pen.color,pen.width,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin);
        if(pen.dash>0)stroke.setDashPattern({pen.dash/pen.width,pen.gap/pen.width});
        p.setPen(stroke);p.drawPolyline(shape.outline);
        if(!shape.head.isEmpty()){
            stroke.setStyle(Qt::SolidLine);p.setPen(stroke);p.drawPolyline(shape.head);
        }
    }
public:
    explicit InkLayer(QWidget *v):QWidget(v){
        setAttribute(Qt::WA_TransparentForMouseEvents);setFocusPolicy(Qt::NoFocus);hide();
    }
    void dismiss(){hide();paper={};}
    void preview(Shapes::Result path,Brush brush,qreal pressure,const HeldShape *held=nullptr){
        if(!path){hide();return;}
        shape=std::move(path);pen=brush;pen.fit(shape);pen.width*=pressure;
        if(held){
            paper=held->paper;offset=held->offset;
            if(shape.closed && pen.dash>0)Dashes::startNear(shape.outline,held->startFor(shape));
        }
        progress=-1;setGeometry(parentWidget()->rect());show();raise();update();
    }
    void ring(QPointF at,qreal fraction){
        if(isHidden()){
            // White pages can live in a dark window. Sample the paper around the tip once per pause.
            auto *v=parentWidget();
            const QRect area=v->rect().intersected(QRect(at.toPoint()-QPoint(15,15),QSize(31,31)));
            if(area.isEmpty())return;
            const auto patch=v->grab(area).toImage().scaled(7,7);
            int dim=0;
            if(!patch.isNull())for(int y=0;y<7;++y)for(int x=0;x<7;++x)dim+=patch.pixelColor(x,y).lightness()<128;
            dark=dim>24;blue=dark?QColor(0x8ab4f8):QColor(0x1a73e8);
        }
        setGeometry(QRect(at.toPoint()-QPoint(15,15),QSize(30,30)));
        center=at-pos();progress=fraction;show();raise();update();
    }
};

class Draw final:public QObject {
    enum State {Idle,Drag,Hand,Held,Pulling,Consume};
    State state=Idle;
    QWidget *v;
    Dashes *ink;
    QPointer<DrawBar> bar;
    InkLayer *layer=nullptr;
    QTimer timer;
    QElapsedTimer still;
    InkSamples raw;
    QPointF anchor,tip,drift;
    std::unique_ptr<QEvent> press;
    HeldShape held;
    std::optional<Shapes::Pull> pull;
    Brush pen{};
    Shapes::Kind kind=Shapes::Kind::Ellipse;
    bool tablet=false,dashed=false,enabled=false;
    InkLayer *overlay(){if(!layer)layer=new InkLayer(v);return layer;}
    void clear(){
        timer.stop();if(layer)layer->dismiss();
        ink->observe(false);raw.points.clear();raw.weights.clear();press.reset();
        pull.reset();held={};
    }
    void finish(){
        if(bar && bar->held==this)bar->held=nullptr;
        state=Idle;clear();
    }
    void cancel(){
        if(state==Idle || state==Consume)return;
        state=state==Hand?Idle:Consume;clear();
    }
    void settings(){
        enabled=bar && (bar->mode->isChecked() || bar->hold->isChecked());
        cancel();
    }
    Shapes::Result draw(QPointF to)const{
        const auto from=raw.points.first();
        if(kind==Shapes::Kind::Line || kind==Shapes::Kind::Arrow)to=Shapes::snap(from,to);
        return Shapes::draw(kind,from,to);
    }
    void preview(){
        overlay()->preview(draw(tip),pen,raw.weights.isEmpty()?1:raw.weights.last());
    }
    void panned(QPointF shift){
        // Entering the other pane nudges its page by half a pixel and back.
        if((state==Hand || pull) && (drift+=shift).manhattanLength()>1)cancel();
        if(state!=Drag)return;
        // The start moves with the paper, the tip stays at the pointer.
        raw.points.first()+=shift;
        preview();
    }
    void sample(QPointF p){
        raw.points<<p;
        const auto d=p-anchor;
        if(raw.points.size()==1 || !still.isValid() || QPointF::dotProduct(d,d)>16){
            anchor=p;still.start();
            if(layer && !layer->isHidden())layer->hide();
        }
        // Do not churn a timer at tablet sampling rates. Recheck the deadline when it wakes.
        if(!timer.isActive() || timer.interval()>300)timer.start(qBound(0,300-int(still.elapsed()),300));
    }
    void pause(){
        if(state!=Hand || !bar || !ink->holding(dashed) || !ink->ready()){cancel();return;}
        const int ms=int(still.elapsed());
        if(ms<300){timer.start(300-ms);return;}
        if((ms>=1000 || !layer || layer->isHidden()) && !bar->handEnabled()){cancel();return;}
        if(ms<1000){
            if((!layer || layer->isHidden()) && !Shapes::recognise(raw.points)){
                timer.start(1000-ms);return;
            }
            overlay()->ring(raw.points.last(),(ms-300)/700.);
            timer.start(qMin(16,1000-ms));return;
        }
        if(layer)layer->hide();
        auto shape=Shapes::recognise(raw.points);
        if(!shape){still.invalidate();return;}
        state=Consume;
        if(!ink->put(press.get(),shape,raw,ink->brush(dashed),&held)){clear();return;}
        tip=raw.points.last();
        ink->observe(false);raw={};press.reset();
        bar->held=this;
        if(!held.paper.isNull()){
            pull.emplace(shape,tip);
            state=Held;
        }
    }
    void adjust(QEvent *e,QPointF p,bool end){
        if(state==Held && !end && pull->beyondThreshold(p))state=Pulling;   // a pen slips as it lifts
        if(end){
            if(state==Pulling && p!=tip){
                state=Consume;
                if(layer)layer->dismiss();
                ink->resize(e,pull->at(p),held);
            }
            finish();
        }else if(state==Pulling){
            overlay()->preview(pull->at(p),held.pen,held.pressure,&held);
        }
    }
public:
    Draw(QWidget *view,Dashes *d):v(view),ink(d),bar(v->window()->findChild<DrawBar*>("PenDotShapeBar")){
        if(!bar)return;
        bar->attach(v);
        timer.setTimerType(Qt::PreciseTimer);timer.setSingleShot(true);
        connect(&timer,&QTimer::timeout,this,&Draw::pause);
        connect(ink,&Dashes::panned,this,&Draw::panned);
        connect(ink,&Dashes::zoomed,this,&Draw::cancel);
        connect(ink,&Dashes::edited,this,&Draw::cancelPull);
        for(auto *b:{bar->mode,bar->hold,bar->ruler,bar->dashed})connect(b,&QAbstractButton::toggled,this,&Draw::settings);
        settings();
    }
    void toolChanged(ToolType tool){
        if(bar)bar->changed(v,tool);
        if(state==Hand || pull || (tool!=ToolType::Pen && tool!=ToolType::Marker))cancel();
    }
    void cancelPull(){if(state==Held || state==Pulling)cancel();}
    bool filter(QEvent *e){
        if(!enabled && state==Idle)return false;
        const auto t=e->type();
        if((t==QEvent::Move || t==QEvent::Resize || t==QEvent::Show || t==QEvent::Hide) && bar)bar->layoutChanged();
        if(t==QEvent::Hide || t==QEvent::WindowDeactivate){cancel();return false;}
        const bool begin=t==QEvent::TabletPress || t==QEvent::MouseButtonPress || t==QEvent::MouseButtonDblClick;
        const bool end=t==QEvent::TabletRelease || t==QEvent::MouseButtonRelease;
        if(!begin && !end && t!=QEvent::TabletMove && t!=QEvent::MouseMove)return false;
        if(!begin && state==Idle)return false;
        const bool stylus=t==QEvent::TabletPress || t==QEvent::TabletMove || t==QEvent::TabletRelease;
        if(!stylus && static_cast<QMouseEvent*>(e)->source()!=Qt::MouseEventNotSynthesized){
            if(tablet && bar && bar->held==this){e->accept();return true;}
            return false;
        }
        auto *s=static_cast<QSinglePointEvent*>(e);
        if((begin || end) && s->button()!=Qt::LeftButton)return false;
        const QPointF p=s->position();
        const bool eraser=stylus && (s->pointingDevice()->pointerType()==QPointingDevice::PointerType::Eraser ||
                                    (begin && s->pointingDevice()->name().contains("eraser",Qt::CaseInsensitive)));
        if(begin){
            if(bar && bar->held)bar->held->finish();
            if(state!=Idle)finish();
            if(!enabled || !bar || eraser || bar->ruler->isChecked())return false;
            const bool mode=bar->mode->isChecked();
            if(!mode && ink->tool!=ToolType::Pen && ink->tool!=ToolType::Marker)return false;
            if(!ink->inside(p,mode))return false;
            tablet=stylus;dashed=bar->dashed->isChecked();
            if(mode){
                if(!bar->focusPaper(v) || (ink->tool!=ToolType::Pen && ink->tool!=ToolType::Marker) || !ink->syncView()){
                    state=Consume;e->accept();return true;
                }
                kind=bar->kind();pen=ink->brush(dashed);raw.points<<p;tip=p;state=Drag;
            }else{
                if(!ink->syncView())return false;
                state=Hand;drift={};press.reset(e->clone());ink->observe(true);
            }
        }else if(tablet!=stylus)return false;
        if(eraser || (!end && !(s->buttons()&Qt::LeftButton)))cancel();
        if(state==Consume){
            if(end || !(s->buttons()&Qt::LeftButton))finish();
            e->accept();return true;
        }
        if(state==Idle)return false;
        if(pull){
            adjust(e,p,end);
            e->accept();return true;
        }
        if(!end && tablet && ink->tool==ToolType::Pen)
            raw.weights<<qBound(.1,static_cast<QTabletEvent*>(e)->pressure(),1.);
        if(state==Hand){
            if(end)cancel();else sample(p);
            return false;
        }
        if(end){
            if(layer)layer->hide();
            auto shape=draw(p);
            state=Idle;
            if(shape && bar && bar->mode->isChecked() && !bar->ruler->isChecked())
                ink->put(e,std::move(shape),raw,pen);
            clear();
        }else if(!begin){tip=p;preview();}
        e->accept();return true;
    }
};

inline void DrawBar::interrupt(){if(held)held->cancelPull();}

#include "draw.moc"
