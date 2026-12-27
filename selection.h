#pragma once
#include <QCheckBox>
#include <QHBoxLayout>
#include <QMenu>
#include <QLabel>
#include <QGraphicsOpacityEffect>
#include <QSettings>
#include <QContextMenuEvent>
#include <QStackedWidget>
#include <QPolygonF>
#include <QScopedValueRollback>
#include <QApplication>
#include <QFileInfo>
#include <QImageReader>
#include <QRegularExpression>
#include <QPushButton>
#include "theme.h"
#include "motion.h"
#include "native.h"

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
        auto *fade=new QGraphicsOpacityEffect(l);l->setGraphicsEffect(fade);
        auto *t=new QTimer(l);t->setSingleShot(true);
        QObject::connect(t,&QTimer::timeout,l,[l,fade]{
            if(!l->isVisible())return;
            const QPoint start=l->pos();
            animate(l,"PenDotToast",0,1,120,[l,fade,start](qreal t){
                fade->setOpacity(1-t);l->move(start+QPoint(0,qRound(4*t)));
            },[l]{l->hide();},QEasingCurve::OutQuad);
        });
    }
    l->setText(message);l->adjustSize();
    const QPoint end(qMax(0,(window->width()-l->width())/2),qMax(5,window->height()-l->height()-54));
    auto *fade=static_cast<QGraphicsOpacityEffect*>(l->graphicsEffect());
    animate(l,"PenDotToast",0,1,l->isVisible()?0:160,[l,fade,end](qreal t){
        fade->setOpacity(t);l->move(end+QPoint(0,qRound(8*(1-t))));
    });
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
        if(!v->inherits("DocumentViewport") || !v->isVisibleTo(w))continue;   // also while the shelf hides the window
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
            full+=(w->inherits("ExpandableToolButton")?w->sizeHint().width():width(w))+gap;
        }
        // Toolbar::naturalContentWidth counts neither our buttons nor the fixed-width gaps.
        // When even Shape would be squeezed out, let the host page its own groups.
        const bool page=all.size()==2 && full+8+width(all.first().mine)+gap>bar->width();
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
#include "pengroup.h"

enum class Stored { Empty, Ink, Image };
static Stored stored=Stored::Empty;

namespace ClipboardImage {
    static DWORD copied=0,captured=0,pasted=0;
    static bool available(){
        const auto *data=QGuiApplication::clipboard()->mimeData();
        if(!data)return false;
        if(data->hasImage())return true;
        if(!data->hasUrls())return false;
        const auto first=data->urls().value(0);
        return first.isLocalFile() && QImageReader(first.toLocalFile()).canRead();
    }
    static bool fresh(){
        const auto n=GetClipboardSequenceNumber();
        return n!=copied && n!=captured && available();
    }
    static void noteCopy(){
        copied=GetClipboardSequenceNumber();
        // Some object copies finish publishing to Windows after the viewport signal.
        static QMetaObject::Connection pending;
        QObject::disconnect(pending);
        auto *cb=QGuiApplication::clipboard();
        pending=QObject::connect(cb,&QClipboard::dataChanged,cb,[cb]{
            if(cb->ownsClipboard())copied=GetClipboardSequenceNumber();
        },Qt::SingleShotConnection);
    }
}

class Selection final:public QObject {
    Q_OBJECT
    QWidget *v;
    Dashes *dashes;
    Draw draw;
    ToolType tool=ToolType::Pen,back=ToolType::Pen;
    bool ink=false, unified=false, internal=false,tracking=false,down=false,consumeUp=false;
    bool receiving=false,modified=false,clipboardOK=false, otherClick=false;
    bool adjusting=false,changedSelection=false;
    bool touching=false;   // a stroke is being written, whatever the tool
    int later=0;           // side key pressed meanwhile: 1 lower, 2 upper
    QPointer<QMenu> openMenu;
    QPolygonF loop,previousLoop;   // loop: viewport pixels. previousLoop: document units, so it survives scrolling.
    bool outside=false;
    static inline QPointer<Selection> waiting;   // the viewport whose copy is waiting for a tap
    QElapsedTimer menuAt;
    int page=-1;
    QWidget *win() const{return v->window();}
    // Delayed operations dispatch through application-wide actions. The user may have
    // switched windows, tabs or panes since the input event that scheduled one.
    bool current()const{return win()->isActiveWindow() && activePaper(win())==v;}
    bool selecting()const{return tool==ToolType::Lasso || tool==ToolType::ObjectSelect;}
    bool images()const {
        auto *b=win()->findChild<QCheckBox*>("PenDotInclude");return b&&b->isChecked();
    }
    bool hasObject()const{return tool==ToolType::ObjectSelect && allowed(win(),"object.bring_front");}
    bool selected()const{return hasObject()||(tool==ToolType::Lasso && ink);}
    bool fire(const char *key){return runAction(win(),key);}
    void unifiedMode(bool on){unified=on;v->setProperty("pdUnified",on);}
    void returnToWrite(){
        adjusting=receiving=tracking=false;previousLoop.clear();unifiedMode(false);
        fire(back==ToolType::Marker?"tool.marker":"tool.pen");
        toast(win(),back==ToolType::Marker?QStringLiteral("荧光笔"):QStringLiteral("钢笔"),820);
    }
    void finishImage(){
        if(adjusting && !down && current() && (changedSelection || !hasObject()))returnToWrite();
    }
    void mouse(const QPointF &p,QEvent::Type t) {
        QMouseEvent ev(t,p,v->mapToGlobal(p), t==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                       t==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(v,&ev);
    }
    QPolygonF convert(const QPolygonF &path,bool toDocument){
        QPointF o;qreal u=1;QPolygonF out;
        if(dashes->camera(o,u))for(const auto &p:path)out<<(toDocument?o+p*u:(p-o)/u);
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
        if(!images()||path.isEmpty()||!current())return false;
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
        if(!unified||tool!=ToolType::Lasso||down||!current())return;
        if(ink){   // still set after a release: the selection was only moved, keep the loop that made it
            if(previousLoop.isEmpty() && path.size()>=3)previousLoop=convert(path,true);
            return;
        }
        previousLoop.clear();
        if(images())pick(path);
    }
    void cancelPlacement(){
        if(waiting && waiting->receiving){
            waiting->receiving=false;
            if(waiting->win()!=win())
                if(auto *l=waiting->win()->findChild<QLabel*>("PenDotMessage",Qt::FindDirectChildrenOnly))l->hide();
        }
        waiting=nullptr;
    }
    void receive(){
        // The host clipboard is shared by all viewports. Only one may consume the next tap.
        cancelPlacement();
        receiving=true;waiting=this;
    }
    void arm(){
        if(stored==Stored::Empty)return;
        adjusting=false;
        receive();
        toast(win(),stored==Stored::Image?QStringLiteral("点一下放图片，点的位置是左上角 · Esc 取消"):QStringLiteral("点一下放置 · Esc 取消"),2800);
    }
    bool pasteAt(QPointF spot){
        QPointF old;qreal unit;
        if(!dashes->camera(old,unit))return false;
        const QPointF center(v->width()/2.,v->height()/2.);
        auto setPan=[&](QPointF p){return QMetaObject::invokeMethod(v,"setPanOffset",Qt::DirectConnection,Q_ARG(QPointF,p),Q_ARG(bool,false));};
        // The host pastes at the camera centre, on the page under it. Restore before the next paint.
        if(!setPan(old+(spot-center)*unit))return false;
        modified=false;
        const bool placed=tool==ToolType::Lasso
            ? QMetaObject::invokeMethod(v,"pasteLassoSelection",Qt::DirectConnection) && (modified || ink)
            : fire("edit.paste") && modified && hasObject();
        setPan(old);
        return placed;
    }
    std::optional<QPointF> imagePoint(std::optional<QPointF> at)const{
        if(!Native::ready() || !v->isVisible())return {};
        QRegion screens;
        for(auto *s:QGuiApplication::screens())screens+=s->geometry();
        screens.translate(-v->mapToGlobal(QPoint()));
        // The opaque GPU surface is a child covering the viewport's entire paint region.
        const QRectF view=(screens & v->rect()).boundingRect();
        if(view.isEmpty())return {};
        if(at && (!view.contains(*at) || v->childAt(at->toPoint())))at.reset();
        if(!allowed(win(),"navigation.next_page"))return at.value_or(view.center());

        // The hover cursor includes 6 px outside each edge. At low zoom that can swallow
        // a whole gutter, so use the host's visiblePages and pageRect in document units.
        const auto camera=Native::at<QRectF(const QWidget*)>(0x12fbe0)(v);
        if(camera.isEmpty())return {};
        const qreal zoom=v->width()/camera.width();
        const auto pages=Native::at<QVector<int>(const QWidget*)>(0x12fbf0)(v);
        QRectF best;
        qreal area=0;
        for(int i:pages){
            const auto doc=Native::at<QRectF(const QWidget*,int)>(0x12f230)(v,i);
            const QRectF sheet((doc.topLeft()-camera.topLeft())*zoom,doc.size()*zoom);
            const auto visible=sheet.intersected(view);
            if(visible.isEmpty())continue;
            if(at && visible.contains(*at))return at;
            const qreal size=visible.width()*visible.height();
            if(i==page || size>area){
                best=visible;area=i==page?view.width()*view.height():size;
            }
        }
        if(best.isEmpty())return {};
        return best.center();
    }
    void pasteImage(std::optional<QPointF> at){
        QScopedValueRollback<bool> lock(internal,true);
        cancelPlacement();
        adjusting=changedSelection=tracking=false;
        unifiedMode(false);previousLoop.clear();
        v->setFocus(Qt::OtherFocusReason);
        const auto spot=imagePoint(at);
        if(spot && current() && fire("object.mode_image") && fire("object.mode_select") &&
           tool==ToolType::ObjectSelect && pasteAt(*spot)){
            ClipboardImage::pasted=GetClipboardSequenceNumber();
            adjusting=true;
            toast(win(),QStringLiteral("已贴上 · 拖动移动，点图外面继续写"),2400);
        }else{
            fire(back==ToolType::Marker?"tool.marker":"tool.pen");
            toast(win(),QStringLiteral("没能贴上，请再试一次"));
        }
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
        QPointF spot=p;
        if(!ontoPage(spot)){outside=true;return false;}
        return pasteAt(spot);
    }
    void command(QString id,QPoint at){
        if(!selecting()||!current())return;
        receiving=false;
        if(id=="paste"){
            if(ClipboardImage::fresh())pasteImage(at);
            else arm();
            return;
        }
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
            connect(a,&QAction::triggered,this,[this,op,at=v->mapFromGlobal(global)]{
                if(openMenu)openMenu->close();
                QTimer::singleShot(0,this,[this,op,at]{command(op,at);});
            });
        };
        add(QStringLiteral("复制"),"copy",sel);
        add(QStringLiteral("剪切"),"cut",sel);
        add(QStringLiteral("粘贴"),"paste",stored!=Stored::Empty || ClipboardImage::fresh());
        add(QStringLiteral("移动"),"move",sel);
        if(ink && images() && !previousLoop.isEmpty())add(QStringLiteral("改选圈内图片"),"image");
        m->addSeparator();add(QStringLiteral("删除"),"delete",sel);
        add(QStringLiteral("返回书写"),"write");
        menuAt.start();m->popup(global+QPoint(3,3));appear(m,120,4);
    }

private slots:
    void onTool(ToolType next) {
        const bool wasSelect=selecting();
        adjusting=false;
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
    void onCopyInk(bool value){if(value){clipboardOK=true;stored=Stored::Ink;ClipboardImage::noteCopy();}else if(stored==Stored::Ink)stored=Stored::Empty;}
    void onCopyImage(bool value){if(value){clipboardOK=true;stored=Stored::Image;ClipboardImage::noteCopy();}else if(stored==Stored::Image)stored=Stored::Empty;}
    void onObjects(){
        if(!adjusting || internal)return;
        if(down)changedSelection=true;
        else QTimer::singleShot(0,this,&Selection::finishImage);
    }
    void onObjectMode(){if(!down)adjusting=false;}
    void onPage(int n){page=n;}
    void onModified(){modified=true;}
public:
    explicit Selection(QWidget *paper):QObject(paper),v(paper),dashes(new Dashes(paper)),draw(v,dashes) {   // its filter runs after this one
        setObjectName("PenDotSelection");
        // A restored tab can already be on another page or using the marker before Show.
        if(Native::ready()){
            page=Native::at<int(const QWidget*)>(0x1352c0)(v);
            QScopedValueRollback<bool> lock(internal,true);
            onTool(Native::at<ToolType(const QWidget*)>(0x144e0)(v));
        }
        connect(v,SIGNAL(toolChanged(ToolType)),this,SLOT(onTool(ToolType)));
        connect(v,SIGNAL(lassoSelectionChanged(bool)),this,SLOT(onInk(bool)));
        connect(v,SIGNAL(strokeClipboardChanged(bool)),this,SLOT(onCopyInk(bool)));
        connect(v,SIGNAL(objectClipboardChanged(bool)),this,SLOT(onCopyImage(bool)));
        connect(v,SIGNAL(objectSelectionChanged()),this,SLOT(onObjects()));
        connect(v,SIGNAL(objectInsertModeChanged(ObjectInsertMode)),this,SLOT(onObjectMode()));
        connect(v,SIGNAL(objectActionModeChanged(ObjectActionMode)),this,SLOT(onObjectMode()));
        connect(v,SIGNAL(currentPageChanged(int)),this,SLOT(onPage(int)));
        connect(v,SIGNAL(documentModified()),this,SLOT(onModified()));
        v->installEventFilter(this);
    }
    static Selection* of(QWidget *paper) {
        if(!paper)return nullptr;
        auto *s=paper->findChild<Selection*>("PenDotSelection",Qt::FindDirectChildrenOnly);
        return s?s:new Selection(paper);
    }
    int pageIndex()const{return page;}
    static bool shortcut(QObject *obj,QEvent *e){
        if(e->type()!=QEvent::ShortcutOverride && e->type()!=QEvent::KeyPress)return false;
        auto *k=static_cast<QKeyEvent*>(e);
        const bool paste=k->key()==Qt::Key_V && k->modifiers()==Qt::ControlModifier;
        if(!paste && (k->key()!=Qt::Key_Escape || k->modifiers()!=Qt::NoModifier))return false;
        auto *win=QApplication::activeWindow();
        if(!obj->isWidgetType() || static_cast<QWidget*>(obj)->window()!=win ||
           QApplication::activePopupWidget() || QApplication::activeModalWidget() || editable())return false;
        auto *paper=activePaper(win);if(!paper)return false;
        if(!Native::ready() || Native::at<bool(const QWidget*)>(0x1353a0)(paper))return false;   // inlineEditActive, even if focus moved to its format bar
        auto *s=of(paper);
        if(paste ? !ClipboardImage::fresh() : !s->adjusting)return false;
        e->accept();
        if(e->type()==QEvent::ShortcutOverride || k->isAutoRepeat())return true;
        if(paste){
            const QPoint cursor=QCursor::pos();
            if(QApplication::widgetAt(cursor)==paper)s->pasteImage(paper->mapFromGlobal(cursor));
            else s->pasteImage(std::nullopt);
        }else s->returnToWrite();
        return true;
    }
    void fromButton(){
        const bool image=ClipboardImage::available();
        if(image && GetClipboardSequenceNumber()!=ClipboardImage::pasted){pasteImage(std::nullopt);return;}
        cancelPlacement();adjusting=false;unifiedMode(false);
        v->setFocus(Qt::OtherFocusReason);
        fire("object.mode_create");
        toast(win(),image?QStringLiteral("点纸面选图片文件 · 再贴一次按 Ctrl+V"):
                          QStringLiteral("剪贴板里没有图片。先复制一张再点这里，或者点纸面选文件"),2800);
    }
    bool capture(const QPointF &at,const QImage &image){
        if(image.isNull() || win()!=QApplication::activeWindow() || !v->isVisible() ||
           !v->rect().contains(at.toPoint()) || v->childAt(at.toPoint()))return false;
        v->setFocus(Qt::OtherFocusReason);
        if(!paneReady(v))return false;
        cancelPlacement();
        auto *cb=QGuiApplication::clipboard();
        cb->setImage(image);
        if(!cb->ownsClipboard() || !cb->mimeData() || !cb->mimeData()->hasImage())return false;
        ClipboardImage::captured=GetClipboardSequenceNumber();
        if(!fire("object.mode_image"))return false;
        const bool ok=fire("object.mode_select") && tool==ToolType::ObjectSelect && pasteAt(at);
        if(ok)ClipboardImage::pasted=ClipboardImage::captured=GetClipboardSequenceNumber();
        fire("tool.pen");
        return ok;
    }
    void side(bool upper) {
        if(down||touching){draw.cancelPull();later=upper?2:1;return;}   // finish the stroke first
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
        const bool wasTouching=touching;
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
            if(later)QTimer::singleShot(60,this,[this,upper=later==2]{if(current())side(upper);});
            later=0;
        }
        if(touching!=wasTouching)PenGroup::writing(v,touching);
        // A copy made in another pane or window can be placed here, even in pen mode.
        if(!receiving && !consumeUp && waiting && waiting!=this && waiting->receiving &&
           (type==QEvent::MouseButtonPress||type==QEvent::TabletPress)){
            const auto *s=static_cast<QSinglePointEvent*>(e);
            if(s->button()==Qt::LeftButton && !v->childAt(s->position().toPoint()) &&
               !(type==QEvent::MouseButtonPress && static_cast<QMouseEvent*>(e)->source()!=Qt::MouseEventNotSynthesized)){
                receive();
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
            if(m->source()==Qt::MouseEventSynthesizedBySystem||m->source()==Qt::MouseEventSynthesizedByQt){
                // The target window may still be using its pen. Don't let the
                // mouse press promoted from a placement tap write a stray dot.
                if(consumeUp){e->accept();return true;}
                return false;
            }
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
                        receive();
                        toast(win(),QStringLiteral("这里在纸外，请点在纸面内 · Esc 取消"),2800);
                    }else toast(win(),QStringLiteral("没有放下，请在纸面内重试"));
                });
            }
            e->accept();return true;
        }
        if((press||release)&&button!=Qt::LeftButton)return false;
        if(press) {
            down=true;
            changedSelection=false;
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
            }else if(adjusting){
                // The native selection gesture owns the entire tap, including a handle drag.
                QTimer::singleShot(0,this,&Selection::finishImage);
            }else if(tool==ToolType::ObjectSelect && unified){
                QTimer::singleShot(0,this,[this]{
                    if(tool==ToolType::ObjectSelect&&unified&&!down&&current()&&!hasObject())fire("tool.lasso");
                });
            }
        }
        return false;
    }
};

static void installSwitch(QWidget *win) {
    auto *bar=part(win,"Toolbar");if(!bar||bar->findChild<QCheckBox*>("PenDotInclude"))return;
    auto *row=qobject_cast<QHBoxLayout*>(bar->layout());if(!row)return;
    QAbstractButton *lasso=nullptr,*picture=nullptr,*line=nullptr;
    for(int i=0;i<row->count();++i){
        auto *b=qobject_cast<QAbstractButton*>(row->itemAt(i)->widget());
        if(!b)continue;
        if(b->inherits("ToolButton") && b->toolTip().endsWith("(I)"))picture=b;
        if(b->inherits("ToolButton") && b->toolTip().endsWith("(L)"))lasso=b;
        if(b->inherits("ToggleButton") && b->toolTip().endsWith("(/)"))line=b;
    }
    if(!lasso)return;
    if(picture)QObject::connect(picture,&QAbstractButton::clicked,win,[win]{
        if(auto *s=Selection::of(activePaper(win)))s->fromButton();
    });
    auto *images=new QCheckBox(QStringLiteral("仅选笔迹"),bar);
    images->setObjectName("PenDotInclude");
    images->setFixedHeight(30);images->setFocusPolicy(Qt::NoFocus);images->setCursor(Qt::PointingHandCursor);
    row->insertWidget(row->indexOf(lasso)+1,images);
    (new Switches(bar))->add(images,lasso);
    QObject::connect(images,&QCheckBox::toggled,images,[images](bool on){
        images->setText(on?QStringLiteral("包含图片"):QStringLiteral("仅选笔迹"));
    });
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
    auto *group=PenGroup::install(bar);
    if(!group || !line || !action(win,"edit.undo") || !action(win,"edit.redo"))return;
    auto *dashed=group->dashButton();
    dashed->setToolTip(QStringLiteral("点一下切换实线和虚线。钢笔、荧光笔、直线和图形都有效。"));
    dashed->setAccessibleName(QStringLiteral("虚线"));
    new UndoLines(win,bar);
    auto *draw=new DrawBar(win,bar,line,dashed);
    group->modes(line,draw->mode);
    Theme::refresh(bar);
}

#include "selection.moc"

