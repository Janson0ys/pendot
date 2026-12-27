// Qt generic plugin for the portable Windows build of SpeedyNote v2.0.0-alpha1.
#include <QGenericPlugin>
#include <QApplication>
#include <QAbstractButton>
#include <QCursor>
#include <QFile>
#include <QDir>
#include <QPainter>
#include <QTimer>
#include <QWindow>
#include <QWidget>
#include <QMouseEvent>
#include <QTabletEvent>
#include "shapes.h"   // before the Windows 'far' macro
#include <windows.h>

// Same signal parameter as source/core/ToolType.h in the target build.
enum class ToolType { Pen, Marker, Eraser, Highlighter, Lasso, ObjectSelect, Pan };

static QCursor tip(qreal scale) {
    QPixmap pm(qRound(17 * scale), qRound(17 * scale));
    pm.setDevicePixelRatio(scale);
    pm.fill(Qt::transparent);
    QPainter painter(&pm);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(Qt::white);
    painter.drawEllipse(QPointF(8.5, 8.5), 3., 3.);
    painter.setBrush(QColor(15, 15, 15));
    painter.drawEllipse(QPointF(8.5, 8.5), 1.95, 1.95);
    painter.end();
    return QCursor(pm, 8, 8);
}
static HCURSOR systemCursor(const QCursor &cursor) {
    const auto image=cursor.pixmap().toImage();
    const qreal scale=image.devicePixelRatio();
    QImage mask(image.size(),QImage::Format_Mono);
    mask.fill(0);   // the picture brings its own transparency
    ICONINFO info={FALSE,DWORD(cursor.hotSpot().x()*scale),DWORD(cursor.hotSpot().y()*scale),
                   mask.toHBITMAP(),image.toHBITMAP()};
    const auto result=reinterpret_cast<HCURSOR>(CreateIconIndirect(&info));
    DeleteObject(info.hbmMask);DeleteObject(info.hbmColor);
    return result;
}

static int muteInkFeedback(HWND hwnd) {
    DWORD pid=0;
    if (!hwnd || !GetWindowThreadProcessId(hwnd, &pid) || pid!=GetCurrentProcessId()) return 0;
    int verified=0;
    for (auto kind : {FEEDBACK_PEN_BARRELVISUALIZATION, FEEDBACK_PEN_TAP,
                      FEEDBACK_PEN_DOUBLETAP, FEEDBACK_PEN_PRESSANDHOLD, FEEDBACK_PEN_RIGHTTAP}) {
        BOOL off=FALSE, readback=TRUE;
        UINT32 bytes=sizeof readback;
        if (SetWindowFeedbackSetting(hwnd,kind,0,sizeof off,&off) &&
            GetWindowFeedbackSetting(hwnd,kind,0,&bytes,&readback) && !readback)
            ++verified;
    }
    return verified;
}

class Sheet final : public QObject {
    Q_OBJECT
    QWidget *view;
    QCursor dot;
    bool pen=true, seenTool=false, inside=false, writingCursor=false, queued=false;
    bool oldExplicit=false, owns=false, dotShown=false;
    QCursor previous;
    HCURSOR shownDot;
    const bool connected;
    void updateTip() {
        if (writingCursor) return;
        const auto cursor=view->cursor();
        if (owns && cursor!=dot) owns=false;
        writingCursor=true;
        if (pen && inside && view->isVisible() && !QGuiApplication::overrideCursor()) {
            if (!owns && cursor.shape()==Qt::ArrowCursor) {
                oldExplicit=view->testAttribute(Qt::WA_SetCursor);
                previous=cursor;
                owns=true;
                view->setCursor(dot);
            }
        } else if (owns) {
            owns=false;
            if (oldExplicit) view->setCursor(previous); else view->unsetCursor();
        }
        writingCursor=false;
    }
    // Qt loses a pen that slides from one window into another: Windows reports that the mouse has left before the
    // mouse has followed. Until the pen is lifted away Qt then sends no Enter and shows no cursor of ours.
    void penAt(const QPoint &p,bool writing) {
        const bool over=writing || (view->rect().contains(p) && !view->childAt(p));
        if (over!=inside || (over && !owns)) {inside=over; updateTip();}
        if (owns && shownDot && GetCursor()!=shownDot) SetCursor(shownDot);
        else if (!owns && dotShown) SetCursor(LoadCursorW(nullptr,MAKEINTRESOURCEW(32512)));   // the arrow
        dotShown=owns;
    }
    void queueUpdate() {
        if (queued || writingCursor) return;
        queued=true;
        QTimer::singleShot(0,this,[this]{queued=false; updateTip();});
    }
    void entered(const QPoint &p) {
        if (inside && owns) return;
        inside=view->rect().contains(p) && !view->childAt(p);
        updateTip();
    }
private slots:
    void changed(ToolType tool) {
        seenTool=true;
        pen=(tool==ToolType::Pen);
        updateTip();
    }
public:
    explicit Sheet(QWidget *v) : QObject(v),view(v),dot(tip(v->devicePixelRatioF())),
        shownDot(systemCursor(dot)),connected(bool(connect(v,SIGNAL(toolChanged(ToolType)),this,SLOT(changed(ToolType)),Qt::DirectConnection))) {
        setObjectName(QStringLiteral("PenDotSheet"));
        v->installEventFilter(this);
    }
    ~Sheet() override {DestroyCursor(shownDot);}
    void shown() {
        if (!seenTool) {
            for (auto *b:view->window()->findChildren<QAbstractButton*>()) {
                if (b->inherits("ToolButton") && b->isCheckable() && b->toolTip().endsWith("(B)")) {
                    pen=b->isChecked();
                    break;
                }
            }
        }
        // Do not create a native window for a non-native child. That can change GPU composition.
        const auto top=view->window()->windowHandle();
        const int count=top ? muteInkFeedback(reinterpret_cast<HWND>(top->winId())) : 0;
        if (view->internalWinId() && view!=view->window())
            muteInkFeedback(reinterpret_cast<HWND>(view->internalWinId()));
        if (!connected) pen=false;
        const auto status=qEnvironmentVariable("SN_PENDOT_STATUS");
        if (!status.isEmpty()) {
            QFile file(status);
            if (file.open(QIODevice::WriteOnly|QIODevice::Truncate))
                file.write(QByteArray("DocumentViewport=1\ntoolChanged=")+(connected?"1":"0")+
                           "\npenFeedbackOff="+QByteArray::number(count)+"/5\n");
        }
        if (view->underMouse()) entered(view->mapFromGlobal(QCursor::pos()));
    }
    void left() {inside=false; updateTip();}
    void penElsewhere() {if (inside) penAt({-1,-1},false);}
    bool eventFilter(QObject *,QEvent *e) override {
        switch (e->type()) {
        case QEvent::Enter: entered(static_cast<QEnterEvent*>(e)->position().toPoint()); break;
        case QEvent::MouseMove: case QEvent::MouseButtonPress:
            if (!inside || !owns) entered(static_cast<QMouseEvent*>(e)->position().toPoint());
            break;
        case QEvent::TabletMove: case QEvent::TabletPress:
            penAt(static_cast<QTabletEvent*>(e)->position().toPoint(),static_cast<QTabletEvent*>(e)->buttons()!=Qt::NoButton);
            break;
        case QEvent::Leave: case QEvent::Hide: left(); break;
        case QEvent::CursorChange:
            if (!writingCursor) {
                owns=false;
                if (pen && inside && view->cursor().shape()==Qt::ArrowCursor) queueUpdate();
            }
            break;
        case QEvent::DevicePixelRatioChange: {
            bool wasInside=inside; left(); dot=tip(view->devicePixelRatioF());
            DestroyCursor(std::exchange(shownDot,systemCursor(dot)));
            inside=wasInside; queueUpdate(); break;
        }
        default: break;
        }
        return false;
    }
};

#include <QAction>
#include <QClipboard>
#include <QMimeData>
#include <QPointer>
#include <QScreen>
#include <QToolTip>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QStyleHints>
#include <functional>

// The driver sends these in SpeedyNote only. Leave Ctrl+Shift+A and plain C intact.
static int boardKey(const QKeyEvent *k) {
    if (k->modifiers()!=(Qt::ControlModifier|Qt::ShiftModifier)) return 0;
    switch(k->key()) {
    case Qt::Key_F7:return 1;
    case Qt::Key_F8:return 4;
    case Qt::Key_F9:return 5;
    default:return 0;
    }
}
static QAction *action(QWidget *win,const char *id) {
    for(auto *a:win->actions()) if(a->objectName()==id) return a;
    return nullptr;
}
static bool runAction(QWidget *win,const char *id) {
    // The same QAction is attached to every notebook window.
    auto *active=QApplication::activeWindow();
    if(active && active!=win && active->inherits("MainWindow"))return false;
    auto *a=action(win,id);
    if (!a || !a->isEnabled()) return false;
    a->trigger();return true;
}
static QWidget *part(QWidget *scope,const char *type) {
    for(auto *w:scope->findChildren<QWidget*>()) if(w->inherits(type)) return w;
    return nullptr;
}
static void hint(const QString &s) {
    QToolTip::showText(QCursor::pos()+QPoint(8,12),s,nullptr,QRect(),2100);
}
class InsertPoint final : public QObject {
    Q_OBJECT
    QPointF pan;
    bool havePan=false,modified=false;
private slots:
    void moved(QPointF pos) {pan=pos;havePan=true;}
    void inserted() {modified=true;}
public:
    bool paste(QWidget *v,const QPointF &at,const QImage &image) {
        auto *win=v->window();
        if (win!=QApplication::activeWindow() || !v->isVisible() || !v->rect().contains(at.toPoint())
            || v->childAt(at.toPoint()) || image.isNull()) return false;
        using MO=QMetaObject;
        if (!connect(v,SIGNAL(panChanged(QPointF)),this,SLOT(moved(QPointF)),Qt::DirectConnection) ||
            !connect(v,SIGNAL(documentModified()),this,SLOT(inserted()),Qt::DirectConnection)) return false;
        v->setFocus(Qt::OtherFocusReason);
        if (!MO::invokeMethod(v,"scrollBy",Qt::DirectConnection,Q_ARG(QPointF,QPointF()),Q_ARG(bool,false)) || !havePan)
            return false;
        QPointF doc;
        if (!MO::invokeMethod(v,"currentCenterPosition",Qt::DirectConnection,Q_RETURN_ARG(QPointF,doc)))return false;
        const QPointF old=pan, center(v->width()*.5,v->height()*.5);
        const qreal unit=(doc.x()-old.x())/center.x();
        if (!qIsFinite(unit) || unit<=0) return false;
        auto *cb=QGuiApplication::clipboard();
        cb->setImage(image);
        if (!cb->ownsClipboard() || !cb->mimeData() || !cb->mimeData()->hasImage())return false;
        if (!runAction(win,"object.mode_image")) return false;
        runAction(win,"object.mode_select");
        // Paste uses the camera center. Shift and restore before returning to Qt's paint loop.
        auto setPan=[&](const QPointF &p) {return MO::invokeMethod(v,"setPanOffset",Qt::DirectConnection,
                                                    Q_ARG(QPointF,p),Q_ARG(bool,false));};
        const QPointF desired=old+(at-center)*unit;
        bool pasted=false;
        if (setPan(desired)) {
            modified=false;
            pasted=cb->ownsClipboard() && runAction(win,"edit.paste") && modified;
            setPan(old);
        }
        runAction(win,"tool.pen");
        return pasted;
    }
};

// Two transient tool windows, never installed over other programs while idle.
class GrabLayer final : public QWidget {
    Q_OBJECT
    QPointer<QWidget> view;
    QPixmap frozen,preview;
    QImage clip;
    QPoint start,here;
    bool placing,dragging=false,finished=false;
    void done(bool accepted) {
        if (finished) return;
        finished=true;
        auto dest=view;
        const auto point=dest ? dest->mapFromGlobal(mapToGlobal(start)) : QPoint();
        hide();deleteLater();
        if (!dest || !dest->isVisible())return;
        if(!accepted) {if (dest->window()->isActiveWindow())dest->setFocus();return;}
        dest->window()->activateWindow();
        if (!placing) {
            const QRect box=QRect(start,here).normalized().intersected(rect());
            if(box.width()<10 || box.height()<10)return;
            const double dx=double(frozen.width())/width(),dy=double(frozen.height())/height();
            QImage crop=frozen.copy(qRound(box.x()*dx),qRound(box.y()*dy),
                                    qRound(box.width()*dx),qRound(box.height()*dy)).toImage();
            crop.setDevicePixelRatio(1);
            place(dest,crop,20);
        } else {
            const auto image=clip;
            QTimer::singleShot(30,dest,[dest,image,point]{
                if (!dest || !dest->isVisible())return;
                if (!InsertPoint().paste(dest,point,image))hint(QStringLiteral("请回到笔记的纸面内重新截图"));
            });
        }
    }
    // Wait until Windows has handed the focus back, instead of dropping the picture.
    static void place(QPointer<QWidget> dest,const QImage &crop,int tries) {
        QTimer::singleShot(30,dest,[dest,crop,tries]{
            if(!dest || !dest->isVisible())return;
            if(dest->window()==QApplication::activeWindow())new GrabLayer(dest,crop);
            else if(tries>0)place(dest,crop,tries-1);
            else hint(QStringLiteral("截图没有放下，请回到笔记再按第 1 键"));
        });
    }
    void track(QPoint p,int phase,bool right) {
        if (finished) return;
        if (right) {done(false);return;}
        if (phase==1) {start=p;dragging=true;}
        if(!placing || !dragging)here=p;
        if(phase==2 && dragging){
            dragging=false;
            const QRect box=QRect(start,here).normalized();
            // A tap or a slip of the pen is no selection: stay, so the drag can be made again.
            if(placing || (box.width()>=10 && box.height()>=10)){done(true);return;}
        }
        update();
    }
public:
    explicit GrabLayer(QWidget *v,const QImage &crop=QImage()) :
      QWidget(v->window(),Qt::Tool|Qt::FramelessWindowHint|Qt::WindowStaysOnTopHint),
      view(v),clip(crop),placing(!crop.isNull()) {
        setObjectName(placing?"PenDotPlace":"PenDotCrop");
        setWindowTitle(placing?QStringLiteral("点放截图"):QStringLiteral("区域截图"));
        setMouseTracking(true);setAttribute(Qt::WA_TabletTracking);
        setFocusPolicy(Qt::StrongFocus);setCursor(Qt::CrossCursor);
        if(placing) {
            setAttribute(Qt::WA_TranslucentBackground);
            setGeometry(QRect(v->mapToGlobal(QPoint()),v->size()));
            preview=QPixmap::fromImage(clip).scaled(QSize(168,116),Qt::KeepAspectRatio,Qt::SmoothTransformation);
        } else {
            auto *screen=QGuiApplication::screenAt(QCursor::pos());
            if(!screen)screen=v->screen();
            frozen=screen->grabWindow(0);
            if(frozen.isNull()){hint(QStringLiteral("无法获取屏幕"));deleteLater();return;}
            setGeometry(screen->geometry());
        }
        here=mapFromGlobal(QCursor::pos());
        show();raise();activateWindow();setFocus();
        muteInkFeedback(reinterpret_cast<HWND>(winId()));
    }
protected:
    bool event(QEvent *e) override {
        switch(e->type()){
        case QEvent::ShortcutOverride: e->accept();return true;
        case QEvent::KeyPress:{
            auto *k=static_cast<QKeyEvent*>(e);
            if(!k->isAutoRepeat() && (k->key()==Qt::Key_Escape || boardKey(k)==1))done(false);
            return true;}
        case QEvent::WindowDeactivate: if(isVisible())done(false);break;
        case QEvent::TabletPress:case QEvent::TabletMove:case QEvent::TabletRelease:{
            auto *t=static_cast<QTabletEvent*>(e);
            e->accept();track(t->position().toPoint(),e->type()==QEvent::TabletPress?1:e->type()==QEvent::TabletRelease?2:0,t->button()==Qt::RightButton);return true;}
        case QEvent::MouseButtonPress:case QEvent::MouseMove:case QEvent::MouseButtonRelease:{
            auto *m=static_cast<QMouseEvent*>(e);
            e->accept();track(m->position().toPoint(),e->type()==QEvent::MouseButtonPress?1:e->type()==QEvent::MouseButtonRelease?2:0,m->button()==Qt::RightButton);return true;}
        default:break;
        }
        return QWidget::event(e);
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        if(!placing){
            p.drawPixmap(rect(),frozen);
            const QRect box=QRect(start,here).normalized();
            p.save();
            if(dragging)p.setClipRegion(QRegion(rect())-box);
            p.fillRect(rect(),QColor(0,0,0,88));p.restore();
            if(dragging){p.setPen(QPen(QColor(26,115,232),2));p.drawRect(box);}
        } else {
            p.setCompositionMode(QPainter::CompositionMode_Source);
            p.fillRect(rect(),QColor(0,0,0,2));
            p.setCompositionMode(QPainter::CompositionMode_SourceOver);
            QPoint pos=here+QPoint(18,20);
            if(pos.x()+preview.width()>width())pos.rx()-=preview.width()+36;
            if(pos.y()+preview.height()>height())pos.ry()-=preview.height()+40;
            p.setOpacity(.8);p.drawPixmap(pos,preview);p.setOpacity(1);
            p.setPen(QPen(QColor(26,115,232),1));p.drawRect(QRect(pos,preview.size()));
        }
        const auto msg=placing?QStringLiteral("点一下放置图片 · 第 1 键或 Esc 取消"):
                               QStringLiteral("拖动框选截图 · 第 1 键或 Esc 取消");
        QRect label((width()-330)/2,14,330,32);
        if(here.y()<62)label.moveBottom(height()-14);
        p.setPen(Qt::NoPen);p.setBrush(QColor(41,41,43,228));p.drawRoundedRect(label,8,8);
        p.setPen(Qt::white);p.drawText(label,Qt::AlignCenter,msg);
    }
};

static void toast(QWidget *,const QString &,int);
static QWidget *activePaper(QWidget *);
class Board {
    QElapsedTimer last;
    QPointer<QWidget> savedColor,lastSheet;
    static bool choose(QWidget *button) {
        return button && QMetaObject::invokeMethod(button,"clicked",Qt::DirectConnection);
    }
    void color(QWidget *win,QWidget *v) {
        auto *bar=part(win,"PenSubToolbar");
        if (!bar) return;
        QWidget *selected=nullptr,*red=nullptr,*black=nullptr;
        for(auto *b:bar->findChildren<QWidget*>()) {
            if (!b->inherits("ColorPresetButton")) continue;
            if (b->property("selected").toBool()) selected=b;
            const QColor c=b->property("color").value<QColor>();
            if (c==QColor(255,0,0)||c==QColor(255,119,85))red=b;
            if (c==QColor(0,0,0)||c==QColor(255,255,255))black=b;
        }
        if (last.isValid() && last.elapsed()<500 && lastSheet==v && savedColor) {
            last.invalidate();
            if (runAction(win,"tool.pen") && choose(savedColor) && runAction(win,"tool.marker"))toast(win,QStringLiteral("荧光笔"),780);
            return;
        }
        last.invalidate();
        for(auto *button:win->findChildren<QAbstractButton*>()) {
            if(button->inherits("ToolButton") && button->toolTip().endsWith("(M)") && button->isChecked()){
                runAction(win,"tool.pen");toast(win,QStringLiteral("钢笔"),780);return;
            }
        }
        if (!red || !black || !selected) {hint(QStringLiteral("请在钢笔预设中保留红色和黑色"));return;}
        savedColor=selected;lastSheet=v;
        if (runAction(win,"tool.pen") && choose(selected==red?black:red)){last.start(); toast(win,selected==red?QStringLiteral("黑笔"):QStringLiteral("红笔"),750);}
    }
public:
    bool handle(QObject *obj,QEvent *e) {
        if (e->type()==QEvent::MouseButtonPress || e->type()==QEvent::TabletPress ||
            e->type()==QEvent::ApplicationDeactivate) {last.invalidate();return false;}
        if (e->type()!=QEvent::ShortcutOverride && e->type()!=QEvent::KeyPress) return false;
        auto *key=static_cast<QKeyEvent*>(e);
        int n=boardKey(key);
        if (!n) {
            if(e->type()==QEvent::KeyPress && key->key()!=Qt::Key_Shift && key->key()!=Qt::Key_Control)
                last.invalidate();
            return false;
        }
        auto *win=QApplication::activeWindow();
        if(!win || !win->inherits("MainWindow") || !obj->isWidgetType() ||
           static_cast<QWidget*>(obj)->window()!=win || QApplication::activePopupWidget() ||
           QApplication::activeModalWidget())return false;
        for(auto *f=QApplication::focusWidget();f;f=f->parentWidget()) {
            if(f->inherits("QLineEdit")||f->inherits("QTextEdit")||f->inherits("QPlainTextEdit")
               ||f->inherits("QAbstractSpinBox"))return false;
        }
        e->accept();
        if(e->type()==QEvent::ShortcutOverride || key->isAutoRepeat())return true;
        QWidget *view=activePaper(win);   // in a split window: the pane with the blue line
        if(!view)return true;
        if(n!=5)last.invalidate();
        if(n==1){
            new GrabLayer(view);
        } else if(n==4){
            auto *paged=action(win,"navigation.next_page");
            auto *bar=part(win,"PagePanelActionBar");
            if(!paged||!paged->isEnabled())hint(QStringLiteral("请打开分页笔记后续纸"));
            else if(!bar || !QMetaObject::invokeMethod(bar,"insertPageClicked",Qt::DirectConnection))
                hint(QStringLiteral("此窗口暂时不能插页"));
            else toast(win,QStringLiteral("已在当前页后续纸"),980);
        } else color(win,view);
        return true;
    }
};
#include "selection.h"
#include "memory.h"
#include "transfer.h"
#include "tabdrag.h"
#include "shelf.h"
#include "addpage.h"
#include "insertpdf.h"
#include "pagepanel.h"
class Watcher final : public QObject {
    Board board;
    PageActions pages;
public:
    Watcher() {
        QCoreApplication::instance()->installEventFilter(this);
        QCoreApplication::instance()->installNativeEventFilter(&windowMove());
        connect(qApp,&QCoreApplication::aboutToQuit,this,[]{windowMove().shutdown();});
        connect(qApp,&QCoreApplication::aboutToQuit,this,&WindowRouter::shutdown);
    }
    bool eventFilter(QObject *obj,QEvent *e) override {
        if(e->type()==QEvent::Hide || e->type()==QEvent::Destroy || e->type()==QEvent::WinIdChange)
            windowMove().windowGone(obj);
        if(pages.watch(obj,e) || WindowRouter::watch(obj,e))return true;
        Theme::watch(obj,e);
        if(e->type()==QEvent::Show && obj->isWidgetType() && obj->inherits("Launcher"))
            Shelf::install(static_cast<QWidget*>(obj));
        if (TabDrag::filter(e)||DrawBar::escape(obj,e)||handleSideKey(obj,e)||board.handle(obj,e))return true;
        if(e->type()==QEvent::Show && obj->isWidgetType() && obj->inherits("MainWindow")) {
            auto *w=static_cast<QWidget*>(obj);
            if(!w->findChild<QObject*>("PenDotWindowMemory",Qt::FindDirectChildrenOnly)){
                new WindowMemory(w);
                AddPage::install(w);
                pages.install(w);
                Pages::PageMarks::install(w);
            }
            installSwitch(w);
            TabDrag::install(w);
        }
        if(e->type()==QEvent::Show && obj->isWidgetType() && obj->inherits("TabBar"))
            TabDrag::install(static_cast<QWidget*>(obj)->window());
        if (e->type()==QEvent::Polish || e->type()==QEvent::Show) {
            if (obj->isWidgetType() && obj->inherits("DocumentViewport")) {
                auto *v=static_cast<QWidget*>(obj);
                auto *s=v->findChild<Sheet*>("PenDotSheet",Qt::FindDirectChildrenOnly);
                if (!s) {s=new Sheet(v);pages.attach(v);}
                if (e->type()==QEvent::Show) {s->shown();attachView(v);}
            }
        } else if (e->type()==QEvent::TabletMove && obj->isWidgetType() && !obj->inherits("DocumentViewport")) {
            // The canvas accepts the pen, so Qt never tells it that the pen went on to the toolbar.
            for (auto *s:static_cast<QWidget*>(obj)->window()->findChildren<Sheet*>("PenDotSheet")) s->penElsewhere();
        } else if (e->type()==QEvent::Enter && obj->isWidgetType() && !obj->inherits("DocumentViewport")) {
            // A floating editor or toolbar must not inherit a dot from its parent.
            for (auto *p=static_cast<QWidget*>(obj)->parentWidget();p;p=p->parentWidget()) {
                if (!p->inherits("DocumentViewport")) continue;
                if (auto *s=p->findChild<Sheet*>("PenDotSheet",Qt::FindDirectChildrenOnly)) s->left();
                break;
            }
        }
        return false;
    }
};

class PenDot final : public QGenericPlugin {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QGenericPluginFactoryInterface_iid FILE "pendot.json")
public:
    QObject *create(const QString &key, const QString &) override {
        if (key.compare("snpendot",Qt::CaseInsensitive)!=0) return nullptr;
        const auto host=QDir::fromNativeSeparators(qEnvironmentVariable("SN_PENDOT_HOST"));
        if (host.isEmpty() || host.compare(QCoreApplication::applicationFilePath(),Qt::CaseInsensitive)!=0)
            return nullptr;
        return new Watcher;
    }
};
#include "pendot.moc"

