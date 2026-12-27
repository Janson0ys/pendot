#pragma once
#include "native.h"
#include "motion.h"
#include "toolicons.h"
#include <QGraphicsOpacityEffect>

class PenGroup final:public QObject {
    Q_OBJECT
    class Dash final:public QCheckBox {
        bool hitButton(const QPoint &p)const override{return rect().contains(p);}
    public:
        using QCheckBox::QCheckBox;
    };
    struct Tool {
        QWidget *box,*strip;
        QAbstractButton *icon;
        QList<QWidget*> colors;
        QGraphicsOpacityEffect *fade;
        int pressX=-1;
    };
    Tool tools[4]{},*active=nullptr;
    QWidget *bar;
    QHBoxLayout *row;
    QCheckBox *dash=nullptr;
    QFrame *divider=nullptr;
    QPixmap dashIcon;
    QColor dashTint;
    Look look;
    QTimer idle;
    QPointer<QWidget> writingOn;
    bool closing=false,overdue=false;
    qreal widthPart=0,mark=1;
    int anchor=0;

    void moveDash(Tool &t){
        if((&t!=&tools[0] && &t!=&tools[1]) || dash->parentWidget()==t.strip)return;
        auto *layout=static_cast<QHBoxLayout*>(t.strip->layout());
        auto *like=t.strip->findChild<QFrame*>(QString(),Qt::FindDirectChildrenOnly);
        divider->setFixedSize(like->minimumSize());
        divider->setStyleSheet(like->styleSheet());
        for(QWidget *w:QList<QWidget*>{divider,dash}){
            w->setParent(t.strip);
            layout->addWidget(w,0,Qt::AlignVCenter);
            w->show();
        }
    }
    void paintDash(){
        const bool on=dash->isChecked(),hot=dash->underMouse();
        const QColor ink=on||hot?look.text:look.quiet;
        QPainter p(dash);p.setRenderHint(QPainter::Antialiasing);
        if(on || hot){
            p.setPen(on?QPen(look.accent):QPen(Qt::NoPen));
            p.setBrush(on?(look.dark()?0x1f2d42:0xe8f0fe):(look.dark()?0x3a3c40:0xe6e8eb));
            p.drawRoundedRect(QRectF(dash->rect()).adjusted(.5,.5,-.5,-.5),4,4);
        }
        const QColor tint=on?look.accent:ink;
        if(tint!=dashTint || dashIcon.devicePixelRatio()!=dash->devicePixelRatioF()){
            dashTint=tint;
            dashIcon=tintedSvg(ToolIcons::source(on?"line-dashed":"line-solid"),tint,{16,16},dash->devicePixelRatioF());
        }
        p.drawPixmap(10,7,dashIcon);
        p.setPen(ink);p.drawText(QRect(30,0,30,30),Qt::AlignLeft|Qt::AlignVCenter,dash->text());
    }
    void paintBox(const Tool &t){
        auto *b=t.icon;
        QPainter p(t.box);p.setRenderHint(QPainter::Antialiasing);
        if(b->isChecked()){
            p.setPen(look.accent);p.setBrush(look.dark()?Qt::black:Qt::white);
        }else if(b->isDown() || b->underMouse()){
            p.setPen(Qt::NoPen);
            p.setBrush(b->isDown()?(look.dark()?0x222427:0xd9dce1):(look.dark()?0x3a3c40:0xe6e8eb));
        }else return;
        p.drawRoundedRect(QRectF(t.box->rect()).adjusted(.5,.5,-.5,-.5),6,6);
    }
    void paintIcon(const Tool &t){
        auto *b=t.icon;
        QPainter p(b);
        const qreal opacity=active==&t?mark:1;
        QRect icon(QPoint(),b->iconSize());
        icon.moveCenter(b->rect().center()-QPoint(0,t.colors.isEmpty()?0:qRound(2*opacity)));
        b->icon().paint(&p,icon,Qt::AlignCenter,b->isEnabled()?QIcon::Normal:QIcon::Disabled);
        if(t.colors.isEmpty() || !opacity)return;
        auto *preset=t.colors.first();
        for(auto *w:t.colors)if(w->property("selected").toBool()){preset=w;break;}
        const auto c=preset->property("color").value<QColor>();
        const qreal l=.2126*c.redF()+.7152*c.greenF()+.0722*c.blueF();
        const bool edge=look.dark()?l<.18:l>.65;
        const bool split=dash->isChecked();
        p.setOpacity(opacity);p.setRenderHint(QPainter::Antialiasing);
        p.setBrush(c);p.setPen(edge?QPen(look.dark()?QColor(255,255,255,140):QColor(27,27,27,107)):QPen(Qt::NoPen));
        for(int i=0;i<(split?3:1);++i){
            QRectF r(7+i*8,edge?29:30,split?6:22,edge?4:3);
            if(edge)r.adjust(.5,.5,-.5,-.5);
            p.drawRoundedRect(r,1.5,1.5);
        }
    }
    void pin(){
        // Reserve the old left gap, but let it shrink to zero before any control is squeezed.
        auto *space=row->itemAt(1)->spacerItem();
        const int gap=active?qMax(0,anchor-row->contentsMargins().left()):0;
        if(row->stretch(1)==(active?0:1) && space->sizeHint().width()==gap)return;
        row->setStretch(1,active?0:1);
        space->changeSize(gap,0,active?QSizePolicy::Preferred:QSizePolicy::Expanding,QSizePolicy::Minimum);
        row->invalidate();
    }
    void place(){
        // Keep the presets at their natural size. Only their parent's clip moves.
        auto *s=active->strip;
        const int width=s->sizeHint().width();
        s->setGeometry(38,0,width,36);
        active->box->setFixedWidth(36+qRound((2+width)*widthPart));
    }
    Q_SLOT void keep(){
        if(!active || closing)return;
        overdue=false;
        idle.start(5000);
    }
    void timeout(){
        if(!active || closing)return;
        if(writingOn){overdue=true;return;}
        // The cursor stays where a pen was lifted, so resting on the tools does not hold them open.
        if(QApplication::activeModalWidget() || QApplication::activePopupWidget() ||
           QApplication::mouseButtons()!=Qt::NoButton)keep();
        else slide(false);
    }
private slots:
    void collapse(){
        if(!active)return;
        if(auto *a=findChild<QVariantAnimation*>("PenDotDrawer",Qt::FindDirectChildrenOnly))a->stop();
        idle.stop();
        auto *t=active;active=nullptr;
        closing=false;mark=1;widthPart=0;
        Native::setExpanded(t->box,false);
        t->box->setFixedWidth(36);t->fade->setOpacity(0);
        t->icon->update();t->box->update();pin();
        bar->updateGeometry();
    }
    void nativeChange(bool on){
        auto *box=static_cast<QWidget*>(sender());
        // Toolbar measures the new sizeHint synchronously right after this signal.
        if(on && (!active || active->box!=box))Native::setExpanded(box,false);
        if(!on && active && active->box==box)collapse();
    }
private:
    void slide(bool open){
        closing=!open;
        if(open)keep();else idle.stop();
        const int duration=open?180:150;
        const qreal from=widthPart,line=mark,alpha=active->fade->opacity();
        active->fade->setEnabled(true);
        animate(this,"PenDotDrawer",0,duration,writingOn?0:duration,[=,this](qreal ms){
            auto blend=[ms](qreal a,qreal b,int delay,int length){
                const qreal t=qBound(0.,(ms-delay)/length,1.);
                return b+(a-b)*(1-t)*(1-t)*(1-t);
            };
            widthPart=blend(from,open?1:0,0,duration);
            mark=blend(line,open?0:1,open?0:70,80);
            active->fade->setOpacity(blend(alpha,open?1:0,open?40:0,open?120:70));
            active->icon->update();place();
        },[this,open]{
            if(open)active->fade->setEnabled(false);
            else collapse();
        },QEasingCurve::Linear);
    }
    void open(Tool &t,int x){
        if(active==&t){
            if(closing)slide(true);else keep();
            return;
        }
        collapse();
        row->activate();
        // Clicking to the right of another drawer removes that drawer before clicked().
        anchor=tools[0].box->x()+x-t.box->x();
        active=&t;pin();
        Native::setExpanded(t.box,true);
        bar->updateGeometry();t.box->update();
        slide(true);
    }
    void setup(Tool &t){
        // The host's layout would redistribute the shortage over the icon and presets.
        t.box->layout()->setEnabled(false);
        t.icon->setGeometry(0,0,36,36);
        Native::setExpanded(t.box,false);t.box->setFixedWidth(36);
        t.fade=new QGraphicsOpacityEffect(t.strip);
        t.fade->setOpacity(0);t.strip->setGraphicsEffect(t.fade);
        t.box->installEventFilter(this);t.icon->installEventFilter(this);t.strip->installEventFilter(this);
        for(auto *b:t.strip->findChildren<QWidget*>(QString(),Qt::FindDirectChildrenOnly)){
            b->installEventFilter(this);
            // The host's earlier slot returns only after the modal editor closes.
            if(b->inherits("ColorPresetButton") || b->inherits("ThicknessPresetButton"))
                connect(b,SIGNAL(editRequested()),this,SLOT(keep()));
            if(!b->inherits("ColorPresetButton"))continue;
            t.colors<<b;
            connect(b,SIGNAL(colorChanged(QColor)),t.icon,SLOT(update()));
            connect(b,SIGNAL(selectedChanged(bool)),t.icon,SLOT(update()));
        }
        connect(t.box,SIGNAL(expandedChanged(bool)),this,SLOT(nativeChange(bool)),Qt::DirectConnection);
        connect(t.icon,&QAbstractButton::toggled,this,[this,&t](bool on){
            if(on)moveDash(t);
            else if(active==&t)collapse();
            t.box->update();
        });
        connect(t.icon,&QAbstractButton::pressed,this,[&t]{t.pressX=t.box->x();});
        connect(t.icon,&QAbstractButton::clicked,this,[this,&t]{
            if(!t.icon->isChecked())return;
            if(active==&t && !closing)slide(false);
            else open(t,t.pressX<0?t.box->x():t.pressX);
            t.pressX=-1;
        });
    }
    explicit PenGroup(QWidget *toolbar):QObject(toolbar),bar(toolbar),row(static_cast<QHBoxLayout*>(bar->layout())),look(Look::of(bar)){
        idle.setSingleShot(true);idle.setTimerType(Qt::PreciseTimer);
        connect(&idle,&QTimer::timeout,this,&PenGroup::timeout);
    }
    bool eventFilter(QObject *obj,QEvent *e)override{
        const auto type=e->type();
        if(type==QEvent::Paint){
            if(obj==dash){paintDash();return true;}
            for(auto &t:tools){
                if(obj==t.box){paintBox(t);return true;}
                if(obj==t.icon){paintIcon(t);return true;}
            }
        }
        if(obj==bar){
            if(type==QEvent::Show || type==QEvent::StyleChange || type==QEvent::PaletteChange){
                look=Look::of(bar);
                for(auto &t:tools){t.box->update();t.icon->update();}
                dash->update();
            }
            if(active && (type==QEvent::Resize || type==QEvent::LayoutRequest))pin();
            if(type==QEvent::WindowActivate)keep();
        }
        if(type==QEvent::Enter || type==QEvent::Leave || type==QEvent::MouseButtonPress || type==QEvent::MouseButtonRelease)
            for(auto &t:tools)if(obj==t.icon)t.box->update();
        if(!active)return false;
        if(type==QEvent::LayoutRequest && obj==active->strip)place();
        if((obj!=bar && (type==QEvent::Enter || type==QEvent::Leave)) ||
           type==QEvent::TabletPress || type==QEvent::TabletRelease ||
           type==QEvent::MouseButtonPress || type==QEvent::MouseButtonRelease)keep();
        return false;
    }
public:
    static PenGroup *install(QWidget *bar){
        if(!Native::ready() || !qobject_cast<QHBoxLayout*>(bar->layout()))return nullptr;
        auto *g=new PenGroup(bar);
        int i=0;
        for(const char *name:{"PenSubToolbar","MarkerSubToolbar","EraserSubToolbar","HighlighterSubToolbar"}){
            auto &t=g->tools[i++];
            t.strip=part(bar,name);
            t.box=t.strip?t.strip->parentWidget():nullptr;
            if(!t.box || !t.box->inherits("ExpandableToolButton") ||
               !(t.icon=t.box->findChild<QAbstractButton*>(QString(),Qt::FindDirectChildrenOnly))){
                delete g;return nullptr;
            }
        }
        for(auto &t:g->tools)g->setup(t);
        g->divider=new QFrame(bar);g->divider->setFrameShape(QFrame::VLine);g->divider->setFrameShadow(QFrame::Plain);
        auto *d=g->dash=new Dash(QStringLiteral("实线"),bar);
        d->setObjectName("PenDotDash");d->setFixedSize(66,30);
        d->setFocusPolicy(Qt::NoFocus);d->setCursor(Qt::PointingHandCursor);d->setAttribute(Qt::WA_Hover);
        QFont font("Microsoft YaHei UI");font.setPixelSize(13);d->setFont(font);
        d->installEventFilter(g);
        connect(d,&QCheckBox::toggled,g,[g,d](bool on){
            d->setText(on?QStringLiteral("虚线"):QStringLiteral("实线"));
            for(auto &t:g->tools)t.icon->update();
            g->keep();
        });
        g->moveDash(g->tools[g->tools[1].icon->isChecked()?1:0]);
        bar->installEventFilter(g);
        for(auto *o:bar->window()->findChildren<QObject*>())if(o->inherits("SplitViewManager")){
            connect(o,SIGNAL(activeViewportChanged(DocumentViewport*)),g,SLOT(collapse()));
            break;
        }
        return g;
    }
    QCheckBox *dashButton()const{return dash;}
    static void writing(QWidget *v,bool down){
        auto *g=v->window()->findChild<PenGroup*>();
        if(!g)return;
        if(down)g->writingOn=v;
        else if(g->writingOn==v){
            g->writingOn=nullptr;
            if(g->active && g->overdue)g->idle.start(0);
        }
    }
    void modes(QAbstractButton *line,QAbstractButton *shape){
        connect(line,&QAbstractButton::toggled,this,&PenGroup::collapse);
        connect(shape,&QAbstractButton::toggled,this,&PenGroup::collapse);
    }
    void board(){
        row->activate();
        for(auto &t:tools)if(t.icon->isChecked()){open(t,t.box->x());return;}
    }
};

static void openPenGroup(QWidget *win){
    if(auto *g=win->findChild<PenGroup*>())g->board();
}

#include "pengroup.moc"
