#pragma once
#include <QTabBar>
#include <QSplitter>

static QList<QWidget*> noteWindows();   // includes windows temporarily hidden by the shelf
static bool creatingNoteWindow();

static QString tabTitle(QTabBar *bar, int i) {
    QString t=bar->tabText(i);
    return t.startsWith("* ")?t.mid(2):t;
}
static QList<QTabBar*> tabBars(QWidget *w){   // left pane first
    QList<QTabBar*> out;
    for(auto *b:w->findChildren<QTabBar*>()){
        if(!b->inherits("TabBar")||b->count()==0)continue;
        auto *layout=b->parentWidget()->layout();
        if(!layout || layout->indexOf(b)<0)continue;
        if(layout->indexOf(b)==0)out.prepend(b);else out.append(b);
    }
    return out;
}
static QSplitter *paperSplitter(QWidget *w){
    for(auto *v:w->findChildren<QWidget*>())
        if(v->inherits("DocumentViewport") && v->parentWidget())
            if(auto *s=qobject_cast<QSplitter*>(v->parentWidget()->parentWidget()))return s;
    return nullptr;
}
static void setPaneRatio(QWidget *w,double ratio){
    auto *s=paperSplitter(w);const auto bars=tabBars(w);
    if(!s || s->count()!=2 || bars.size()!=2)return;
    const int n=qMax(1,s->width()-s->handleWidth()),x=qRound(n*ratio);
    s->setSizes({x,n-x});
    if(auto *row=qobject_cast<QHBoxLayout*>(bars[0]->parentWidget()->layout())){
        row->setStretch(0,x);row->setStretch(1,n-x);
    }
}

// SpeedyNote restores a flat list of tabs. Rebuild the last pair only after
// both titles are unique and open. Never open files from the plugin.
class PaneMemory final : public QObject {
    Q_OBJECT
    QWidget *w;
    QTimer settle;
    bool merged=false;
    static int locate(QTabBar *bar,const QString &key){
        if(key.isEmpty())return -1;
        int slot=-1;
        for(int i=0;i<bar->count();++i)if(tabTitle(bar,i)==key){
            if(slot>=0)return -1;
            slot=i;
        }
        return slot;
    }
    void remember(QTabBar *left,QTabBar *right){
        if(left->currentIndex()<0||right->currentIndex()<0)return;
        auto *s=paperSplitter(w);if(!s||s->count()!=2)return;
        connect(s,&QSplitter::splitterMoved,this,&PaneMemory::queue,Qt::UniqueConnection);
        const auto a=tabTitle(left,left->currentIndex()),b=tabTitle(right,right->currentIndex());
        auto sizes=s->sizes();
        if(a.isEmpty()||b.isEmpty()||a==b||sizes[0]<=0||sizes[1]<=0)return;
        QSettings prefs(preferencesPath(),QSettings::IniFormat);
        prefs.setValue("panes/left",a);prefs.setValue("panes/right",b);
        prefs.setValue("panes/ratio",double(sizes[0])/(sizes[0]+sizes[1]));
        prefs.setValue("panes/activeLeft",s->widget(1)->styleSheet().contains("solid transparent"));
    }
    void apply(){
        if(!w->isVisible()||w->isMinimized())return;
        auto bars=tabBars(w);
        if(bars.size()==2){
            merged=false;
            remember(bars[0],bars[1]);return;
        }
        if(bars.size()!=1)return;
        QSettings prefs(preferencesPath(),QSettings::IniFormat);
        auto *bar=bars[0];
        const int li=locate(bar,prefs.value("panes/left").toString());
        const int ri=locate(bar,prefs.value("panes/right").toString());
        const bool manual=merged;merged=false;
        if(li<0||ri<0||li==ri)return;
        if(manual){prefs.remove("panes");return;}
        if(QApplication::activeModalWidget()||QApplication::activePopupWidget())return;
        if(bar->currentIndex()!=li && bar->currentIndex()!=ri)return;
        const bool focusLeft=prefs.value("panes/activeLeft",false).toBool();
        // The host dispatches focus_left_pane to the active window. Wait for activation.
        if(focusLeft && !w->isActiveWindow() && noteWindows().size()>1)return;
        const double ratio=qBound(.10,prefs.value("panes/ratio",.5).toDouble(),.90);
        bar->setCurrentIndex(li);
        if(!QMetaObject::invokeMethod(bar,"splitRequested",Qt::DirectConnection,Q_ARG(int,ri)))return;
        if(tabBars(w).size()==2){
            setPaneRatio(w,ratio);
            if(focusLeft)runAction(w,"view.focus_left_pane");
            toast(w,QStringLiteral("已恢复左右分屏"));
        }
    }
private slots:
    void queue(){settle.start();}
    void splitChanged(bool on){merged=!on;queue();}
public:
    explicit PaneMemory(QWidget *win):QObject(win),w(win){
        settle.setInterval(230);settle.setSingleShot(true);
        connect(&settle,&QTimer::timeout,this,&PaneMemory::apply);
        for(auto *o:w->findChildren<QObject*>())if(o->inherits("SplitViewManager")){
            connect(o,SIGNAL(splitStateChanged(bool)),this,SLOT(splitChanged(bool)));
            connect(o,SIGNAL(totalTabCountChanged(int)),this,SLOT(queue()));
            connect(o,SIGNAL(activeViewportChanged(DocumentViewport*)),this,SLOT(queue()));
            break;
        }
        w->installEventFilter(this);queue();
    }
    bool eventFilter(QObject*,QEvent *e)override{
        if(e->type()==QEvent::Show || e->type()==QEvent::WindowActivate)queue();
        if(e->type()==QEvent::Close || e->type()==QEvent::Hide){
            auto bars=tabBars(w);
            if(bars.size()==2)remember(bars[0],bars[1]);
        }
        return false;
    }
};

#include "tabdrag.h"

class WindowMemory final:public QObject {
    QWidget *w;
    QTimer timer;
    bool ready=false,canRestore=true;
    bool alone()const{
        if(creatingNoteWindow())return false;
        const auto windows=noteWindows();
        return windows.size()==1 && windows.first()==w;
    }
    void record(){
        if(!ready||w->isMinimized()||!w->isVisible()||!alone())return;
        QSettings s(preferencesPath(),QSettings::IniFormat);
        s.setValue("window/geometry",w->saveGeometry());
        if(!w->isFullScreen() && !w->isMaximized())s.setValue("window/client",w->geometry());
        s.setValue("window/full",w->isFullScreen());
        s.setValue("window/maximized",w->isMaximized());
        canRestore=true;
    }
public:
    explicit WindowMemory(QWidget* win):QObject(win),w(win){
        setObjectName("PenDotWindowMemory");
        new PaneMemory(w);
        timer.setSingleShot(true);timer.setInterval(300);
        connect(&timer,&QTimer::timeout,this,[this]{record();});
        w->installEventFilter(this);
        restoreWindow();
    }
    void restoreWindow(){
        timer.stop();ready=false;
        // A torn-off window already has a destination. Never replay an older
        // single-window position over it, even on a later return from the shelf.
        if(!canRestore || !alone()){canRestore=false;ready=true;return;}
        QTimer::singleShot(0,this,[this]{
            if(!alone()){canRestore=false;ready=true;return;}
            QSettings settings(preferencesPath(),QSettings::IniFormat);
            auto blob=settings.value("window/geometry").toByteArray();
            if(!blob.isEmpty())w->restoreGeometry(blob);
            auto client=settings.value("window/client").toRect();
            if(client.isValid() && !settings.value("window/full",false).toBool() && !settings.value("window/maximized",false).toBool()
                && QGuiApplication::screenAt(client.center())) {
                if(w->isFullScreen()||w->isMaximized())w->showNormal();
                auto available=QGuiApplication::screenAt(client.center())->availableGeometry();
                if(available.adjusted(-12,-12,12,12).contains(client))w->setGeometry(client);
            }
            if(settings.value("window/full",false).toBool() && !w->isFullScreen())w->showFullScreen();
            else if(settings.value("window/maximized",false).toBool() && !w->isFullScreen())w->showMaximized();
            ready=true;
        });
    }
    bool eventFilter(QObject*,QEvent *e)override{
        if(e->type()==QEvent::Show && ready){restoreWindow();return false;}
        if(!ready)return false;
        if(e->type()==QEvent::Close || e->type()==QEvent::Hide)record();
        else if(e->type()==QEvent::Resize||e->type()==QEvent::Move||e->type()==QEvent::WindowStateChange){
            if(alone())timer.start();
            else{timer.stop();canRestore=false;}
        }
        return false;
    }
};
static void attachView(QWidget *v){
    auto *w=v->window();
    if(!w->inherits("MainWindow"))return;
    installSwitch(w);
    Selection::of(v);
}
static bool handleSideKey(QObject *obj,QEvent *e) {
    if(e->type()!=QEvent::KeyPress&&e->type()!=QEvent::ShortcutOverride)return false;
    auto *k=static_cast<QKeyEvent*>(e);
    if(k->modifiers()!=(Qt::ControlModifier|Qt::ShiftModifier) ||
       (k->key()!=Qt::Key_F5 && k->key()!=Qt::Key_F6))return false;
    auto *win=QApplication::activeWindow();
    if(auto *menu=QApplication::activePopupWidget();menu && menu->objectName()=="PenDotEdit" && obj==menu){
        auto *owner=menu->parentWidget();
        auto *paper=owner?activePaper(owner->window()):nullptr;
        e->accept();
        if(paper && e->type()==QEvent::KeyPress && !k->isAutoRepeat())Selection::of(paper)->side(k->key()==Qt::Key_F6);
        return true;
    }
    if(!obj->isWidgetType()||static_cast<QWidget*>(obj)->window()!=win||
       QApplication::activeModalWidget()||QApplication::activePopupWidget()||editable())return false;
    auto *v=activePaper(win);if(!v)return false;
    e->accept();
    if(e->type()==QEvent::KeyPress&&!k->isAutoRepeat())Selection::of(v)->side(k->key()==Qt::Key_F6);
    return true;
}


#include "memory.moc"

