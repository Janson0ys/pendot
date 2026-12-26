#pragma once
#include <QCheckBox>
#include <QHBoxLayout>
#include <QMenu>
#include <QLabel>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QSettings>
#include <QContextMenuEvent>
#include <QStackedWidget>
#include <QPolygonF>
#include <QScopedValueRollback>
#include <QApplication>
#include <QFileInfo>
#include <QStyle>
#include <QRegularExpression>
#include <QPushButton>
#include "theme.h"

static QString preferencesPath(){
    return QFileInfo(qEnvironmentVariable("SN_PENDOT_STATUS")).absolutePath()+"/preferences.ini";
}
static void toast(QWidget *window, const QString &message,int ms=1050) {
    if(!window || !window->isVisible())return;
    auto *l=window->findChild<QLabel*>("PenDotMessage",Qt::FindDirectChildrenOnly);
    if(!l){
        l=new QLabel(window);
        l->setObjectName("PenDotMessage");
        l->setAttribute(Qt::WA_TransparentForMouseEvents);
        l->setAlignment(Qt::AlignCenter);
        l->setStyleSheet("QLabel#PenDotMessage {background: #29292b; color: white; border-radius: 8px; padding: 6px 14px; font: 14px 'Microsoft YaHei UI';}");
        auto *t=new QTimer(l);t->setSingleShot(true);QObject::connect(t,&QTimer::timeout,l,&QLabel::hide);
    }
    l->setText(message);l->adjustSize();
    l->move(qMax(0,(window->width()-l->width())/2),qMax(5,window->height()-l->height()-54));
    l->show();l->raise();l->findChild<QTimer*>()->start(ms);
}
static bool editable(){
    for(auto *p=QApplication::focusWidget();p;p=p->parentWidget())
        if(p->inherits("QLineEdit")||p->inherits("QTextEdit")||p->inherits("QPlainTextEdit")||p->inherits("QAbstractSpinBox"))return true;
    return false;
}
static QWidget* activePaper(QWidget *w) {
    if(!w || !w->inherits("MainWindow"))return nullptr;
    QWidget* candidate=nullptr;
    for(auto *v:w->findChildren<QWidget*>()) {
        if(!v->inherits("DocumentViewport") || !v->isVisible())continue;
        if(v->parentWidget() && v->parentWidget()->styleSheet().contains("solid transparent"))continue;
        if(v->hasFocus() || v->isAncestorOf(QApplication::focusWidget()))return v;
        if(!candidate||v->underMouse())candidate=v;
    }
    return candidate;
}
static bool allowed(QWidget *win,const char *id) {
    auto *a=action(win,id);return a && a->isEnabled();
}
static bool paneReady(QWidget *v){   // actions run in the active pane
    auto *win=v->window(),*other=activePaper(win);
    if(other==v)return true;
    if(!other)return false;
    runAction(win,v->mapToGlobal(QPoint()).x()<other->mapToGlobal(QPoint()).x()?"view.focus_left_pane":"view.focus_right_pane");
    return activePaper(win)==v;
}
#include "dashes.h"

class Switches final:public QObject {   // SpeedyNote does not count these when it measures its toolbar
    struct One{QWidget *mine,*neighbour;};
    QWidget *bar;
    QList<One> all;   // the first keeps its place longest
    void fit(){
        auto *row=bar->layout();
        const int gap=row->spacing();
        int used=-gap,native=-gap,full=-gap;
        auto own=[this](QWidget *w){for(const auto &o:all)if(o.mine==w)return true;return false;};
        auto width=[](QWidget *w){return qBound(w->minimumWidth(),w->sizeHint().width(),w->maximumWidth());};
        for(int i=0;i<row->count();++i){
            auto *w=row->itemAt(i)->widget();
            if(!w || own(w))continue;
            if(!w->isHidden())used+=width(w)+gap;
            if(i==0 || i==row->count()-1)continue;   // the two pagers
            native+=w->sizeHint().width()+gap;
            full+=width(w)+gap;
        }
        // Toolbar::naturalContentWidth counts neither our buttons nor the fixed-width gaps.
        // When even Shape would be squeezed out, let the host page its own groups.
        const bool page=all.size()==3 && full+8+width(all.first().mine)+gap>bar->width();
        const int margin=page?qMax(4,(bar->width()-native)/2+1):4;
        if(row->contentsMargins().left()!=margin)row->setContentsMargins(margin,4,margin,4);
        used+=2*margin;
        bool room=true;
        for(const auto &o:all){
            const int more=width(o.mine)+gap;
            const bool show=room && !o.neighbour->isHidden() && used+more<=bar->width();
            if(show)used+=more;
            else room=false;
            if(show==o.mine->isHidden())o.mine->setVisible(show);
        }
    }
public:
    explicit Switches(QWidget *toolbar):QObject(toolbar),bar(toolbar){setObjectName("PenDotSwitches");bar->installEventFilter(this);}
    void add(QWidget *mine,QWidget *neighbour){all.prepend({mine,neighbour});fit();}
    bool eventFilter(QObject *,QEvent *e) override {
        if(e->type()==QEvent::Resize||e->type()==QEvent::LayoutRequest||e->type()==QEvent::Show)fit();
        return false;
    }
};
#include "draw.h"

static QCheckBox* addSwitch(QWidget *bar,const char *name,const QString &after,const QString &on,const QString &off) {
    auto *row=qobject_cast<QHBoxLayout*>(bar->layout());if(!row)return nullptr;
    for(auto *b:bar->findChildren<QAbstractButton*>()){
        if(!b->toolTip().endsWith(after)||row->indexOf(b)<0)continue;
        auto *button=new QCheckBox(off,bar);
        button->setObjectName(name);
        button->setFixedHeight(30);
        button->setFocusPolicy(Qt::NoFocus);
        button->setCursor(Qt::PointingHandCursor);
        QObject::connect(button,&QCheckBox::toggled,button,[button,on,off](bool set){button->setText(set?on:off);});
        row->insertWidget(row->indexOf(b)+1,button);
        auto *room=bar->findChild<QObject*>("PenDotSwitches",Qt::FindDirectChildrenOnly);
        static_cast<Switches*>(room?room:new Switches(bar))->add(button,b);
        return button;
    }
    return nullptr;
}
static void installSwitch(QWidget *win) {
    auto *bar=part(win,"Toolbar");if(!bar||bar->findChild<QCheckBox*>("PenDotInclude"))return;
    auto *images=addSwitch(bar,"PenDotInclude","(L)",QStringLiteral("包含图片"),QStringLiteral("仅选笔迹"));
    if(!images)return;
    images->setToolTip(QStringLiteral("打开后可点选或圈选图片。关闭后套索只选笔迹。"));
    images->setAccessibleName(QStringLiteral("套索包含图片"));
    images->setChecked(QSettings(preferencesPath(),QSettings::IniFormat).value("selection/images",true).toBool());
    QObject::connect(images,&QCheckBox::toggled,images,[win](bool on){
        QSettings(preferencesPath(),QSettings::IniFormat).setValue("selection/images",on);
        if(auto *v=activePaper(win);v && v->property("pdUnified").toBool()){
            if(!on && v->property("pdTool").toInt()==int(ToolType::ObjectSelect))runAction(win,"tool.lasso");
        }
        toast(win,on?QStringLiteral("套索 · 包含图片"):QStringLiteral("套索 · 仅选笔迹"));
    });
    if(!action(win,"edit.undo")||!action(win,"edit.redo"))return;
    auto *dashed=addSwitch(bar,"PenDotDash","(/)",QStringLiteral("虚线"),QStringLiteral("实线"));
    if(!dashed)return;
    dashed->setToolTip(QStringLiteral("点一下切换实线和虚线。钢笔、荧光笔、直线和图形都有效。"));
    dashed->setAccessibleName(QStringLiteral("虚线"));
    QObject::connect(dashed,&QCheckBox::toggled,dashed,[win](bool on){toast(win,on?QStringLiteral("虚线"):QStringLiteral("实线"));});
    new UndoLines(win,bar);
    for(auto *b:bar->findChildren<QAbstractButton*>())
        if(b->inherits("ToggleButton") && b->toolTip().endsWith("(/)") && bar->layout()->indexOf(b)>=0){
            new DrawBar(win,bar,b,dashed);
            break;
        }
    Theme::refresh(bar);
}

enum class Stored { Empty, Ink, Image };
static Stored stored=Stored::Empty;

class Selection final:public QObject {
    Q_OBJECT
    QWidget *v;
    Dashes *dashes;
    Draw draw;
    ToolType tool=ToolType::Pen,back=ToolType::Pen;
    bool ink=false, unified=false, internal=false,tracking=false,down=false,consumeUp=false;
    bool receiving=false,modified=false,clipboardOK=false, otherClick=false;
    bool touching=false;   // a stroke is being written, whatever the tool
    int later=0;           // side key pressed meanwhile: 1 lower, 2 upper
    QPointer<QMenu> openMenu;
    QPolygonF loop,previousLoop;   // loop: viewport pixels. previousLoop: document units, so it survives scrolling.
    bool outside=false;
    static inline QPointer<Selection> waiting;   // the viewport whose copy is waiting for a tap
    QElapsedTimer menuAt;
    QPointF pan;
    bool gotPan=false;
    int page=-1;
    QWidget *win() const{return v->window();}
    bool selecting()const{return tool==ToolType::Lasso || tool==ToolType::ObjectSelect;}
    bool images()const {
        auto *b=win()->findChild<QCheckBox*>("PenDotInclude");return b&&b->isChecked();
    }
    bool hasObject()const{return tool==ToolType::ObjectSelect && allowed(win(),"object.bring_front");}
    bool selected()const{return hasObject()||(tool==ToolType::Lasso && ink);}
    bool fire(const char *key){return runAction(win(),key);}
    void unifiedMode(bool on){unified=on;v->setProperty("pdUnified",on);}
    void returnToWrite(){
        receiving=false;tracking=false;previousLoop.clear();unifiedMode(false);
        fire(back==ToolType::Marker?"tool.marker":"tool.pen");
        toast(win(),back==ToolType::Marker?QStringLiteral("荧光笔"):QStringLiteral("钢笔"),820);
    }
    void mouse(const QPointF &p,QEvent::Type t) {
        QMouseEvent ev(t,p,v->mapToGlobal(p), t==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                       t==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(v,&ev);
    }
    bool camera(QPointF &origin,qreal &unit){   // document point = origin + pixel * unit
        gotPan=false;QPointF c;
        if(!QMetaObject::invokeMethod(v,"scrollBy",Qt::DirectConnection,Q_ARG(QPointF,QPointF()),Q_ARG(bool,false))||!gotPan||
           !QMetaObject::invokeMethod(v,"currentCenterPosition",Qt::DirectConnection,Q_RETURN_ARG(QPointF,c)))return false;
        origin=pan;unit=(c.x()-pan.x())/(v->width()/2.);
        return qIsFinite(unit)&&unit>0;
    }
    QPolygonF convert(const QPolygonF &path,bool toDocument){
        QPointF o;qreal u=1;QPolygonF out;
        if(camera(o,u))for(const auto &p:path)out<<(toDocument?o+p*u:(p-o)/u);
        return out;
    }
    // The canvas shows an open hand beside the pages. It allows some slack around each page.
    bool besidePage(const QPointF &p){
        QMouseEvent ev(QEvent::MouseMove,p,v->mapToGlobal(p),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(v,&ev);
        return v->cursor().shape()==Qt::OpenHandCursor;
    }
    bool ontoPage(QPointF &p){
        constexpr qreal EDGE=6.2,INWARD=7;   // the canvas allows 6 px; step back a little further than that
        if(besidePage(p)){
            // Changing the tool is what makes the canvas drop the hand again.
            const bool lasso=tool==ToolType::Lasso;
            fire(lasso?"object.mode_select":"tool.lasso");fire(lasso?"tool.lasso":"object.mode_select");
            return false;
        }
        for(const QPointF d:{QPointF(1,0),QPointF(-1,0),QPointF(0,1),QPointF(0,-1)})
            if(besidePage(p+d*EDGE))p-=d*INWARD;
        besidePage(p);
        return true;
    }
    void tap(const QPointF &p){
        mouse(p,QEvent::MouseButtonPress);mouse(p,QEvent::MouseButtonRelease);
    }
    bool pick(const QPolygonF &path,bool retryInk=false){
        if(!images()||path.isEmpty()||!v->isVisible()||!win()->isActiveWindow())return false;
        QScopedValueRollback<bool> lock(internal,true);
        const QRectF box=path.boundingRect();
        bool single=box.width()<7 && box.height()<7;
        if(!single && (box.width()<12||box.height()<12))return false;
        QList<QPointF> probes;
        if(single || path.containsPoint(box.center(),Qt::OddEvenFill))probes<<box.center();
        if(!single){
            for(qreal y:{.25,.75,.5,.12,.88})for(qreal x:{.25,.75,.5,.12,.88}){
                QPointF p(box.x()+box.width()*x,box.y()+box.height()*y);
                if(!probes.contains(p) && path.containsPoint(p,Qt::OddEvenFill))probes<<p;
            }
        }
        if(probes.isEmpty())return false;
        if(!fire("object.mode_select")||tool!=ToolType::ObjectSelect)return false;
        for(auto p:probes) {
            if(!v->rect().contains(p.toPoint())||v->childAt(p.toPoint()))continue;
            tap(p);
            if(hasObject()){
                unifiedMode(true);
                toast(win(),QStringLiteral("已选中 · 拖动移动，右键或笔下键编辑"),1400);
                return true;
            }
        }
        fire("tool.lasso");
        if(retryInk && path.size()>=3) {
            mouse(path.first(),QEvent::MouseButtonPress);
            for(int i=1;i<path.size();++i)mouse(path[i],QEvent::MouseMove);
            mouse(path.last(),QEvent::MouseButtonRelease);
        }
        return false;
    }
    void afterLoop(QPolygonF path) {
        if(!unified||tool!=ToolType::Lasso||!v->isVisible()||down||!win()->isActiveWindow())return;
        if(ink){   // still set after a release: the selection was only moved, keep the loop that made it
            if(previousLoop.isEmpty() && path.size()>=3)previousLoop=convert(path,true);
            return;
        }
        previousLoop.clear();
        if(images())pick(path);
    }
    void arm(){
        if(stored==Stored::Empty)return;
        receiving=true;waiting=this;
        toast(win(),stored==Stored::Image?QStringLiteral("点一下放图片，点的位置是左上角 · Esc 取消"):QStringLiteral("点一下放置 · Esc 取消"),2800);
    }
    bool put(QPoint p){
        outside=false;
        if(stored==Stored::Empty || !win()->isActiveWindow()||!v->isVisible()||!v->rect().contains(p)||v->childAt(p))return false;
        QScopedValueRollback<bool> lock(internal,true);
        v->setFocus(Qt::OtherFocusReason);
        if(!paneReady(v))return false;
        modified=false;
        if(stored==Stored::Image){
            // Non-image subtype forces the native object clipboard instead of a stale system screenshot.
            if(!fire("object.mode_text") || !fire("object.mode_select") || tool!=ToolType::ObjectSelect)return false;
            // A fresh selection gesture establishes the target page even in two-column layout.
            if(hasObject()){fire("tool.lasso");fire("object.mode_text");fire("object.mode_select");}
            if(tool!=ToolType::ObjectSelect)return false;
            QPointF spot=p;
            if(!ontoPage(spot)){outside=true;return false;}
            p=spot.toPoint();
            const QPoint gp=v->mapToGlobal(p);
            if(QLineF(QCursor::pos(),gp).length()>2)QCursor::setPos(gp);
            tap(p);
            modified=false;
            fire("edit.paste");
            const bool inserted=modified && hasObject();
            fire("object.mode_image");fire("object.mode_select");
            return inserted;
        }
        if(!fire("tool.lasso")||tool!=ToolType::Lasso)return false;
        QPointF spot=p,old;qreal z=1;
        if(!ontoPage(spot)){outside=true;return false;}
        if(!camera(old,z))return false;
        const QPointF center(v->width()/2.,v->height()/2.);
        auto setPan=[&](QPointF x){return QMetaObject::invokeMethod(v,"setPanOffset",Qt::DirectConnection,Q_ARG(QPointF,x),Q_ARG(bool,false));};
        if(!setPan(old+(spot-center)*z))return false;
        modified=false;
        const bool ok=QMetaObject::invokeMethod(v,"pasteLassoSelection",Qt::DirectConnection);
        setPan(old);
        return ok&&(modified||ink);
    }
    void command(QString id){
        if(!v->isVisible()||!win()->isActiveWindow()||!selecting())return;
        receiving=false;
        if(id=="paste"){arm();return;}
        if(id=="write"){returnToWrite();return;}
        if(!selected())return;
        if(id=="image"){
            const QPolygonF savedPath=convert(previousLoop,false);
            if(!pick(savedPath,true))toast(win(),QStringLiteral("圈内未找到可选图片"));
            return;
        }
        if(id=="move"){toast(win(),QStringLiteral("按住选中内容拖动 · 拖动边角可缩放"),1600);return;}
        v->setFocus();
        if(id=="copy" || id=="cut"){
            clipboardOK=false;
            if(!fire("edit.copy")||!clipboardOK){toast(win(),QStringLiteral("未复制，原内容已保留"));return;}
            if(id=="cut" && !fire("edit.delete")){toast(win(),QStringLiteral("已复制，未剪切"));return;}
            arm();
        }else if(id=="delete"&&fire("edit.delete")){
            toast(win(),QStringLiteral("已删除 · 第 2 键撤销"));
        }
    }
    void menu(QPoint global) {
        if(openMenu||!selecting()||!v->isVisible())return;
        if(!v->rect().contains(v->mapFromGlobal(global)))global=v->mapToGlobal(v->rect().center());
        auto *m=new QMenu(win());openMenu=m;
        m->setObjectName("PenDotEdit");m->setAttribute(Qt::WA_DeleteOnClose);
        m->setAttribute(Qt::WA_TranslucentBackground);
        m->setStyleSheet(Theme::menu(Look::of(v))+"QMenu{font:14px 'Microsoft YaHei UI';}QMenu::item{min-width:94px;}");
        const bool sel=selected();
        auto add=[&](QString label, QString op,bool enabled=true){
            auto *a=m->addAction(label);a->setObjectName("pd."+op);a->setEnabled(enabled);
            connect(a,&QAction::triggered,this,[this,op]{
                if(openMenu)openMenu->close();
                QTimer::singleShot(0,this,[this,op]{command(op);});
            });
        };
        add(QStringLiteral("复制"),"copy",sel);
        add(QStringLiteral("剪切"),"cut",sel);
        add(QStringLiteral("粘贴"),"paste",stored!=Stored::Empty);
        add(QStringLiteral("移动"),"move",sel);
        if(ink && images() && !previousLoop.isEmpty())add(QStringLiteral("改选圈内图片"),"image");
        m->addSeparator();add(QStringLiteral("删除"),"delete",sel);
        add(QStringLiteral("返回书写"),"write");
        menuAt.start();m->popup(global+QPoint(3,3));
    }

private slots:
    void onTool(ToolType next) {
        const bool wasSelect=selecting();
        if(next==ToolType::Pen || next==ToolType::Marker)back=next;
        tool=dashes->tool=next;v->setProperty("pdTool",int(tool));
        draw.toolChanged(next);
        if(tool!=ToolType::Lasso){ink=false;tracking=false;}
        if(tool==ToolType::Lasso)unifiedMode(true);
        if(!selecting()){
            unifiedMode(false);receiving=false;
            if(!internal && waiting && waiting->win()==win() && activePaper(win())==v)waiting->receiving=false;
        }
        if(!internal && tool==ToolType::Lasso && !wasSelect)
            toast(win(),images()?QStringLiteral("圈选笔迹或点选图片 · 下键打开菜单"):QStringLiteral("仅圈选笔迹 · 下键打开菜单"),1550);
    }
    void onInk(bool flag){ink=flag;if(!ink)previousLoop.clear();}
    void onCopyInk(bool value){if(value){clipboardOK=true;stored=Stored::Ink;}else if(stored==Stored::Ink)stored=Stored::Empty;}
    void onCopyImage(bool value){if(value){clipboardOK=true;stored=Stored::Image;}else if(stored==Stored::Image)stored=Stored::Empty;}
    void onPage(int n){page=n;}
    void onPan(QPointF pt){pan=pt;gotPan=true;}
    void onModified(){modified=true;}
public:
    explicit Selection(QWidget *paper):QObject(paper),v(paper),dashes(new Dashes(paper)),draw(v,dashes) {   // its filter runs after this one
        setObjectName("PenDotSelection");
        connect(v,SIGNAL(toolChanged(ToolType)),this,SLOT(onTool(ToolType)));
        connect(v,SIGNAL(lassoSelectionChanged(bool)),this,SLOT(onInk(bool)));
        connect(v,SIGNAL(strokeClipboardChanged(bool)),this,SLOT(onCopyInk(bool)));
        connect(v,SIGNAL(objectClipboardChanged(bool)),this,SLOT(onCopyImage(bool)));
        connect(v,SIGNAL(currentPageChanged(int)),this,SLOT(onPage(int)));
        connect(v,SIGNAL(panChanged(QPointF)),this,SLOT(onPan(QPointF)));
        connect(v,SIGNAL(documentModified()),this,SLOT(onModified()));
        dashes->pixel=[this]{QPointF o;qreal u=0;return camera(o,u)?u:0;};
        v->installEventFilter(this);
    }
    static Selection* of(QWidget *paper) {
        if(!paper)return nullptr;
        auto *s=paper->findChild<Selection*>("PenDotSelection",Qt::FindDirectChildrenOnly);
        return s?s:new Selection(paper);
    }
    void side(bool upper) {
        if(down||touching){later=upper?2:1;return;}   // finish the stroke first
        if(openMenu){   // the key that opened the menu closes it, the upper key goes on to writing
            openMenu->close();
            if(!upper)return;
        }
        if(upper) {
            if(selecting())returnToWrite();
            else {v->setFocus();fire("tool.lasso");}
        } else if(selecting()){
            menu(QCursor::pos());
        } else if(tool==ToolType::Eraser)returnToWrite();
        else if(fire("tool.eraser"))toast(win(),QStringLiteral("橡皮擦"),800);
    }
    bool eventFilter(QObject *,QEvent *e) override {
        if(internal||Dashes::own())return false;
        const auto type=e->type();
        if(type==QEvent::Hide || type==QEvent::WindowDeactivate){
            down=tracking=otherClick=consumeUp=touching=false;later=0;
            if(type==QEvent::Hide && receiving){   // the prompt would promise a tap that now just writes
                receiving=false;
                if(auto *l=win()->findChild<QLabel*>("PenDotMessage",Qt::FindDirectChildrenOnly))l->hide();
            }
        }
        if(type==QEvent::TabletPress||type==QEvent::MouseButtonPress||type==QEvent::MouseButtonDblClick)
            touching=static_cast<QSinglePointEvent*>(e)->button()==Qt::LeftButton;
        else if(type==QEvent::TabletRelease||type==QEvent::MouseButtonRelease||
                (type==QEvent::TabletMove && static_cast<QTabletEvent*>(e)->buttons()==Qt::NoButton)){
            touching=false;
            if(later)QTimer::singleShot(60,this,[this,upper=later==2]{if(v->isVisible() && win()->isActiveWindow())side(upper);});
            later=0;
        }
        // Copied in the other pane: the next tap here places it.
        if(!receiving && !consumeUp && waiting && waiting!=this && waiting->receiving && waiting->win()==win() &&
           (type==QEvent::MouseButtonPress||type==QEvent::TabletPress)){
            const auto *s=static_cast<QSinglePointEvent*>(e);
            if(s->button()==Qt::LeftButton && !v->childAt(s->position().toPoint()) &&
               !(type==QEvent::MouseButtonPress && static_cast<QMouseEvent*>(e)->source()!=Qt::MouseEventNotSynthesized)){
                waiting->receiving=false;waiting=this;receiving=true;
            }
        }
        if(!receiving && !consumeUp && draw.filter(e))return true;
        if(!selecting() && !receiving && !consumeUp)return false;
        if(type==QEvent::KeyPress && static_cast<QKeyEvent*>(e)->key()==Qt::Key_Escape && receiving){
            receiving=false;toast(win(),QStringLiteral("已取消点放"));e->accept();return true;
        }
        if(type==QEvent::ContextMenu){
            auto *c=static_cast<QContextMenuEvent*>(e);
            if(v->childAt(c->pos()))return false;
            if(!otherClick && (!menuAt.isValid()||menuAt.elapsed()>400))menu(c->globalPos());
            e->accept();return true;
        }
        const bool press=type==QEvent::MouseButtonPress||type==QEvent::TabletPress||type==QEvent::MouseButtonDblClick;
        const bool release=type==QEvent::MouseButtonRelease||type==QEvent::TabletRelease;
        if(!press && !release && type!=QEvent::TabletMove && type!=QEvent::MouseMove)return false;
        QPointF p;Qt::MouseButton button;
        if(type==QEvent::TabletPress||type==QEvent::TabletRelease||type==QEvent::TabletMove){
            auto *t=static_cast<QTabletEvent*>(e);p=t->position();button=t->button();
        }else{
            auto *m=static_cast<QMouseEvent*>(e);p=m->position();button=m->button();
            if(m->source()==Qt::MouseEventSynthesizedBySystem||m->source()==Qt::MouseEventSynthesizedByQt)return false;
        }
        if(press&&v->childAt(p.toPoint()))return false;
        if(button==Qt::RightButton || otherClick) {
            if(press)otherClick=true;
            if(release){otherClick=false;menu(v->mapToGlobal(p.toPoint()));}
            e->accept();return true;
        }
        if(consumeUp) {
            if(release){
                consumeUp=false;down=false;receiving=false;
                QTimer::singleShot(0,this,[this,p]{
                    if(put(p.toPoint()))toast(win(),QStringLiteral("已粘贴 · 拖动调整位置"));
                    else if(outside){
                        receiving=true;waiting=this;
                        toast(win(),QStringLiteral("这里在纸外，请点在纸面内 · Esc 取消"),2800);
                    }else toast(win(),QStringLiteral("没有放下，请在纸面内重试"));
                });
            }
            e->accept();return true;
        }
        if((press||release)&&button!=Qt::LeftButton)return false;
        if(press) {
            down=true;
            if(receiving){consumeUp=true;e->accept();return true;}
            if(tool==ToolType::Lasso && unified){
                loop.clear();loop<<p;tracking=true;
            }
        }
        if(tracking && down && QLineF(loop.last(),p).length()>3)loop<<p;
        if(release) {
            down=false;
            if(tracking){
                tracking=false;
                const auto path=loop;
                QTimer::singleShot(0,this,[this,path]{afterLoop(path);});
            }else if(tool==ToolType::ObjectSelect && unified){
                QTimer::singleShot(0,this,[this]{
                    if(tool==ToolType::ObjectSelect&&unified&&!hasObject()&&!down)fire("tool.lasso");
                });
            }
        }
        return false;
    }
};


#include "selection.moc"

